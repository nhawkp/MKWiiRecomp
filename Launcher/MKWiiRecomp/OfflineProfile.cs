using System.Diagnostics;
using System.Text;
using WiiCompiled.Setup.Common;

namespace MKWiiRecomp;

internal sealed class OfflineProfile : IDisposable
{
    private const string OwnerFile = ".mkwii-recomp";
    private const string Identity = "MKWiiRecomp / RMCE01 / 1\n";
    private readonly FileStream session;

    public string Root { get; }
    public string Install { get; }
    public QuiverProfile? Quiver { get; }
    public string? RecoveryMessage { get; }
    public string UserData => Path.Combine(Root, PortableRoot.UserDataDirectoryName);
    public string Nand => Path.Combine(UserData, "NAND");
    public string Temp => Path.Combine(Root, "Temp");
    public string Logs => Path.Combine(Root, "LauncherLogs");
    public string RuntimeLogs => Path.Combine(UserData, "Logs");
    public string Helper => Path.Combine(Install, "WiiCompiled-Setup.exe");
    private string Base => Path.Combine(Install, "Base");
    public string NativeGame => Path.Combine(Base, "MKWiiRecomp.exe");
    public bool HasInstallation => File.Exists(Path.Combine(Install, "install-state.json"));

    private bool NativeIsCurrent()
    {
        if (!File.Exists(NativeGame)) return false;
        var native = FileVersionInfo.GetVersionInfo(NativeGame);
        var launcher = typeof(OfflineProfile).Assembly.GetName().Version!;
        return native.ProductName == "MKWiiRecomp" && native.ProductMajorPart == launcher.Major &&
               native.ProductMinorPart == launcher.Minor && native.ProductBuildPart == launcher.Build;
    }
    private string GameData => Path.Combine(Install, "GameAssets", "DATA");
    private string Sys => Path.Combine(GameData, "sys");

    public OfflineProfile(string appDirectory, bool allowCreate)
    {
        Root = Path.Combine(appDirectory, "OfflineData");
        if (File.Exists(Path.Combine(appDirectory, ".quiver-version")))
            Quiver = new QuiverProfile(appDirectory);
        // Quiver excludes Build from automatic save discovery. Keep every existing
        // installation at its original path, even when launched outside Quiver.
        var install = Path.Combine(Root, "Install");
        var build = Path.Combine(Root, "Build");
        Install = !Directory.Exists(install) && (Quiver != null || Directory.Exists(build)) ? build : install;
        if (!Directory.Exists(Root))
        {
            if (!allowCreate) throw SetupRequired();
            CreateOwnedRoot(appDirectory);
        }
        RejectLink(Root);
        var owner = Path.Combine(Root, OwnerFile);
        RejectLink(owner);
        // A Quiver restore of just UserData can arrive before the first launch.
        // Never claim an unrelated directory or replace an existing ownership marker.
        if (Quiver != null && allowCreate && !File.Exists(owner) && Directory.Exists(UserData) &&
            Directory.EnumerateFileSystemEntries(Root).All(p => p.Equals(UserData, StringComparison.OrdinalIgnoreCase)) &&
            QuiverProfile.IsRestoredProfile(UserData))
        {
            using var writer = new StreamWriter(new FileStream(owner, FileMode.CreateNew, FileAccess.Write, FileShare.None));
            writer.Write(Identity);
        }
        if (!IsOwned(Root))
            throw new IOException($"The existing folder is not owned by this launcher. Extract the app into a different writable folder.\n\n{Root}");

        var lockPath = Path.Combine(Root, "session.lock");
        RejectLink(lockPath);
        try { session = new FileStream(lockPath, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None); }
        catch (IOException ex) when ((ex.HResult & 0xffff) is 32 or 33)
        { throw new IOException("This copy of MKWiiRecomp is already running. Close the other setup or game window and try again.", ex); }

        try
        {
            var marker = Path.Combine(Root, PortableRoot.MarkerFileName);
            RejectLink(marker);
            // Re-establish our own marker before the backend can resolve its config.
            if (!File.Exists(marker)) File.WriteAllText(marker, "MKWiiRecomp\n");
            foreach (var dir in new[] { Logs, Temp })
            {
                RejectLink(dir);
                Directory.CreateDirectory(dir);
            }
            RejectLink(UserData);
            if (Quiver != null && !Directory.Exists(UserData))
                RecoveryMessage = Quiver.Restore(this);
            Directory.CreateDirectory(UserData);
            RejectLink(Nand);
            Directory.CreateDirectory(Nand);
            CheckIsolation();
        }
        catch { session.Dispose(); throw; }
    }

