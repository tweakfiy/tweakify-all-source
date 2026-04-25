#include <windows.h>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <tlhelp32.h>
#include <psapi.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <map>
#include <functional>
#include <memory>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <regex>
#include <algorithm>
#include <iostream>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "psapi.lib")

namespace Spictify {
namespace Core {

    enum class PatchStatus {
        NotApplied,
        Applied,
        Failed,
        Pending
    };

    struct SpictifyConfig {
        bool removeAds;
        bool unlimitedSkips;
        bool enableHighQuality;
        bool customUI;
        bool blockTelemetry;
        bool enableLyrics;
        bool enableVisualizer;
        std::wstring themeName;
        std::wstring spotifyPath;
        std::wstring backupPath;
        int audioQuality;
        bool enableEqualizer;
        std::vector<float> equalizerBands;
    };

    struct PatchEntry {
        std::wstring name;
        std::wstring targetFile;
        std::vector<uint8_t> originalBytes;
        std::vector<uint8_t> patchedBytes;
        size_t offset;
        PatchStatus status;
        std::wstring description;
    };

    class ProcessScanner {
    public:
        static DWORD FindProcessId(const std::wstring& processName) {
            DWORD pid = 0;
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot == INVALID_HANDLE_VALUE) return 0;

            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);

            if (Process32FirstW(snapshot, &entry)) {
                do {
                    if (std::wstring(entry.szExeFile) == processName) {
                        pid = entry.th32ProcessID;
                        break;
                    }
                } while (Process32NextW(snapshot, &entry));
            }
            CloseHandle(snapshot);
            return pid;
        }

