namespace MKWiiRecomp;

internal static class Program
{
    [STAThread]
    private static int Main(string[] args)
    {
        bool playOnly = args is ["--play"];
        bool openMenu = args is ["--menu"];
        bool forceSetup = args is ["--setup"];
        bool updateOnly = args is ["--update"];
        bool installOnly = args is ["--install", _];
        string? currentLog = null;
        try
        {
            ApplicationConfiguration.Initialize();
            if (args.Length != 0 && !playOnly && !openMenu && !forceSetup && !installOnly && !updateOnly)
                throw new ArgumentException("Open MKWiiRecomp.exe for setup or play. Use --menu for game settings, --play to require an existing installation, --update to refresh it, --setup to rebuild, or --install followed by a disc path for unattended setup.");
            var folder = Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory);
            using var profile = new OfflineProfile(folder, allowCreate: !playOnly && !updateOnly);
            var engine = new LocalBuild(profile, folder);

            if (installOnly || updateOnly || playOnly)
            {
                if (installOnly || !profile.BaseIsInstalled())
                {
                    if (!installOnly && !profile.HasInstallation) throw OfflineProfile.SetupRequired();
                    using var log = new RunLog(profile, installOnly ? "setup" : "update");
                    currentLog = log.FileName;
                    engine.BuildAsync(installOnly ? args[1] : null, new ConsoleProgress(), log, CancellationToken.None).GetAwaiter().GetResult();
                }
                if (!playOnly) return 0;
            }
            else if (forceSetup || !profile.BaseIsInstalled())
            {
                using var window = new SetupWindow(profile, engine, updateInstalled: !forceSetup && profile.HasInstallation);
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
            if (!installOnly && !playOnly && !updateOnly)
                MessageBox.Show(message, "MKWiiRecomp", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }

    private sealed class ConsoleProgress : IProgress<BuildStep>
    {
        public void Report(BuildStep step) => Console.Out.WriteLine($"[{step.Percent,3}%] {step.Message}");
    }
}
