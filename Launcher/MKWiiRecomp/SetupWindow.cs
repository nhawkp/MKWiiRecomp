using System.Diagnostics;

namespace MKWiiRecomp;

internal sealed class SetupWindow : Form
{
    private readonly OfflineProfile profile;
    private readonly LocalBuild engine;
    private readonly Label instructions = new() { AutoSize = true, Dock = DockStyle.Fill, Margin = new Padding(3, 4, 3, 14) };
    private readonly Button retry = new() { Text = "Retry update", AutoSize = true, Visible = false };
    private readonly Label state = new() { AutoSize = true, Dock = DockStyle.Fill };
    private readonly ProgressBar progress = new() { Dock = DockStyle.Fill, Height = 18 };
    private readonly TextBox detail = new() { ReadOnly = true, Multiline = true, ScrollBars = ScrollBars.Vertical, Dock = DockStyle.Fill };
    private readonly Button choose = new() { Text = "Choose disc…", AutoSize = true };
    private readonly Button cancel = new() { Text = "Cancel build", AutoSize = true, Enabled = false };
    private readonly Button openLog = new() { Text = "Open log", AutoSize = true, Enabled = false };
    private CancellationTokenSource? active;
    private string? latestLog;
    private bool closeAfterCancel;
    public bool Built { get; private set; }

    public SetupWindow(OfflineProfile profile, LocalBuild engine, bool updateInstalled)
    {
        this.profile = profile;
        this.engine = engine;
        Text = "MKWiiRecomp";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(620, 320);
        MinimumSize = new Size(510, 330);
        var grid = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(18), ColumnCount = 1, RowCount = 6 };
        grid.ColumnStyles.Add(new(SizeType.Percent, 100));
        foreach (var row in new[] { SizeType.AutoSize, SizeType.AutoSize, SizeType.AutoSize, SizeType.Absolute, SizeType.Percent, SizeType.AutoSize })
            grid.RowStyles.Add(new(row, row == SizeType.Percent ? 100 : row == SizeType.Absolute ? 26 : 0));
        grid.Controls.Add(new Label { Text = updateInstalled ? "Updating MKWiiRecomp" : "Set up MKWiiRecomp",
            Font = new Font(Font.FontFamily, 17, FontStyle.Bold), AutoSize = true }, 0, 0);
        instructions.Text = updateInstalled
            ? "Rebuilding from the game files on this PC. Your saves and settings stay in place."
            : "Choose your NTSC-U Mario Kart Wii disc (RMCE01). Allow about 20 GB on this drive for setup.";
        grid.Controls.Add(instructions, 0, 1);
        state.Text = updateInstalled ? "Preparing update" : "Waiting for a disc image";
        grid.Controls.Add(state, 0, 2);
        grid.Controls.Add(progress, 0, 3);
        detail.Text = $"Game files\r\n{profile.Install}\r\n\r\nOffline saves\r\n{profile.Nand}";
        if (profile.RecoveryMessage != null) detail.Text = profile.RecoveryMessage + "\r\n\r\n" + detail.Text;
        grid.Controls.Add(detail, 0, 4);
        var buttons = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft };
        buttons.Controls.AddRange([choose, retry, cancel, openLog]);
        grid.Controls.Add(buttons, 0, 5);
        Controls.Add(grid);
        choose.Visible = !updateInstalled;
        if (updateInstalled)
        {
            Shown += async (_, _) => await BuildAsync(null);
            retry.Click += async (_, _) => await BuildAsync(null);
        }
        else AcceptButton = choose;
        choose.Click += async (_, _) => await ChooseAsync();
        cancel.Click += (_, _) => RequestCancel();
        openLog.Click += (_, _) =>
        {
            if (latestLog == null) return;
            try { Process.Start(new ProcessStartInfo(latestLog) { UseShellExecute = true })?.Dispose(); }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Open log"); }
        };
        FormClosing += (_, e) =>
        {
            if (active == null) return;
            e.Cancel = true;
            closeAfterCancel = true;
            RequestCancel();
        };
    }

    private void RequestCancel()
    {
        if (active == null) return;
        cancel.Enabled = false;
        state.Text = "Cancelling and closing the build tools…";
        active.Cancel();
    }

    private async Task ChooseAsync()
    {
        using var picker = new OpenFileDialog
        {
            Title = "Select your NTSC-U Mario Kart Wii disc",
            Filter = "Wii disc images|*.iso;*.wbfs;*.rvz;*.gcm;*.gcz;*.wia;*.ciso",
            CheckFileExists = true, RestoreDirectory = true
        };
        if (picker.ShowDialog(this) != DialogResult.OK) return;
        await BuildAsync(picker.FileName);
    }

    private async Task BuildAsync(string? disc)
    {
        using var cancellation = new CancellationTokenSource();
        active = cancellation;
        choose.Enabled = false;
        retry.Visible = false;
        AcceptButton = null;
        cancel.Enabled = true;
        openLog.Enabled = false;
        latestLog = null;
        progress.Value = 0;
        detail.Text = disc ?? $"Game files\r\n{profile.Install}\r\n\r\nOffline saves\r\n{profile.Nand}";
        var updates = new Progress<BuildStep>(step =>
        {
            if (IsDisposed || active != cancellation || cancellation.IsCancellationRequested) return;
            progress.Value = step.Percent;
            state.Text = $"{step.Percent}%   {step.Message}";
        });
        try
        {
            using var log = new RunLog(profile, disc == null ? "update" : "setup");
            latestLog = log.FileName;
            openLog.Enabled = true;
            await engine.BuildAsync(disc, updates, log, cancellation.Token);
            Built = true;
        }
        catch (DiscRequiredException ex)
        {
            instructions.Text = ex.Message;
            state.Text = "Waiting for a disc image";
            choose.Visible = true;
        }
        catch (OperationCanceledException) { state.Text = "Build cancelled."; }
        catch (Exception ex)
        {
            RunLog.RecordFailure(latestLog, ex);
            state.Text = "Setup stopped";
            detail.Text = ex.Message + (latestLog == null ? "" : "\r\n\r\nLog: " + latestLog);
        }
        finally
        {
            active = null;
            cancel.Enabled = false;
            choose.Enabled = true;
            if (!Built && !closeAfterCancel)
            {
                retry.Visible = !choose.Visible;
                AcceptButton = choose.Visible ? choose : retry;
            }
        }
        if (Built || closeAfterCancel) Close();
    }
}
