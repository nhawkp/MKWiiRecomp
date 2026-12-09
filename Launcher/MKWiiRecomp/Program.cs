namespace MKWiiRecomp;

internal static class Program
{
    [STAThread]
    private static int Main(string[] args)
    {
        bool playOnly = args is ["--play"];
        bool openMenu = args is ["--menu"];
        bool forceSetup = args is ["--setup"];
        bool installOnly = args is ["--install", _];
        string? currentLog = null;
        try
        {
            ApplicationConfiguration.Initialize();
            if (args.Length != 0 && !playOnly && !openMenu && !forceSetup && !installOnly)
                throw new ArgumentException("Open MKWiiRecomp.exe for setup or play. Use --menu for game settings, --play to require an existing build, --setup to rebuild, or --install followed by a disc path for unattended setup.");
            var folder = Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory);
            using var profile = new OfflineProfile(folder, allowCreate: !playOnly);
            var engine = new LocalBuild(profile, folder);

            if (installOnly)
            {
                using var log = new RunLog(profile, "setup");
                currentLog = log.FileName;
                engine.InstallAsync(args[1], new ConsoleProgress(), log, CancellationToken.None).GetAwaiter().GetResult();
                return 0;
            }
            if (forceSetup || !profile.BaseIsInstalled())
            {
                if (playOnly) throw OfflineProfile.SetupRequired();
                using var window = new SetupWindow(profile, engine);
                Application.Run(window);
                if (!window.Built) return 0;
            }
            using var gameLog = new RunLog(profile, "play");
            currentLog = gameLog.FileName;
            return engine.PlayAsync(gameLog, playOnly ? "direct" : openMenu ? "settings" : "title").GetAwaiter().GetResult();
        }
        catch (Exception ex)
        {
            RunLog.RecordFailure(currentLog, ex);
            var message = ex.Message;
            if (currentLog != null && !message.Contains(currentLog, StringComparison.OrdinalIgnoreCase))
                message += "\n\nLog: " + currentLog;
            Console.Error.WriteLine(message);
            if (!installOnly && !playOnly)
                MessageBox.Show(message, "MKWiiRecomp", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }

    private sealed class ConsoleProgress : IProgress<BuildStep>
    {
        public void Report(BuildStep step) => Console.Out.WriteLine($"[{step.Percent,3}%] {step.Message}");
    }
}
