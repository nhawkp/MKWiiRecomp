using System.Diagnostics;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using WiiCompiled.Setup.Common;

namespace MKWiiRecomp;

internal sealed class DiscRequiredException(string message) : Exception(message);
internal sealed record BuildStep(int Percent, string Message);

internal sealed class RunLog : IDisposable
{
    private readonly StreamWriter writer;
    private readonly object gate = new();
    public string FileName { get; }

    public RunLog(OfflineProfile profile, string operation)
    {
        FileName = Path.Combine(profile.Logs, $"{operation}-{DateTime.Now:yyyyMMdd-HHmmss}-{Guid.NewGuid():N}.log");
        writer = new StreamWriter(new FileStream(FileName, FileMode.CreateNew, FileAccess.Write, FileShare.ReadWrite),
            new UTF8Encoding(false)) { AutoFlush = true };
    }
    public void Write(string text) { lock (gate) writer.WriteLine($"{DateTime.Now:O} {text}"); }
    public static void RecordFailure(string? file, Exception error)
    {
        if (file == null) return;
        try { File.AppendAllText(file, $"{DateTime.Now:O} {error}\n"); }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }
    public void Dispose() => writer.Dispose();
}

internal sealed class LocalBuild(OfflineProfile profile, string appDirectory)
{
    // The CLI, its payload layout, and its progress protocol are tested as a unit.
    private static readonly string? SetupSha256 = typeof(LocalBuild).Assembly
        .GetCustomAttributes<AssemblyMetadataAttribute>().FirstOrDefault(a => a.Key == "SetupPackageSha256")?.Value;
    private string Tools => Path.Combine(appDirectory, "Tools");

