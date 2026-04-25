using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Management;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.ServiceProcess;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32;

namespace Tweakify.PCTweaks.Debloat
{
    public enum AppCategory { UWP, Win32, Service, Feature, ScheduledTask, ContextMenu }
    public enum RemovalRisk { Safe, Moderate, High }
    public enum RemovalMethod { Winget, PowerShell, Registry, ServiceStop, DISM }

    public class AppEntry
    {
        public string Id { get; set; } = "";
        public string DisplayName { get; set; } = "";
        public string Description { get; set; } = "";
        public AppCategory Category { get; set; }
        public RemovalRisk Risk { get; set; }
        public RemovalMethod Method { get; set; }
        public string PackageName { get; set; } = "";
        public string ServiceName { get; set; } = "";
        public bool IsRecommended { get; set; }
        public List<string> Tags { get; set; } = new();
    }

    public class DebloatResult
    {
        public string AppId { get; set; } = "";
        public bool Success { get; set; }
        public string Message { get; set; } = "";
        public TimeSpan Duration { get; set; }
        public bool RequiresReboot { get; set; }
    }

    public static class DebloatDatabase
    {
        public static IReadOnlyList<AppEntry> GetAll() => new List<AppEntry>
        {
            new() {
                Id = "cortana", DisplayName = "Cortana", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.549981C3F5F10",
                Description = "Microsoft Cortana virtual assistant. Can be safely removed if not used.",
                Tags = new() { "microsoft", "assistant", "telemetry" }
            },
            new() {
                Id = "bing_news", DisplayName = "Microsoft News", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.BingNews",
                Description = "Bing News app. Bloatware for most users.",
                Tags = new() { "microsoft", "news", "bing" }
            },
            new() {
                Id = "bing_weather", DisplayName = "MSN Weather", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.BingWeather",
                Description = "Bing Weather app.",
                Tags = new() { "microsoft", "weather" }
            },
            new() {
                Id = "xbox_app", DisplayName = "Xbox App", Category = AppCategory.UWP,
                Risk = RemovalRisk.Moderate, Method = RemovalMethod.PowerShell, IsRecommended = false,
                PackageName = "Microsoft.GamingApp",
                Description = "Xbox gaming app. Remove only if you don't use Xbox Game Pass.",
                Tags = new() { "xbox", "gaming", "microsoft" }
            },
            new() {
                Id = "xbox_gamebar", DisplayName = "Xbox Game Bar", Category = AppCategory.UWP,
                Risk = RemovalRisk.Moderate, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.XboxGamingOverlay",
                Description = "Game bar overlay. Disable for better gaming performance.",
                Tags = new() { "xbox", "gaming", "overlay", "performance" }
            },
            new() {
                Id = "teams_personal", DisplayName = "Microsoft Teams (Personal)", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "MSTeams",
                Description = "Personal Teams version pre-installed in Windows 11. Not needed for most users.",
                Tags = new() { "microsoft", "teams", "chat" }
            },
            new() {
                Id = "onedrive", DisplayName = "OneDrive", Category = AppCategory.Win32,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = false,
                PackageName = "Microsoft OneDrive",
                Description = "Cloud storage client. Can be safely removed if you use other cloud services.",
                Tags = new() { "microsoft", "cloud", "storage" }
            },
            new() {
                Id = "diag_tracking", DisplayName = "DiagTrack (Connected User Experiences)", Category = AppCategory.Service,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.ServiceStop, IsRecommended = true,
                ServiceName = "DiagTrack",
                Description = "Telemetry service that sends usage data to Microsoft. Safe to disable.",
                Tags = new() { "telemetry", "privacy", "microsoft" }
            },
            new() {
                Id = "sysmain", DisplayName = "SysMain (Superfetch)", Category = AppCategory.Service,
                Risk = RemovalRisk.Moderate, Method = RemovalMethod.ServiceStop, IsRecommended = false,
                ServiceName = "SysMain",
                Description = "Prefetch service. Consider disabling if you have an SSD.",
                Tags = new() { "performance", "service", "ssd" }
            },
            new() {
                Id = "wav_push", DisplayName = "WAP Push Message Routing Service", Category = AppCategory.Service,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.ServiceStop, IsRecommended = true,
                ServiceName = "dmwappushservice",
                Description = "Routes push messages. Not needed on desktop PCs.",
                Tags = new() { "telemetry", "service", "mobile" }
            },
            new() {
                Id = "people_app", DisplayName = "People", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.People",
                Description = "Contacts app. Rarely used on modern Windows.",
                Tags = new() { "microsoft", "contacts" }
            },
            new() {
                Id = "mixed_reality", DisplayName = "Mixed Reality Portal", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.MixedReality.Portal",
                Description = "VR portal. Not needed unless you have a Windows Mixed Reality headset.",
                Tags = new() { "microsoft", "vr", "bloat" }
            },
            new() {
                Id = "feedback_hub", DisplayName = "Feedback Hub", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.WindowsFeedbackHub",
                Description = "Feedback collection app. Safe to remove.",
                Tags = new() { "microsoft", "telemetry", "feedback" }
            },
            new() {
                Id = "get_started", DisplayName = "Get Started / Tips", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.Getstarted",
                Description = "Windows tips and tutorials app.",
                Tags = new() { "microsoft", "bloat" }
            },
            new() {
                Id = "solitaire", DisplayName = "Microsoft Solitaire Collection", Category = AppCategory.UWP,
                Risk = RemovalRisk.Safe, Method = RemovalMethod.PowerShell, IsRecommended = true,
                PackageName = "Microsoft.MicrosoftSolitaireCollection",
                Description = "Solitaire card games with ads.",
                Tags = new() { "games", "ads", "bloat" }
            }
        };
    }

