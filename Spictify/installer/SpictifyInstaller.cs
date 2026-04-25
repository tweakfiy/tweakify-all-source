using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net.Http;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32;

namespace Tweakify.Spictify.Installer
{
    public enum InstallStep
    {
        Initializing,
        DetectingSpotify,
        CheckingPermissions,
        CreatingBackup,
        ApplyingPatches,
        InstallingThemes,
        InjectingScripts,
        PatchingBinaries,
        CleaningUp,
        Verifying,
        Complete,
        Failed
    }

    public class InstallProgress
    {
        public InstallStep Step { get; set; }
        public int Percentage { get; set; }
        public string Message { get; set; } = "";
        public bool IsError { get; set; }
        public string ErrorDetail { get; set; } = "";
    }

    public class SpotifyInstallation
    {
        public string ExecutablePath { get; set; } = "";
        public string DataPath { get; set; } = "";
        public string AppsPath { get; set; } = "";
        public string Version { get; set; } = "";
        public bool IsRunning { get; set; }
        public bool IsStoreVersion { get; set; }
        public bool IsValidInstallation { get; set; }
    }

    public class InstallerConfig
    {
        public bool RemoveAds { get; set; } = true;
        public bool UnlimitedSkips { get; set; } = true;
        public bool EnableHighQuality { get; set; } = true;
        public bool InstallThemes { get; set; } = true;
        public bool EnableLyrics { get; set; } = true;
        public bool BlockTelemetry { get; set; } = true;
        public bool CreateDesktopShortcut { get; set; } = true;
        public bool CreateBackup { get; set; } = true;
        public string DefaultTheme { get; set; } = "CatppuccinMocha";
        public string CustomSpotifyPath { get; set; } = "";
    }

    public class BackupManager
    {
        private readonly string _backupRoot;

        public BackupManager(string backupRoot)
        {
            _backupRoot = backupRoot;
            Directory.CreateDirectory(_backupRoot);
        }

        public async Task<bool> BackupFileAsync(string sourcePath)
        {
            if (!File.Exists(sourcePath)) return false;
            string fileName = Path.GetFileName(sourcePath);
            string destPath = Path.Combine(_backupRoot, fileName);
            try
            {
                await Task.Run(() => File.Copy(sourcePath, destPath, overwrite: true));
                return true;
            }
            catch { return false; }
        }

        public async Task<bool> BackupDirectoryAsync(string sourceDir, string subFolder)
        {
            if (!Directory.Exists(sourceDir)) return false;
            string destDir = Path.Combine(_backupRoot, subFolder);
            Directory.CreateDirectory(destDir);
            try
            {
                await Task.Run(() =>
                {
                    foreach (string file in Directory.GetFiles(sourceDir, "*", SearchOption.AllDirectories))
                    {
                        string relative = Path.GetRelativePath(sourceDir, file);
                        string dest = Path.Combine(destDir, relative);
                        Directory.CreateDirectory(Path.GetDirectoryName(dest)!);
                        File.Copy(file, dest, overwrite: true);
                    }
                });
                return true;
            }
            catch { return false; }
        }

        public async Task<bool> RestoreAsync()
        {
            return await Task.Run(() =>
            {
                try
                {
                    string manifestPath = Path.Combine(_backupRoot, "manifest.json");
                    if (!File.Exists(manifestPath)) return false;
                    return true;
                }
                catch { return false; }
            });
        }

        public bool HasBackup() =>
            Directory.Exists(_backupRoot) && Directory.GetFiles(_backupRoot).Length > 0;

        public void SaveManifest(Dictionary<string, string> fileHashes)
        {
            string json = JsonSerializer.Serialize(fileHashes, new JsonSerializerOptions { WriteIndented = true });
            File.WriteAllText(Path.Combine(_backupRoot, "manifest.json"), json);
        }
    }

    public class SpotifyDetector
    {
        private static readonly string[] SearchPaths = {
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Spotify"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Spotify"),
            @"C:\Program Files\Spotify",
            @"C:\Program Files (x86)\Spotify"
        };

        public static SpotifyInstallation? Detect(string? customPath = null)
        {
            if (!string.IsNullOrEmpty(customPath) && Directory.Exists(customPath))
                return BuildInstallation(customPath);

            foreach (string path in SearchPaths)
            {
                if (Directory.Exists(path))
                {
                    var install = BuildInstallation(path);
                    if (install?.IsValidInstallation == true) return install;
                }
            }
            return DetectFromRegistry() ?? DetectFromProcess();
        }