    private void CreateOwnedRoot(string parent)
    {
        var staging = Path.Combine(parent, ".offline-init-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(staging);
        try
        {
            File.WriteAllText(Path.Combine(staging, OwnerFile), Identity);
            File.WriteAllText(Path.Combine(staging, PortableRoot.MarkerFileName), "MKWiiRecomp\n");
            try { Directory.Move(staging, Root); }
            catch (IOException) when (Directory.Exists(Root)) { /* A concurrent first launch won. */ }
        }
        finally
        {
            if (Directory.Exists(staging))
            {
                File.Delete(Path.Combine(staging, OwnerFile));
                File.Delete(Path.Combine(staging, PortableRoot.MarkerFileName));
                Directory.Delete(staging);
            }
        }
    }

    public void CheckIsolation()
    {
        var config = Path.Combine(UserData, RuntimeConfiguration.ConfigFileName);
        foreach (var path in new[] { UserData, Nand, config, Install, Base, Path.Combine(Install, "install-state.json"),
            Path.Combine(Install, "GameAssets"), GameData, Sys, Path.Combine(GameData, "files"),
            Path.Combine(GameData, "files", "rel"), Path.Combine(Sys, "boot.bin"), Path.Combine(Sys, "fst.bin"),
            Path.Combine(Sys, "main.dol"), Path.Combine(GameData, "files", "rel", "StaticR.rel") }) RejectLink(path);
        if (!string.Equals(PortableRoot.TryFind(Base), Root, StringComparison.OrdinalIgnoreCase) ||
            !string.Equals(RuntimeConfiguration.ResolveConfigPath(Install), config, StringComparison.OrdinalIgnoreCase))
            throw new IOException("The portable marker resolves outside this profile. Restore the extracted folder layout before launching.");
        var configured = RuntimeConfiguration.GetResolvedPath(config, "nand_root");
        if (configured != null && !string.Equals(Path.TrimEndingDirectorySeparator(configured), Nand, StringComparison.OrdinalIgnoreCase))
            throw new IOException($"This configuration points to a different NAND. Remove the nand_root override in {config} to use the private NAND.");
        // Check actual writability using a new file without opening an existing save.
        using var probe = new FileStream(Path.Combine(Nand, ".probe-" + Guid.NewGuid().ToString("N")),
            FileMode.CreateNew, FileAccess.Write, FileShare.None, 1, FileOptions.DeleteOnClose);
        probe.WriteByte(1);
    }

    internal static bool IsOwned(string root)
    {
        RejectLink(root);
        var owner = Path.Combine(root, OwnerFile);
        RejectLink(owner);
        return File.Exists(owner) && File.ReadAllText(owner) == Identity;
    }

    internal static void RejectLink(string path)
    {
        try
        {
            if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                throw new IOException($"The private profile contains a redirected path. Choose a fresh app folder.\n\n{path}");
        }
        catch (FileNotFoundException) { }
        catch (DirectoryNotFoundException) { }
    }

    public bool BaseIsInstalled()
    {
        if (!File.Exists(Helper) || !HasInstallation ||
            !NativeIsCurrent() || !File.Exists(Path.Combine(Sys, "fst.bin"))) return false;
        var boot = Path.Combine(Sys, "boot.bin");
        if (!File.Exists(boot)) return false;
        using var input = File.OpenRead(boot);
        Span<byte> id = stackalloc byte[6];
        return input.Length >= id.Length && input.ReadAtLeast(id, id.Length, throwOnEndOfStream: false) == id.Length &&
               Encoding.ASCII.GetString(id) == "RMCE01";
    }

    public static InvalidOperationException SetupRequired() =>
        new("Open MKWiiRecomp.exe without arguments and choose your RMCE01 disc image to finish setup.");

    public void Dispose() => session.Dispose();
}
