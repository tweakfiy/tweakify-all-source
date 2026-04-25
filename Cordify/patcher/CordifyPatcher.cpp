#include <windows.h>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <memory>
#include <functional>
#include <algorithm>
#include <regex>
#include <thread>
#include <mutex>
#include <atomic>
#include <tlhelp32.h>
#include <psapi.h>

namespace Tweakify {
namespace Cordify {

    enum class PatchTarget { MainJS, RendererJS, PreloadJS, AppCSS, Settings };
    enum class PluginStatus { Inactive, Active, Error, Loading };

    struct DiscordInstall {
        std::wstring executablePath;
        std::wstring appDataPath;
        std::wstring resourcesPath;
        std::wstring modulesPath;
        std::wstring version;
        bool isRunning;
        bool isPtb;
        bool isCanary;
    };

    struct PatchDescriptor {
        std::wstring id;
        std::wstring name;
        PatchTarget target;
        std::wregex findPattern;
        std::wstring replacement;
        bool enabled;
        int priority;
        std::vector<std::wstring> dependencies;
    };

    struct PluginManifest {
        std::wstring id;
        std::wstring name;
        std::wstring author;
        std::wstring description;
        std::wstring version;
        std::vector<std::wstring> tags;
        bool hasSettings;
        std::wstring mainFile;
        std::vector<std::wstring> requiredPermissions;
    };

