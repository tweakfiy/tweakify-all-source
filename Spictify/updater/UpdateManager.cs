using System;
using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Security.Cryptography;

namespace Spictify.Update
{
    public record ReleaseInfo(
        string Version,
        string DownloadUrl,
        string Sha256,
        string Changelog,
        DateTime ReleasedAt,
        bool IsCritical
    );

    public enum UpdateChannel { Stable, Beta, Nightly }

    public class VersionComparer
    {
        public static int Compare(string a, string b)
        {
            var pa = a.TrimStart('v').Split('.');
            var pb = b.TrimStart('v').Split('.');
            int len = Math.Max(pa.Length, pb.Length);
            for (int i = 0; i < len; i++)
            {
                int ia = i < pa.Length ? int.Parse(pa[i]) : 0;
                int ib = i < pb.Length ? int.Parse(pb[i]) : 0;
                if (ia != ib) return ia.CompareTo(ib);
            }
            return 0;
        }

        public static bool IsNewer(string remote, string local) => Compare(remote, local) > 0;
    }

    public class HashVerifier
    {
        public static bool Verify(string filePath, string expectedSha256)
        {
            using var sha = SHA256.Create();
            using var fs = File.OpenRead(filePath);
            byte[] hash = sha.ComputeHash(fs);
            string actual = BitConverter.ToString(hash).Replace("-", "").ToLowerInvariant();
            return string.Equals(actual, expectedSha256, StringComparison.OrdinalIgnoreCase);
        }
    }

    public class GithubReleaseClient
    {
        private readonly HttpClient _http;
        private readonly string _repoOwner;
        private readonly string _repoName;
        private readonly UpdateChannel _channel;

        public GithubReleaseClient(string owner, string repo, UpdateChannel channel)
        {
            _http = new HttpClient();
            _http.DefaultRequestHeaders.Add("User-Agent", "Spictify-Updater/2.4");
            _repoOwner = owner;
            _repoName = repo;
            _channel = channel;
        }

        public async Task<ReleaseInfo?> FetchLatestRelease()
        {
            string endpoint = _channel == UpdateChannel.Stable
                ? $"https://api.github.com/repos/{_repoOwner}/{_repoName}/releases/latest"
                : $"https://api.github.com/repos/{_repoOwner}/{_repoName}/releases";

            var response = await _http.GetStringAsync(endpoint);
            using var doc = JsonDocument.Parse(response);

            JsonElement root = _channel == UpdateChannel.Stable
                ? doc.RootElement
                : doc.RootElement[0];

            string version = root.GetProperty("tag_name").GetString() ?? "0.0.0";
            string body = root.GetProperty("body").GetString() ?? "";
            var assets = root.GetProperty("assets");

            string? downloadUrl = null;
            foreach (var asset in assets.EnumerateArray())
            {
                string name = asset.GetProperty("name").GetString() ?? "";
                if (name.EndsWith(".zip") && name.Contains("spictify"))
                {
                    downloadUrl = asset.GetProperty("browser_download_url").GetString();
                    break;
                }
            }

            if (downloadUrl == null) return null;

            return new ReleaseInfo(
                version,
                downloadUrl,
                ExtractSha(body),
                body,
                DateTime.UtcNow,
                body.Contains("[CRITICAL]")
            );
        }

        private static string ExtractSha(string body)
        {
            int idx = body.IndexOf("SHA256:", StringComparison.OrdinalIgnoreCase);
            if (idx < 0) return "";
            return body.Substring(idx + 7, 64).Trim();
        }
    }

    public class UpdateDownloader
    {
        private readonly HttpClient _http = new();
        public event Action<double>? ProgressChanged;

        public async Task<string> Download(string url, string destPath)
        {
            using var response = await _http.GetAsync(url, HttpCompletionOption.ResponseHeadersRead);
            response.EnsureSuccessStatusCode();

            long total = response.Content.Headers.ContentLength ?? -1;
            long downloaded = 0;

            using var stream = await response.Content.ReadAsStreamAsync();
            using var file = File.Create(destPath);
            var buffer = new byte[81920];
            int read;

            while ((read = await stream.ReadAsync(buffer)) > 0)
            {
                await file.WriteAsync(buffer.AsMemory(0, read));
                downloaded += read;
                if (total > 0) ProgressChanged?.Invoke((double)downloaded / total * 100);
            }

            return destPath;
        }
    }

    public class UpdateManager
    {
        private readonly GithubReleaseClient _client;
        private readonly UpdateDownloader _downloader;
        private readonly string _currentVersion;
        private readonly string _installDir;
        private readonly string _tempDir;

        public event Action<string>? StatusChanged;
        public event Action<double>? DownloadProgress;

        public UpdateManager(string currentVersion, string installDir, UpdateChannel channel = UpdateChannel.Stable)
        {
            _currentVersion = currentVersion;
            _installDir = installDir;
            _tempDir = Path.Combine(Path.GetTempPath(), "SpictifyUpdate");
            _client = new GithubReleaseClient("tweakify", "spictify", channel);
            _downloader = new UpdateDownloader();
            _downloader.ProgressChanged += p => DownloadProgress?.Invoke(p);
        }

        public async Task<bool> CheckForUpdate()
        {
            StatusChanged?.Invoke("Checking for updates...");
            var release = await _client.FetchLatestRelease();
            if (release == null) return false;
            return VersionComparer.IsNewer(release.Version, _currentVersion);
        }

        public async Task<bool> ApplyUpdate()
        {
            StatusChanged?.Invoke("Fetching release info...");
            var release = await _client.FetchLatestRelease();
            if (release == null || !VersionComparer.IsNewer(release.Version, _currentVersion))
            {
                StatusChanged?.Invoke("Already up to date.");
                return false;
            }

            Directory.CreateDirectory(_tempDir);
            string zipPath = Path.Combine(_tempDir, "spictify_update.zip");

            StatusChanged?.Invoke($"Downloading v{release.Version}...");
            await _downloader.Download(release.DownloadUrl, zipPath);

            StatusChanged?.Invoke("Verifying checksum...");
            if (!string.IsNullOrEmpty(release.Sha256) && !HashVerifier.Verify(zipPath, release.Sha256))
            {
                File.Delete(zipPath);
                throw new InvalidDataException("Checksum mismatch. Update aborted.");
            }

            StatusChanged?.Invoke("Applying update...");
            System.IO.Compression.ZipFile.ExtractToDirectory(zipPath, _tempDir, overwriteFiles: true);

            string updateScript = Path.Combine(_tempDir, "apply_update.bat");
            File.WriteAllText(updateScript,
                $"@echo off\r\ntimeout /t 2 /nobreak >nul\r\nxcopy /e /y \"{_tempDir}\\spictify\\*\" \"{_installDir}\\\"\r\ndel \"{zipPath}\"\r\n");

            Process.Start(new ProcessStartInfo
            {
                FileName = updateScript,
                WindowStyle = ProcessWindowStyle.Hidden,
                CreateNoWindow = true
            });

            StatusChanged?.Invoke("Update applied. Restarting...");
            return true;
        }
    }
}