    public class PowerShellExecutor
    {
        public static async Task<(bool success, string output)> RunAsync(string script, CancellationToken ct = default)
        {
            var psi = new ProcessStartInfo
            {
                FileName = "powershell.exe",
                Arguments = $"-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"{script.Replace("\"", "\\\"")}\"",
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                UseShellExecute = false,
                CreateNoWindow = true
            };

            using var proc = Process.Start(psi);
            if (proc == null) return (false, "Failed to start PowerShell");

            string output = await proc.StandardOutput.ReadToEndAsync();
            string error = await proc.StandardError.ReadToEndAsync();
            await proc.WaitForExitAsync(ct);

            return (proc.ExitCode == 0, string.IsNullOrEmpty(error) ? output : error);
        }

        public static async Task<bool> RemoveAppxPackageAsync(string packageName, CancellationToken ct = default)
        {
            string script = $"Get-AppxPackage -AllUsers -Name '{packageName}*' | Remove-AppxPackage -AllUsers -ErrorAction SilentlyContinue; Get-AppxProvisionedPackage -Online | Where-Object DisplayName -Like '{packageName}*' | Remove-AppxProvisionedPackage -Online -ErrorAction SilentlyContinue";
            var (success, _) = await RunAsync(script, ct);
            return success;
        }
    }

    public class ServiceManager
    {
        public static bool DisableService(string serviceName)
        {
            try
            {
                using var sc = new ServiceController(serviceName);
                if (sc.Status == ServiceControllerStatus.Running)
                {
                    sc.Stop();
                    sc.WaitForStatus(ServiceControllerStatus.Stopped, TimeSpan.FromSeconds(30));
                }
                var key = Registry.LocalMachine.OpenSubKey($@"SYSTEM\CurrentControlSet\Services\{serviceName}", writable: true);
                key?.SetValue("Start", 4);
                return true;
            }
            catch { return false; }
        }

        public static bool EnableService(string serviceName)
        {
            try
            {
                var key = Registry.LocalMachine.OpenSubKey($@"SYSTEM\CurrentControlSet\Services\{serviceName}", writable: true);
                key?.SetValue("Start", 2);
                return true;
            }
            catch { return false; }
        }
    }

    public class DebloatEngine
    {
        private readonly IProgress<DebloatResult>? _progress;
        private readonly CancellationToken _ct;
        private readonly List<DebloatResult> _results = new();

        public DebloatEngine(IProgress<DebloatResult>? progress = null, CancellationToken ct = default)
        {
            _progress = progress;
            _ct = ct;
        }

        public async Task<List<DebloatResult>> RemoveAppsAsync(IEnumerable<AppEntry> apps)
        {
            foreach (var app in apps)
            {
                _ct.ThrowIfCancellationRequested();
                var result = await RemoveSingleAsync(app);
                _results.Add(result);
                _progress?.Report(result);
            }
            return _results;
        }

        private async Task<DebloatResult> RemoveSingleAsync(AppEntry app)
        {
            var sw = System.Diagnostics.Stopwatch.StartNew();
            try
            {
                bool success = app.Method switch
                {
                    RemovalMethod.PowerShell => await PowerShellExecutor.RemoveAppxPackageAsync(app.PackageName, _ct),
                    RemovalMethod.ServiceStop => ServiceManager.DisableService(app.ServiceName),
                    _ => false
                };

                sw.Stop();
                return new DebloatResult
                {
                    AppId = app.Id,
                    Success = success,
                    Message = success ? $"Removed {app.DisplayName}" : $"Failed to remove {app.DisplayName}",
                    Duration = sw.Elapsed
                };
            }
            catch (Exception ex)
            {
                sw.Stop();
                return new DebloatResult { AppId = app.Id, Success = false, Message = ex.Message, Duration = sw.Elapsed };
            }
        }

        public static bool IsAdministrator()
        {
            using var id = WindowsIdentity.GetCurrent();
            return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
        }
    }
}
