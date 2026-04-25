using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace PCTweaks.Startup
{
    public enum StartupLocation
    {
        CurrentUserRun,
        LocalMachineRun,
        StartupFolder,
        TaskScheduler
    }

    public record StartupEntry(
        string Name,
        string Command,
        string Publisher,
        StartupLocation Location,
        bool IsEnabled,
        string? Description,
        DateTime? LastRunTime
    );

    public class RegistryStartupReader
    {
        private static readonly string[] RegistryPaths = new[]
        {
            @"SOFTWARE\Microsoft\Windows\CurrentVersion\Run",
            @"SOFTWARE\Microsoft\Windows\CurrentVersion\RunOnce",
            @"SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Run"
        };

        public IEnumerable<StartupEntry> Read(RegistryHive hive)
        {
            var entries = new List<StartupEntry>();
            var root = hive == RegistryHive.CurrentUser ? Registry.CurrentUser : Registry.LocalMachine;
            var location = hive == RegistryHive.CurrentUser
                ? StartupLocation.CurrentUserRun
                : StartupLocation.LocalMachineRun;

            foreach (var path in RegistryPaths)
            {
                using var key = root.OpenSubKey(path);
                if (key == null) continue;

                foreach (var name in key.GetValueNames())
                {
                    string command = key.GetValue(name)?.ToString() ?? "";
                    entries.Add(new StartupEntry(
                        name, command,
                        GetPublisher(command),
                        location, true,
                        null, null
                    ));
                }
            }
            return entries;
        }

        private static string GetPublisher(string command)
        {
            try
            {
                string path = command.Trim('"').Split(' ')[0];
                if (File.Exists(path))
                {
                    var vi = FileVersionInfo.GetVersionInfo(path);
                    return vi.CompanyName ?? "Unknown";
                }
            }
            catch { }
            return "Unknown";
        }
    }

    public class StartupFolderReader
    {
        public IEnumerable<StartupEntry> Read()
        {
            var entries = new List<StartupEntry>();
            string[] folders = new[]
            {
                Environment.GetFolderPath(Environment.SpecialFolder.Startup),
                Environment.GetFolderPath(Environment.SpecialFolder.CommonStartup)
            };

            foreach (var folder in folders)
            {
                if (!Directory.Exists(folder)) continue;
                foreach (var file in Directory.GetFiles(folder, "*.lnk"))
                {
                    entries.Add(new StartupEntry(
                        Path.GetFileNameWithoutExtension(file),
                        file,
                        "Unknown",
                        StartupLocation.StartupFolder,
                        true, null, null
                    ));
                }
            }
            return entries;
        }
    }

    public class StartupImpactAnalyzer
    {
        public enum ImpactLevel { Low, Medium, High, Critical }

        public ImpactLevel Analyze(StartupEntry entry)
        {
            string cmd = entry.Command.ToLowerInvariant();
            if (cmd.Contains("antivirus") || cmd.Contains("defender") || cmd.Contains("firewall"))
                return ImpactLevel.Low;
            if (cmd.Contains("update") || cmd.Contains("helper") || cmd.Contains("agent"))
                return ImpactLevel.Medium;
            if (cmd.Contains("adobe") || cmd.Contains("java") || cmd.Contains("teams"))
                return ImpactLevel.High;
            return ImpactLevel.Low;
        }

        public bool IsSafeToDisable(StartupEntry entry)
        {
            string name = entry.Name.ToLowerInvariant();
            string[] protected_names = { "windows", "defender", "security", "antivirus" };
            return !protected_names.Any(p => name.Contains(p));
        }
    }

    public class StartupManager
    {
        private readonly RegistryStartupReader _regReader = new();
        private readonly StartupFolderReader _folderReader = new();
        private readonly StartupImpactAnalyzer _analyzer = new();

        public IReadOnlyList<StartupEntry> GetAll()
        {
            var all = new List<StartupEntry>();
            all.AddRange(_regReader.Read(RegistryHive.CurrentUser));
            all.AddRange(_regReader.Read(RegistryHive.LocalMachine));
            all.AddRange(_folderReader.Read());
            return all.AsReadOnly();
        }

        public bool Disable(StartupEntry entry)
        {
            if (!_analyzer.IsSafeToDisable(entry)) return false;

            if (entry.Location == StartupLocation.CurrentUserRun)
            {
                return DisableRegistryEntry(Registry.CurrentUser, entry.Name);
            }
            else if (entry.Location == StartupLocation.LocalMachineRun)
            {
                return DisableRegistryEntry(Registry.LocalMachine, entry.Name);
            }
            else if (entry.Location == StartupLocation.StartupFolder)
            {
                string disabled = entry.Command + ".disabled";
                if (File.Exists(entry.Command)) { File.Move(entry.Command, disabled); return true; }
            }
            return false;
        }

        public bool Enable(string name, string command, StartupLocation location)
        {
            if (location == StartupLocation.CurrentUserRun)
                return WriteRegistryEntry(Registry.CurrentUser, name, command);
            if (location == StartupLocation.LocalMachineRun)
                return WriteRegistryEntry(Registry.LocalMachine, name, command);
            return false;
        }

        private static bool DisableRegistryEntry(RegistryKey root, string name)
        {
            try
            {
                string path = @"SOFTWARE\Microsoft\Windows\CurrentVersion\Run";
                using var key = root.OpenSubKey(path, writable: true);
                if (key == null) return false;
                string? val = key.GetValue(name)?.ToString();
                if (val == null) return false;

                string disabledPath = @"SOFTWARE\Microsoft\Windows\CurrentVersion\Run-Disabled";
                using var disabledKey = root.CreateSubKey(disabledPath);
                disabledKey.SetValue(name, val);
                key.DeleteValue(name);
                return true;
            }
            catch { return false; }
        }

        private static bool WriteRegistryEntry(RegistryKey root, string name, string command)
        {
            try
            {
                string path = @"SOFTWARE\Microsoft\Windows\CurrentVersion\Run";
                using var key = root.OpenSubKey(path, writable: true);
                key?.SetValue(name, command);
                return true;
            }
            catch { return false; }
        }

        public IReadOnlyDictionary<string, StartupImpactAnalyzer.ImpactLevel> AnalyzeAll()
        {
            var result = new Dictionary<string, StartupImpactAnalyzer.ImpactLevel>();
            foreach (var entry in GetAll())
            {
                result[entry.Name] = _analyzer.Analyze(entry);
            }
            return result;
        }
    }
}