    class DiscordDetector {
    public:
        static DiscordInstall Detect() {
            DiscordInstall install{};
            std::vector<std::pair<std::wstring, bool>> candidates = {
                { std::wstring(L"Discord"),        false },
                { std::wstring(L"DiscordPTB"),     true  },
                { std::wstring(L"DiscordCanary"),  false }
            };
            std::wstring appData = L"C:\\Users";
            WCHAR userPath[MAX_PATH];
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, userPath))) {
                appData = userPath;
            }
            for (auto& [name, isPtb] : candidates) {
                std::wstring path = appData + L"\\" + name;
                if (!std::filesystem::exists(path)) continue;
                std::wstring latestVersion;
                for (auto& entry : std::filesystem::directory_iterator(path)) {
                    std::wstring dirName = entry.path().filename().wstring();
                    if (dirName.substr(0, 4) == L"app-") {
                        if (dirName > latestVersion) latestVersion = dirName;
                    }
                }
                if (latestVersion.empty()) continue;
                std::wstring appPath = path + L"\\" + latestVersion;
                std::wstring exePath = appPath + L"\\Discord.exe";
                if (!std::filesystem::exists(exePath)) continue;
                install.executablePath = exePath;
                install.appDataPath = path;
                install.resourcesPath = appPath + L"\\resources";
                install.modulesPath = path + L"\\modules";
                install.version = latestVersion.substr(4);
                install.isPtb = isPtb;
                break;
            }
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            PROCESSENTRY32W pe{};
            pe.dwSize = sizeof(pe);
            if (Process32FirstW(snap, &pe)) {
                do {
                    if (std::wstring(pe.szExeFile) == L"Discord.exe") {
                        install.isRunning = true;
                        break;
                    }
                } while (Process32NextW(snap, &pe));
            }
            CloseHandle(snap);
            return install;
        }
    };

    class JSPatcher {
        std::wstring resourcesPath_;
        std::vector<PatchDescriptor> patches_;

        void InitPatches() {
            patches_ = {
                {
                    L"remove_tracking",
                    L"Remove Analytics Tracking",
                    PatchTarget::MainJS,
                    std::wregex(L"AnalyticsManager\\.track\\("),
                    L"_noop(",
                    true, 10, {}
                },
                {
                    L"remove_logging",
                    L"Remove Activity Logging",
                    PatchTarget::RendererJS,
                    std::wregex(L"Logger\\.log\\("),
                    L"_noop(",
                    true, 10, {}
                },
                {
                    L"disable_nitro_upsell",
                    L"Hide Nitro Upsell Banners",
                    PatchTarget::RendererJS,
                    std::wregex(L"NitroUpsellModal\\.show\\("),
                    L"_noop(",
                    true, 5, {}
                },
                {
                    L"unlock_experiments",
                    L"Unlock Experiments Menu",
                    PatchTarget::RendererJS,
                    std::wregex(L"isDeveloper\\s*:\\s*false"),
                    L"isDeveloper:true",
                    true, 20, {}
                },
                {
                    L"enable_client_experiments",
                    L"Enable All Client Experiments",
                    PatchTarget::MainJS,
                    std::wregex(L"experimentEnabled\\s*:\\s*false"),
                    L"experimentEnabled:true",
                    true, 15, {}
                },
                {
                    L"remove_message_limits",
                    L"Remove Message Length Limits",
                    PatchTarget::RendererJS,
                    std::wregex(L"MAX_MESSAGE_LENGTH\\s*=\\s*\\d+"),
                    L"MAX_MESSAGE_LENGTH=10000",
                    true, 8, {}
                },
                {
                    L"custom_status_bypass",
                    L"Enable Custom Status Without Nitro",
                    PatchTarget::RendererJS,
                    std::wregex(L"hasNitro\\s*\\?\\s*renderCustomStatus"),
                    L"true?renderCustomStatus",
                    false, 5, {}
                }
            };
        }

    public:
        explicit JSPatcher(const std::wstring& path) : resourcesPath_(path) {
            InitPatches();
        }

        bool PatchFile(const std::wstring& filePath, const std::vector<PatchDescriptor>& active) {
            if (!std::filesystem::exists(filePath)) return false;
            std::wifstream in(filePath);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring content = buf.str();
            in.close();
            bool changed = false;
            for (auto& patch : active) {
                std::wstring patched = std::regex_replace(content, patch.findPattern, patch.replacement);
                if (patched != content) {
                    content = patched;
                    changed = true;
                }
            }
            if (changed) {
                std::wofstream out(filePath);
                out << content;
            }
            return changed;
        }

        bool ApplyAll() {
            std::wstring appJS = resourcesPath_ + L"\\app.asar.unpacked\\common\\app\\mainScreen.js";
            std::wstring rendererJS = resourcesPath_ + L"\\app.asar.unpacked\\common\\app\\renderer.js";

            std::vector<PatchDescriptor> mainPatches, rendererPatches;
            for (auto& p : patches_) {
                if (!p.enabled) continue;
                if (p.target == PatchTarget::MainJS) mainPatches.push_back(p);
                else if (p.target == PatchTarget::RendererJS) rendererPatches.push_back(p);
            }

            bool ok = true;
            if (!mainPatches.empty()) ok &= PatchFile(appJS, mainPatches);
            if (!rendererPatches.empty()) ok &= PatchFile(rendererJS, rendererPatches);
            return ok;
        }

        std::vector<PatchDescriptor>& GetPatches() { return patches_; }
    };

    class AsarExtractor {
        std::wstring resourcesPath_;

    public:
        explicit AsarExtractor(const std::wstring& path) : resourcesPath_(path) {}

        bool Extract() {
            std::wstring asarPath = resourcesPath_ + L"\\app.asar";
            if (!std::filesystem::exists(asarPath)) return false;
            std::wstring outputPath = resourcesPath_ + L"\\app.asar.unpacked";
            if (std::filesystem::exists(outputPath)) return true;
            std::wstring cmd = L"npx asar extract \"" + asarPath + L"\" \"" + outputPath + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            bool ok = CreateProcessW(nullptr, const_cast<wchar_t*>(cmd.c_str()),
                nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
            if (ok) {
                WaitForSingleObject(pi.hProcess, 60000);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            }
            return ok && std::filesystem::exists(outputPath);
        }

        bool Repack() {
            std::wstring unpackedPath = resourcesPath_ + L"\\app.asar.unpacked";
            std::wstring outputAsar = resourcesPath_ + L"\\app.asar";
            std::wstring backupAsar = resourcesPath_ + L"\\app.asar.tweakify_backup";
            if (!std::filesystem::exists(backupAsar)) {
                std::filesystem::copy_file(outputAsar, backupAsar);
            }
            std::wstring cmd = L"npx asar pack \"" + unpackedPath + L"\" \"" + outputAsar + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            bool ok = CreateProcessW(nullptr, const_cast<wchar_t*>(cmd.c_str()),
                nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
            if (ok) {
                WaitForSingleObject(pi.hProcess, 60000);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            }
            return ok;
        }
    };

    class CordifyPatcher {
        DiscordInstall discord_;
        std::unique_ptr<JSPatcher> jsPatcher_;
        std::unique_ptr<AsarExtractor> asarExtractor_;
        std::mutex mutex_;

    public:
        CordifyPatcher() {
            discord_ = DiscordDetector::Detect();
            if (!discord_.resourcesPath.empty()) {
                jsPatcher_ = std::make_unique<JSPatcher>(discord_.resourcesPath);
                asarExtractor_ = std::make_unique<AsarExtractor>(discord_.resourcesPath);
            }
        }

        bool Initialize() {
            if (discord_.executablePath.empty()) return false;
            return asarExtractor_ && asarExtractor_->Extract();
        }

        bool PatchAll() {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!jsPatcher_) return false;
            return jsPatcher_->ApplyAll();
        }

        bool Finalize() {
            return asarExtractor_ && asarExtractor_->Repack();
        }

        const DiscordInstall& GetInstall() const { return discord_; }
    };

}
}