        static std::wstring GetProcessPath(DWORD pid) {
            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!proc) return L"";
            wchar_t path[MAX_PATH]{};
            DWORD size = MAX_PATH;
            QueryFullProcessImageNameW(proc, 0, path, &size);
            CloseHandle(proc);
            return std::wstring(path);
        }

        static bool IsProcessRunning(const std::wstring& name) {
            return FindProcessId(name) != 0;
        }

        static bool TerminateProcess(const std::wstring& name) {
            DWORD pid = FindProcessId(name);
            if (!pid) return false;
            HANDLE proc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
            if (!proc) return false;
            bool result = ::TerminateProcess(proc, 0);
            CloseHandle(proc);
            return result;
        }
    };

    class FileBackupManager {
        std::wstring backupRoot_;
    public:
        explicit FileBackupManager(const std::wstring& root) : backupRoot_(root) {
            std::filesystem::create_directories(backupRoot_);
        }

        bool Backup(const std::wstring& filePath) {
            std::filesystem::path src(filePath);
            std::filesystem::path dst(backupRoot_ / src.filename());
            std::error_code ec;
            std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
            return !ec;
        }

        bool Restore(const std::wstring& fileName, const std::wstring& targetPath) {
            std::filesystem::path src(backupRoot_ / std::filesystem::path(fileName).filename());
            std::error_code ec;
            std::filesystem::copy_file(src, std::filesystem::path(targetPath),
                std::filesystem::copy_options::overwrite_existing, ec);
            return !ec;
        }

        bool HasBackup(const std::wstring& fileName) {
            return std::filesystem::exists(backupRoot_ / std::filesystem::path(fileName).filename());
        }
    };

    class BinaryPatcher {
    public:
        static bool PatchFile(const std::wstring& filePath, size_t offset,
            const std::vector<uint8_t>& patchBytes) {
            std::fstream file(filePath, std::ios::binary | std::ios::in | std::ios::out);
            if (!file.is_open()) return false;
            file.seekp(static_cast<std::streamoff>(offset));
            file.write(reinterpret_cast<const char*>(patchBytes.data()), patchBytes.size());
            return file.good();
        }

        static std::vector<uint8_t> ReadBytes(const std::wstring& filePath, size_t offset, size_t count) {
            std::ifstream file(filePath, std::ios::binary);
            if (!file.is_open()) return {};
            file.seekg(static_cast<std::streamoff>(offset));
            std::vector<uint8_t> buf(count);
            file.read(reinterpret_cast<char*>(buf.data()), count);
            return buf;
        }

        static std::vector<size_t> FindPattern(const std::wstring& filePath,
            const std::vector<uint8_t>& pattern,
            const std::vector<bool>& mask) {
            std::ifstream file(filePath, std::ios::binary);
            if (!file.is_open()) return {};
            std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), {});
            std::vector<size_t> results;
            for (size_t i = 0; i + pattern.size() <= data.size(); ++i) {
                bool match = true;
                for (size_t j = 0; j < pattern.size(); ++j) {
                    if (mask[j] && data[i + j] != pattern[j]) {
                        match = false;
                        break;
                    }
                }
                if (match) results.push_back(i);
            }
            return results;
        }
    };

    class AdRemover {
        SpictifyConfig& config_;
    public:
        explicit AdRemover(SpictifyConfig& cfg) : config_(cfg) {}

        bool RemoveAudioAds(const std::wstring& spotifyPath) {
            std::wstring adsFile = spotifyPath + L"\\ad-formats.js";
            if (!std::filesystem::exists(adsFile)) return false;
            std::wifstream in(adsFile);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring content = buf.str();
            std::wregex adPattern(L"adPlayback|audioAd|interstitialAd");
            content = std::regex_replace(content, adPattern, L"_disabled_$0");
            std::wofstream out(adsFile);
            out << content;
            return true;
        }

        bool BlockAdDomains(const std::wstring& spotifyPath) {
            std::vector<std::wstring> adHosts = {
                L"pubads.g.doubleclick.net",
                L"securepubads.g.doubleclick.net",
                L"www.googletagservices.com",
                L"pagead2.googlesyndication.com",
                L"spclient.wg.spotify.com",
                L"audio-fa.spotifycdn.com"
            };
            std::wstring hostsPath = L"C:\\Windows\\System32\\drivers\\etc\\hosts";
            std::wofstream hosts(hostsPath, std::ios::app);
            if (!hosts.is_open()) return false;
            hosts << L"\n";
            for (const auto& host : adHosts) {
                hosts << L"0.0.0.0 " << host << L"\n";
            }
            return true;
        }

        bool DisableBannerAds(const std::wstring& cssFile) {
            std::wstring adCss = LR"(
.advertisement { display: none !important; }
.ad-slot { display: none !important; }
[data-testid="billboard-ad"] { display: none !important; }
.sponsored-content { display: none !important; }
.audio-ad-overlay { display: none !important; }
)";
            std::wofstream out(cssFile, std::ios::app);
            out << adCss;
            return true;
        }
    };

    class SkipUnlocker {
    public:
        static bool UnlimitedSkips(const std::wstring& spotifyPath) {
            std::wstring file = spotifyPath + L"\\xpui.js";
            if (!std::filesystem::exists(file)) return false;
            std::wifstream in(file);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring js = buf.str();
            std::wregex skipLimit(L"canSkip\\s*=\\s*false|skipLimit\\s*:\\s*\\d+");
            js = std::regex_replace(js, skipLimit, L"canSkip=true;skipLimit:99999");
            std::wofstream out(file);
            out << js;
            return true;
        }

        static bool EnableRepeatOne(const std::wstring& spotifyPath) {
            std::wstring prefs = spotifyPath + L"\\prefs";
            std::wofstream out(prefs, std::ios::app);
            out << L"\nrepeat=2\nrepeat-one=1\n";
            return true;
        }
    };

    class AudioQualityBooster {
    public:
        static bool SetMaxQuality(const std::wstring& spotifyPath) {
            std::wstring prefs = spotifyPath + L"\\prefs";
            std::wofstream out(prefs, std::ios::app);
            out << L"\naudio.quality=very_high\n";
            out << L"\naudio.bitrate=320\n";
            out << L"\naudio.normalize=0\n";
            return true;
        }

        static bool EnableHighRes(const std::wstring& spotifyPath) {
            std::wstring xpui = spotifyPath + L"\\xpui.js";
            std::wifstream in(xpui);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring js = buf.str();
            std::wregex qualityLock(L"audio_quality.*?\"normal\"");
            js = std::regex_replace(js, qualityLock, L"audio_quality:\"very_high\"");
            std::wofstream out(xpui);
            out << js;
            return true;
        }
    };

    class SpictifyEngine {
        SpictifyConfig config_;
        std::unique_ptr<FileBackupManager> backup_;
        std::vector<PatchEntry> patches_;
        std::mutex mutex_;
        std::atomic<bool> running_{false};

    public:
        SpictifyEngine() {
            config_.removeAds = true;
            config_.unlimitedSkips = true;
            config_.enableHighQuality = true;
            config_.customUI = true;
            config_.blockTelemetry = true;
            config_.enableLyrics = true;
            config_.audioQuality = 320;
            config_.equalizerBands = {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
        }

        bool DetectSpotify() {
            std::vector<std::wstring> commonPaths = {
                L"%APPDATA%\\Spotify",
                L"%LOCALAPPDATA%\\Spotify",
                L"C:\\Program Files\\WindowsApps\\SpotifyAB.SpotifyMusic_*"
            };
            for (auto& p : commonPaths) {
                if (std::filesystem::exists(p)) {
                    config_.spotifyPath = p;
                    return true;
                }
            }
            DWORD pid = ProcessScanner::FindProcessId(L"Spotify.exe");
            if (pid) {
                std::wstring path = ProcessScanner::GetProcessPath(pid);
                config_.spotifyPath = std::filesystem::path(path).parent_path().wstring();
                return true;
            }
            return false;
        }

        bool Initialize() {
            if (!DetectSpotify()) return false;
            config_.backupPath = config_.spotifyPath + L"\\tweakify_backup";
            backup_ = std::make_unique<FileBackupManager>(config_.backupPath);
            return true;
        }

        bool ApplyAllPatches() {
            std::lock_guard<std::mutex> lock(mutex_);
            bool success = true;

            if (config_.removeAds) {
                AdRemover remover(config_);
                success &= remover.RemoveAudioAds(config_.spotifyPath);
                success &= remover.BlockAdDomains(config_.spotifyPath);
                success &= remover.DisableBannerAds(config_.spotifyPath + L"\\xpui.css");
            }

            if (config_.unlimitedSkips) {
                success &= SkipUnlocker::UnlimitedSkips(config_.spotifyPath);
                success &= SkipUnlocker::EnableRepeatOne(config_.spotifyPath);
            }

            if (config_.enableHighQuality) {
                success &= AudioQualityBooster::SetMaxQuality(config_.spotifyPath);
                success &= AudioQualityBooster::EnableHighRes(config_.spotifyPath);
            }

            return success;
        }

        SpictifyConfig& GetConfig() { return config_; }
        const std::vector<PatchEntry>& GetPatches() const { return patches_; }
    };

}
}

int wmain(int argc, wchar_t* argv[]) {
    Spictify::Core::SpictifyEngine engine;
    if (!engine.Initialize()) return 1;
    return engine.ApplyAllPatches() ? 0 : 1;
}
