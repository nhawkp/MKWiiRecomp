using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using WiiCompiled.Setup.Common;

namespace MKWiiRecomp;

// Quiver overlays archive updates but can remove the entire app folder on
// uninstall. Keep the portable profile authoritative and a private recovery
// copy outside that folder. Never edit Quiver's catalog or backup database.
internal sealed class QuiverProfile(string appDirectory)
{
    private const string CatalogFolder = "MarioKartWii-MKWiiRecomp";
    private const string GithubFolder = "MKWiiRecomp";
    private const string Save = "NAND/title/00010004/524d4345/data/rksys.dat";

    private static string ArchiveFor(string folder)
    {
        // Separate Windows users, libraries and side-by-side installs.
        var path = Path.TrimEndingDirectorySeparator(Path.GetFullPath(folder)).ToUpperInvariant();
        var id = Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(path)))[..16];
        var local = Environment.GetEnvironmentVariable("LOCALAPPDATA");
        if (string.IsNullOrWhiteSpace(local) || !Path.IsPathFullyQualified(local))
            local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if (string.IsNullOrWhiteSpace(local)) throw new IOException("Windows local app data is unavailable.");
        return Path.Combine(local, "MKWiiRecomp", "Quiver", id, "Profile.zip");
    }

    // Only profile files, including the complete NAND and per-device mappings.
    // Do not follow links into another installation or collect shader caches.
    private static IEnumerable<string> Files(string root, string relative = "")
    {
        var directory = Path.Combine(root, relative);
        OfflineProfile.RejectLink(directory);
        foreach (var path in Directory.EnumerateFileSystemEntries(directory).Order(StringComparer.OrdinalIgnoreCase))
        {
            var name = Path.GetFileName(path);
            var entry = relative.Length == 0 ? name : relative + "/" + name;
            if (relative.Length == 0 && (name.Equals("Cache", StringComparison.OrdinalIgnoreCase) ||
                name.Equals("Logs", StringComparison.OrdinalIgnoreCase) ||
                name.Equals("texture_replacements", StringComparison.OrdinalIgnoreCase))) continue;
            OfflineProfile.RejectLink(path);
            if (Directory.Exists(path))
            {
                foreach (var child in Files(root, entry)) yield return child;
            }
            else yield return entry;
        }
    }

    internal static bool IsRestoredProfile(string data)
    {
        return Recognized(data, Files(data).ToArray());
    }

    private static bool Recognized(string data, string[] files)
    {
        if (files.Contains(Save, StringComparer.OrdinalIgnoreCase))
        {
            using var input = File.OpenRead(Path.Combine(data, Save));
            Span<byte> header = stackalloc byte[8];
            return input.ReadAtLeast(header, header.Length, false) == header.Length && header.SequenceEqual("RKSD0006"u8);
        }
        var config = Path.Combine(data, RuntimeConfiguration.ConfigFileName);
        return files.Contains(RuntimeConfiguration.ConfigFileName, StringComparer.OrdinalIgnoreCase) &&
            RuntimeConfiguration.GetPath(config, "dvd_root") is "../Install/GameAssets/DATA" or "../Build/GameAssets/DATA";
    }

    // Called while holding this profile's session lock, before setup touches
    // the config and after a successful build or game exit.
    public void BackUp(OfflineProfile profile, RunLog log)
    {
        try
        {
            var files = Files(profile.UserData).ToArray();
            if (files.Length == 0) return;
            if (!Recognized(profile.UserData, files))
            {
                log.Write("No valid RMCE01 save or portable configuration to back up. Kept existing recovery copies.");
                return;
            }
            var archive = ArchiveFor(appDirectory);
            var directory = Path.GetDirectoryName(archive)!;
            var quiver = Path.GetDirectoryName(directory)!;
            OfflineProfile.RejectLink(Path.GetDirectoryName(quiver)!);
            OfflineProfile.RejectLink(quiver);
            OfflineProfile.RejectLink(directory);
            Directory.CreateDirectory(directory);
            OfflineProfile.RejectLink(archive);
            var previous = Path.Combine(directory, "Previous.zip");
            OfflineProfile.RejectLink(previous);
            if (File.Exists(archive))
            {
                using var current = ZipFile.OpenRead(archive);
                // A partial restore must never displace the only complete save.
                if (!files.Contains(Save, StringComparer.OrdinalIgnoreCase) && current.GetEntry(Save) != null)
                {
                    log.Write("Kept the recovery copy because the live profile has no RMCE01 save.");
                    return;
                }
                if (SameContents(current, profile.UserData, files)) return;
            }
            var temp = Path.Combine(directory, Guid.NewGuid().ToString("N") + ".tmp");
            try
            {
                using (var zip = ZipFile.Open(temp, ZipArchiveMode.Create))
                    foreach (var file in files)
                        zip.CreateEntryFromFile(Path.Combine(profile.UserData, file), file, CompressionLevel.Fastest);

                if (File.Exists(archive)) File.Replace(temp, archive, previous);
                else File.Move(temp, archive);
                log.Write($"Saved the Quiver recovery copy at {archive}.");
            }
            finally { File.Delete(temp); }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or InvalidDataException)
        {
            // A read-only backup location should not lock the player out of their game.
            log.Write($"Could not refresh the Quiver recovery copy. {ex.Message}");
        }
    }

    // Rebuilding can touch Config.toml without changing its contents. Don't
    // rotate the previous save out of retention for a timestamp change.
    private static bool SameContents(ZipArchive archive, string data, string[] files)
    {
        if (files.Length != archive.Entries.Count) return false;
        foreach (var file in files)
        {
            var entry = archive.GetEntry(file);
            if (entry == null) return false;
            using var live = File.OpenRead(Path.Combine(data, file));
            if (entry.Length != live.Length) return false;
            using var saved = entry.Open();
            if (!SHA256.HashData(live).AsSpan().SequenceEqual(SHA256.HashData(saved))) return false;
        }
        return true;
    }

    // A restore is one directory rename, never a merge. A concurrent restore
    // or even a single pre-existing UserData folder takes precedence.
    public string? Restore(OfflineProfile profile)
    {
        if (Directory.Exists(profile.UserData)) return null;
        string archive = ArchiveFor(appDirectory);
        var stage = Path.Combine(profile.Temp, "restore-" + Guid.NewGuid().ToString("N"));
        try
        {
            if (!File.Exists(archive))
            {
                // A GitHub URL added to Quiver and its catalog entry have
                // distinct app folders. Only import in the upgrade direction.
                if (!Path.GetFileName(appDirectory).Equals(CatalogFolder, StringComparison.OrdinalIgnoreCase))
                    return null;
                var old = Path.Combine(Path.GetDirectoryName(appDirectory)!, GithubFolder);
                OfflineProfile.RejectLink(old);
                var root = Path.Combine(old, "OfflineData");
                var data = Path.Combine(root, PortableRoot.UserDataDirectoryName);
                if (File.Exists(Path.Combine(old, ".quiver-version")) && OfflineProfile.IsOwned(root) && Directory.Exists(data))
                {
                    var session = Path.Combine(root, "session.lock");
                    OfflineProfile.RejectLink(session);
                    using var held = LockSource(session);
                    if (IsRestoredProfile(data))
                    {
                        foreach (var file in Files(data))
                        {
                            var to = Path.Combine(stage, file);
                            Directory.CreateDirectory(Path.GetDirectoryName(to)!);
                            File.Copy(Path.Combine(data, file), to);
                        }
                        Directory.Move(stage, profile.UserData);
                        return "Copied saves and settings from the existing Quiver GitHub installation.";
                    }
                }
                archive = ArchiveFor(old);
                if (!File.Exists(archive)) return null;
            }

            OfflineProfile.RejectLink(archive);
            ZipFile.ExtractToDirectory(archive, stage);
            if (!IsRestoredProfile(stage))
                throw new InvalidDataException($"Could not verify the saved profile in {archive}. The archive was left in place.");
            Directory.Move(stage, profile.UserData);
            return "Restored your Quiver saves and settings from the local recovery copy.";
        }
        finally
        {
            if (Directory.Exists(stage)) Directory.Delete(stage, true);
        }
    }

    private static FileStream LockSource(string path)
    {
        try { return new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.None); }
        catch (IOException ex) when ((ex.HResult & 0xffff) is 32 or 33)
        {
            throw new IOException("Close the original MKWiiRecomp installation, then launch the catalog entry again to copy your profile.", ex);
        }
    }
}