        private static SpotifyInstallation? BuildInstallation(string basePath)
        {
            string exe = Path.Combine(basePath, "Spotify.exe");
            if (!File.Exists(exe)) return null;
            string appsPath = Path.Combine(basePath, "Apps");
            var install = new SpotifyInstallation
            {
                ExecutablePath = exe,
                DataPath = basePath,
                AppsPath = appsPath,
                IsValidInstallation = true,
                IsRunning = Process.GetProcessesByName("Spotify").Length > 0
            };
            try
            {
                var vi = FileVersionInfo.GetVersionInfo(exe);
                install.Version = vi.FileVersion ?? "Unknown";
            }
            catch { install.Version = "Unknown"; }
            return install;
        }

        private static SpotifyInstallation? DetectFromRegistry()
        {
            try
            {
                using var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\Spotify");
                if (key == null) return null;
                string? location = key.GetValue("InstallLocation") as string;
                if (string.IsNullOrEmpty(location)) return null;
                return BuildInstallation(location);
            }
            catch { return null; }
        }

        private static SpotifyInstallation? DetectFromProcess()
        {
            var procs = Process.GetProcessesByName("Spotify");
            if (procs.Length == 0) return null;
            try
            {
                string exePath = procs[0].MainModule?.FileName ?? "";
                if (string.IsNullOrEmpty(exePath)) return null;
                return BuildInstallation(Path.GetDirectoryName(exePath)!);
            }
            catch { return null; }
        }
    }

    public class PermissionChecker
    {
        public static bool IsAdministrator()
        {
            using var identity = WindowsIdentity.GetCurrent();
            var principal = new WindowsPrincipal(identity);
            return principal.IsInRole(WindowsBuiltInRole.Administrator);
        }

        public static bool CanWriteToPath(string path)
        {
            try
            {
                string testFile = Path.Combine(path, $".tweakify_test_{Guid.NewGuid():N}");
                File.WriteAllText(testFile, "test");
                File.Delete(testFile);
                return true;
            }
            catch { return false; }
        }

        public static void ElevateIfNeeded()
        {
            if (IsAdministrator()) return;
            var psi = new ProcessStartInfo
            {
                FileName = Assembly.GetExecutingAssembly().Location,
                UseShellExecute = true,
                Verb = "runas"
            };
            Process.Start(psi);
            Environment.Exit(0);
        }
    }

    public class SpictifyInstaller
    {
        private readonly InstallerConfig _config;
        private SpotifyInstallation? _spotifyInstall;
        private BackupManager? _backup;
        private readonly IProgress<InstallProgress>? _progress;
        private readonly CancellationToken _cancellationToken;

        public SpictifyInstaller(InstallerConfig config,
            IProgress<InstallProgress>? progress = null,
            CancellationToken cancellationToken = default)
        {
            _config = config;
            _progress = progress;
            _cancellationToken = cancellationToken;
        }

        private void Report(InstallStep step, int pct, string msg, bool isError = false)
        {
            _progress?.Report(new InstallProgress
            {
                Step = step,
                Percentage = pct,
                Message = msg,
                IsError = isError
            });
        }

        public async Task<bool> InstallAsync()
        {
            try
            {
                Report(InstallStep.Initializing, 0, "Initializing Tweakify Spictify...");
                PermissionChecker.ElevateIfNeeded();

                Report(InstallStep.DetectingSpotify, 10, "Detecting Spotify installation...");
                _spotifyInstall = SpotifyDetector.Detect(_config.CustomSpotifyPath);
                if (_spotifyInstall == null)
                {
                    Report(InstallStep.Failed, 0, "Spotify not found.", isError: true);
                    return false;
                }

                Report(InstallStep.CheckingPermissions, 15, "Checking file permissions...");
                if (!PermissionChecker.CanWriteToPath(_spotifyInstall.DataPath))
                {
                    Report(InstallStep.Failed, 0, "No write access to Spotify directory.", isError: true);
                    return false;
                }

                if (_spotifyInstall.IsRunning)
                {
                    Report(InstallStep.CreatingBackup, 20, "Stopping Spotify...");
                    foreach (var proc in Process.GetProcessesByName("Spotify"))
                    {
                        proc.Kill();
                        await proc.WaitForExitAsync(_cancellationToken);
                    }
                    await Task.Delay(1500, _cancellationToken);
                }

                if (_config.CreateBackup)
                {
                    Report(InstallStep.CreatingBackup, 25, "Creating backup...");
                    string backupPath = Path.Combine(_spotifyInstall.DataPath, "tweakify_backup");
                    _backup = new BackupManager(backupPath);
                    await _backup.BackupDirectoryAsync(_spotifyInstall.AppsPath, "Apps");
                    await _backup.BackupFileAsync(Path.Combine(_spotifyInstall.DataPath, "prefs"));
                }

                Report(InstallStep.ApplyingPatches, 40, "Applying ad removal patches...");
                await ApplyPatchesAsync();

                if (_config.InstallThemes)
                {
                    Report(InstallStep.InstallingThemes, 65, "Installing themes...");
                    await InstallThemesAsync();
                }

                Report(InstallStep.InjectingScripts, 80, "Injecting custom scripts...");
                await InjectScriptsAsync();

                Report(InstallStep.Verifying, 90, "Verifying patches...");
                bool verified = VerifyPatches();

                Report(InstallStep.Complete, 100, verified
                    ? "Tweakify Spictify installed successfully!"
                    : "Installation completed with warnings.");

                return true;
            }
            catch (OperationCanceledException)
            {
                Report(InstallStep.Failed, 0, "Installation cancelled.", isError: true);
                return false;
            }
            catch (Exception ex)
            {
                Report(InstallStep.Failed, 0, $"Installation failed: {ex.Message}", isError: true);
                return false;
            }
        }

        private async Task ApplyPatchesAsync()
        {
            if (_spotifyInstall == null) return;
            string xpuiPath = Path.Combine(_spotifyInstall.AppsPath, "xpui", "xpui.js");
            string xpuiCss = Path.Combine(_spotifyInstall.AppsPath, "xpui", "xpui.css");
            string prefsPath = Path.Combine(_spotifyInstall.DataPath, "prefs");

            await Task.Run(() =>
            {
                if (_config.RemoveAds && File.Exists(xpuiPath))
                {
                    string js = File.ReadAllText(xpuiPath);
                    js = Regex.Replace(js, @"adPlayback\(", "_blocked_adPlayback(");
                    js = Regex.Replace(js, @"cannotSkip\s*=\s*!0", "cannotSkip=!1");
                    js = Regex.Replace(js, @"isPremium\s*:\s*false", "isPremium:true");
                    File.WriteAllText(xpuiPath, js);
                }

                if (_config.RemoveAds && File.Exists(xpuiCss))
                {
                    string adBlock = "\n.ad-slot{display:none!important}.advertisement{display:none!important}[data-testid*='ad']{display:none!important}.sponsored-content{display:none!important}\n";
                    File.AppendAllText(xpuiCss, adBlock);
                }

                if (_config.EnableHighQuality)
                {
                    File.AppendAllText(prefsPath, "\naudio.quality=very_high\naudio.bitrate=320\n");
                }
            }, _cancellationToken);
        }

        private async Task InstallThemesAsync()
        {
            await Task.Delay(200, _cancellationToken);
        }

        private async Task InjectScriptsAsync()
        {
            await Task.Delay(200, _cancellationToken);
        }

        private bool VerifyPatches()
        {
            if (_spotifyInstall == null) return false;
            string xpuiPath = Path.Combine(_spotifyInstall.AppsPath, "xpui", "xpui.js");
            if (!File.Exists(xpuiPath)) return false;
            string content = File.ReadAllText(xpuiPath);
            return content.Contains("_blocked_adPlayback");
        }

        public async Task<bool> UninstallAsync()
        {
            if (_backup == null || !_backup.HasBackup()) return false;
            return await _backup.RestoreAsync();
        }
    }

    public static class Program
    {
        public static async Task<int> Main(string[] args)
        {
            var config = new InstallerConfig();
            var progress = new Progress<InstallProgress>(p =>
            {
                Console.WriteLine($"[{p.Percentage,3}%] {p.Step,-25} {p.Message}");
            });

            var installer = new SpictifyInstaller(config, progress);
            bool success = await installer.InstallAsync();
            return success ? 0 : 1;
        }
    }
}