    // A null disc requests an update from the validated local extraction.
    public async Task BuildAsync(string? disc, IProgress<BuildStep> progress, RunLog log, CancellationToken token)
    {
        if (disc != null) disc = Path.GetFullPath(disc);
        log.Write(disc == null ? $"Updating from installed RMCE01 files in {profile.Install}."
            : $"Installing the RMCE01 base game from {disc} into {profile.Install}.");
        profile.Quiver?.BackUp(profile, log);
        if (disc != null && !File.Exists(disc)) throw new FileNotFoundException("The selected disc image is missing.", disc);
        profile.CheckIsolation();
        var setup = Path.Combine(Tools, "WiiCompiled-Setup.exe");
        if (!File.Exists(setup))
            throw new FileNotFoundException("The setup tools are missing. Extract the complete Windows ZIP alongside the launcher.");
        progress.Report(new(0, "Checking the setup package…"));
        await using (var input = File.OpenRead(setup))
        {
            var hash = await SHA256.HashDataAsync(input, token).ConfigureAwait(false);
            if (!Convert.ToHexString(hash).Equals(SetupSha256, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("The build tools do not match this version of MKWiiRecomp. Extract the complete Windows ZIP into a fresh folder.");
        }

        if (disc != null)
        {
            var nod = Path.Combine(Tools, "Disc", "nodtool.exe");
            if (!File.Exists(nod)) throw new FileNotFoundException("The disc reader is missing. Extract the complete Windows ZIP.");
            progress.Report(new(0, "Reading the disc ID…"));
            var info = new StringBuilder();
            var detail = new StringBuilder();
            int readResult = await RunAsync(nod, ["info", disc], Path.GetDirectoryName(nod)!, line =>
            {
                log.Write(line);
                info.AppendLine(line);
            }, line => { log.Write(line); detail.AppendLine(line); }, false, token).ConfigureAwait(false);
            if (readResult != 0) throw new InvalidDataException($"Could not read the disc image (nodtool exit {readResult}). {Tail(detail.ToString())}");
            string id = NodToolInfoParser.Parse(info.ToString()).GameId;
            if (!string.Equals(id, "RMCE01", StringComparison.Ordinal))
                throw new InvalidDataException($"This disc reports {id}. Choose the NTSC-U base game, RMCE01.");
        }

        bool succeeded = false;
        string? error = null;
        string? diagnostic = null;
        var lastErrors = new Queue<string>();
        void Output(string line)
        {
            log.Write(line);
            using var message = JsonDocument.Parse(line);
            var obj = message.RootElement;
            switch (obj.GetProperty("type").GetString())
            {
                case "progress":
                    progress.Report(new(Math.Clamp(obj.GetProperty("percent").GetInt32(), 0, 99),
                        obj.GetProperty("message").GetString() ?? "Building…"));
                    break;
                case "result":
                    succeeded = obj.GetProperty("success").GetBoolean();
                    if (!succeeded && obj.TryGetProperty("error", out var text)) error = text.GetString();
                    break;
            }
        }
        void Error(string line)
        {
            log.Write(line);
            if (diagnostic == null && (line.Contains(" : ", StringComparison.Ordinal) ||
                line.Contains(": error", StringComparison.OrdinalIgnoreCase) ||
                line.StartsWith("CMake Error", StringComparison.OrdinalIgnoreCase)))
                diagnostic = line.Trim();
            if (lastErrors.Count == 6) lastErrors.Dequeue();
            lastErrors.Enqueue(line);
        }

        string[] source = disc == null ? ["--update-installed"] : ["--silent", "--game", disc];
        int code = await RunAsync(setup, [.. source, "--install-dir", profile.Install,
            "--portable", "--progress-json"], Tools, Output, Error, true, token).ConfigureAwait(false);
        token.ThrowIfCancellationRequested();
        if (disc == null && code == 3)
            throw new DiscRequiredException(error ?? "Choose your RMCE01 disc to repair the installed files.");
        if (code != 0 || !succeeded)
        {
            var summary = error ?? $"Setup exited with code {code} without reporting success.";
            var details = diagnostic ?? Tail(string.Join("\n", lastErrors));
            throw new InvalidOperationException(string.IsNullOrWhiteSpace(details) ? summary : $"{summary}\n\n{details}");
        }
        profile.CheckIsolation();
        if (!profile.BaseIsInstalled()) throw new InvalidDataException("Setup returned success, but the RMCE01 executable or game data is missing.");
        profile.Quiver?.BackUp(profile, log);
        progress.Report(new(100, "Ready to play."));
    }

    public async Task<int> PlayAsync(RunLog log, string menuMode)
    {
        profile.CheckIsolation();
        if (!profile.BaseIsInstalled()) throw OfflineProfile.SetupRequired();
        // Keep the upstream relocation and integrity checks before starting our named product.
        string? status = null, checkDetail = null;
        int check = await RunAsync(profile.Helper, ["--check-products", "--install-dir", profile.Install, "--progress-json"],
            profile.Install, line =>
            {
                log.Write(line);
                using var message = JsonDocument.Parse(line);
                if (message.RootElement.GetProperty("type").GetString() != "products") return;
                var product = message.RootElement.GetProperty("base");
                status = product.GetProperty("status").GetString();
                checkDetail = product.GetProperty("detail").GetString();
            }, log.Write, false, CancellationToken.None).ConfigureAwait(false);
        if (check is not (0 or 2))
            throw new InvalidDataException($"The installed game could not be checked. See {log.FileName}");
        if (status != "current")
            throw new InvalidDataException($"The game needs repair. {checkDetail} Run MKWiiRecomp.exe --setup.");
        profile.CheckIsolation();
        profile.Quiver?.BackUp(profile, log);
        log.Write($"Starting {profile.NativeGame} with private NAND {profile.Nand}.");
        var detail = new Queue<string>();
        int code = await RunAsync(profile.NativeGame, [], Path.GetDirectoryName(profile.NativeGame)!, log.Write, line =>
        {
            log.Write(line);
            if (detail.Count == 5) detail.Dequeue();
            detail.Enqueue(line);
        }, false, CancellationToken.None, menuMode).ConfigureAwait(false);
        if (code != 0)
            throw new InvalidOperationException($"MKWiiRecomp exited with code {code}.\n{Tail(string.Join("\n", detail))}\n\nGame logs: {profile.RuntimeLogs}\nLauncher log: {log.FileName}\n\nFor a damaged build, run the launcher with --setup to rebuild using the same private NAND.");
        profile.Quiver?.BackUp(profile, log);
        return code;
    }

    private static string Tail(string text) => text.Length > 800 ? text[^800..].Trim() : text.Trim();

    private async Task<int> RunAsync(string file, string[] args, string directory, Action<string> stdout,
        Action<string> stderr, bool cooperative, CancellationToken token, string? menuMode = null)
    {
        token.ThrowIfCancellationRequested();
        var start = new ProcessStartInfo(file)
        {
            UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = directory,
            RedirectStandardOutput = true, RedirectStandardError = true
        };
        foreach (string arg in args) start.ArgumentList.Add(arg);
        start.Environment["TMP"] = start.Environment["TEMP"] = profile.Temp;
        start.Environment["DOTNET_BUNDLE_EXTRACT_BASE_DIR"] = Path.Combine(profile.Temp, "DotNetBundles");
        start.Environment.Remove("MKWCOMPILED_CANCEL_EVENT");
        if (menuMode != null) start.Environment["MKWIIRECOMP_MENU_MODE"] = menuMode;
        else start.Environment.Remove("MKWIIRECOMP_MENU_MODE");
        if (cooperative)
        {
            // LocalBuild.ps1 runs in Windows PowerShell 5.1 even when a PowerShell 7
            // host starts this launcher. Its built-in modules must resolve in 5.1.
            start.Environment["PSModulePath"] = string.Join(Path.PathSeparator,
                Path.Combine(Environment.SystemDirectory, @"WindowsPowerShell\v1.0\Modules"),
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                    @"WindowsPowerShell\Modules"));
        }
        // Setup observes this event and unwinds its transaction, including all compiler children.
        var name = @"Local\MKWiiRecomp-" + Guid.NewGuid().ToString("N");
        using var signal = cooperative ? new EventWaitHandle(false, EventResetMode.ManualReset, name) : null;
        if (signal != null) start.Environment["MKWCOMPILED_CANCEL_EVENT"] = name;
        using var child = Process.Start(start) ?? throw new IOException($"Windows could not start {file}.");
        using var registration = token.Register(() =>
        {
            if (signal != null) { signal.Set(); return; }
            try { if (!child.HasExited) child.Kill(entireProcessTree: true); }
            catch (InvalidOperationException) { }
            catch (System.ComponentModel.Win32Exception) when (child.HasExited) { }
        });
        // Continue draining if a message is malformed so the child can always finish and unlock.
        static async Task Pump(StreamReader reader, Action<string> consume)
        {
            Exception? failure = null;
            while (await reader.ReadLineAsync().ConfigureAwait(false) is { } line)
            {
                if (failure != null) continue;
                try { consume(line); } catch (Exception ex) { failure = ex; }
            }
            if (failure != null) throw new InvalidDataException($"Could not read WiiCompiled output: {failure.Message}", failure);
        }
        await Task.WhenAll(Pump(child.StandardOutput, stdout), Pump(child.StandardError, stderr), child.WaitForExitAsync()).ConfigureAwait(false);
        token.ThrowIfCancellationRequested();
        return child.ExitCode;
    }
}
