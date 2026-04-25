#include <windows.h>
#include <winreg.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <variant>
#include <optional>

namespace Tweakify {
namespace PCTweaks {
namespace Registry {

    enum class TweakCategory {
        Performance, Privacy, Visual, Gaming, Network, Storage, UI, Security
    };

    enum class ValueType { Dword, Qword, String, ExpandString, Binary, Delete };

    struct RegValue {
        ValueType type;
        DWORD dword = 0;
        ULONGLONG qword = 0;
        std::wstring str;
        std::vector<uint8_t> binary;
    };

    struct RegistryTweak {
        std::wstring id;
        std::wstring name;
        std::wstring description;
        TweakCategory category;
        HKEY rootKey;
        std::wstring subKey;
        std::wstring valueName;
        RegValue tweakValue;
        std::optional<RegValue> defaultValue;
        bool requiresReboot;
        bool isRecommended;
        bool isSafe;
        int impact;
    };

    class RegHelper {
    public:
        static bool Write(HKEY root, const std::wstring& sub, const std::wstring& val, const RegValue& rv) {
            HKEY key;
            if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
                return false;
            LONG result = ERROR_SUCCESS;
            switch (rv.type) {
                case ValueType::Dword:
                    result = RegSetValueExW(key, val.c_str(), 0, REG_DWORD,
                        reinterpret_cast<const BYTE*>(&rv.dword), sizeof(DWORD));
                    break;
                case ValueType::Qword:
                    result = RegSetValueExW(key, val.c_str(), 0, REG_QWORD,
                        reinterpret_cast<const BYTE*>(&rv.qword), sizeof(ULONGLONG));
                    break;
                case ValueType::String:
                    result = RegSetValueExW(key, val.c_str(), 0, REG_SZ,
                        reinterpret_cast<const BYTE*>(rv.str.c_str()),
                        static_cast<DWORD>((rv.str.size() + 1) * sizeof(wchar_t)));
                    break;
                case ValueType::Delete:
                    RegDeleteValueW(key, val.c_str());
                    break;
                default: break;
            }
            RegCloseKey(key);
            return result == ERROR_SUCCESS;
        }

        static std::optional<RegValue> Read(HKEY root, const std::wstring& sub, const std::wstring& val) {
            HKEY key;
            if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
                return std::nullopt;
            DWORD type, size = 0;
            RegQueryValueExW(key, val.c_str(), nullptr, &type, nullptr, &size);
            if (size == 0) { RegCloseKey(key); return std::nullopt; }
            std::vector<BYTE> buf(size);
            if (RegQueryValueExW(key, val.c_str(), nullptr, &type, buf.data(), &size) != ERROR_SUCCESS) {
                RegCloseKey(key);
                return std::nullopt;
            }
            RegCloseKey(key);
            RegValue rv;
            if (type == REG_DWORD) { rv.type = ValueType::Dword; rv.dword = *reinterpret_cast<DWORD*>(buf.data()); }
            else if (type == REG_QWORD) { rv.type = ValueType::Qword; rv.qword = *reinterpret_cast<ULONGLONG*>(buf.data()); }
            else if (type == REG_SZ || type == REG_EXPAND_SZ) {
                rv.type = ValueType::String;
                rv.str = reinterpret_cast<wchar_t*>(buf.data());
            }
            else { rv.type = ValueType::Binary; rv.binary = std::vector<uint8_t>(buf.begin(), buf.end()); }
            return rv;
        }
    };

    class TweakLibrary {
    public:
        static std::vector<RegistryTweak> GetAll() {
            return {
                {
                    L"disable_gamebar",
                    L"Disable Xbox Game Bar",
                    L"Disables Xbox Game Bar overlay. Reduces background resource usage during gaming.",
                    TweakCategory::Gaming,
                    HKEY_CURRENT_USER,
                    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\GameDVR",
                    L"AppCaptureEnabled",
                    { ValueType::Dword, 0 },
                    { { ValueType::Dword, 1 } },
                    false, true, true, 8
                },
                {
                    L"disable_game_dvr",
                    L"Disable Game DVR Recording",
                    L"Disables background game recording which uses CPU/GPU resources.",
                    TweakCategory::Gaming,
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Policies\\Microsoft\\Windows\\GameDVR",
                    L"AllowGameDVR",
                    { ValueType::Dword, 0 },
                    { { ValueType::Dword, 1 } },
                    false, true, true, 9
                },
                {
                    L"hags_enable",
                    L"Enable Hardware Accelerated GPU Scheduling",
                    L"Offloads GPU scheduling from CPU. Improves frame time consistency on supported hardware.",
                    TweakCategory::Gaming,
                    HKEY_LOCAL_MACHINE,
                    L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers",
                    L"HwSchMode",
                    { ValueType::Dword, 2 },
                    { { ValueType::Dword, 1 } },
                    true, true, true, 8
                },
                {
                    L"mm_game_priority",
                    L"Set Multimedia Scheduler Game Priority",
                    L"Tells Windows scheduler to prioritize game threads. Reduces stuttering.",
                    TweakCategory::Gaming,
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games",
                    L"Priority",
                    { ValueType::Dword, 6 },
                    { { ValueType::Dword, 2 } },
                    false, true, true, 9
                },
                {
                    L"system_responsiveness",
                    L"Maximize System Responsiveness",
                    L"Sets system responsiveness to 0 giving games more CPU time.",
                    TweakCategory::Gaming,
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile",
                    L"SystemResponsiveness",
                    { ValueType::Dword, 0 },
                    { { ValueType::Dword, 20 } },
                    false, true, true, 9
                },
                {
                    L"disable_fullscreen_optim",
                    L"Disable Fullscreen Optimizations",
                    L"Prevents Windows from intercepting fullscreen rendering. Reduces latency for some games.",
                    TweakCategory::Gaming,
                    HKEY_CURRENT_USER,
                    L"System\\GameConfigStore",
                    L"GameDVR_FSEBehaviorMode",
                    { ValueType::Dword, 2 },
                    { { ValueType::Dword, 0 } },
                    false, false, true, 5
                },
                {
                    L"tcp_no_delay",
                    L"Enable TCP No Delay",
                    L"Disables Nagle algorithm for lower network latency in games.",
                    TweakCategory::Network,
                    HKEY_LOCAL_MACHINE,
                    L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                    L"TcpAckFrequency",
                    { ValueType::Dword, 1 },
                    std::nullopt,
                    false, true, true, 8
                },
                {
                    L"disable_telemetry",
                    L"Disable Windows Telemetry",
                    L"Sets telemetry level to minimum allowed. Reduces background data collection.",
                    TweakCategory::Privacy,
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Policies\\Microsoft\\Windows\\DataCollection",
                    L"AllowTelemetry",
                    { ValueType::Dword, 0 },
                    { { ValueType::Dword, 3 } },
                    true, true, true, 7
                },
                {
                    L"disable_activity_history",
                    L"Disable Activity History",
                    L"Stops Windows from recording your activity history for Timeline.",
                    TweakCategory::Privacy,
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Policies\\Microsoft\\Windows\\System",
                    L"EnableActivityFeed",
                    { ValueType::Dword, 0 },
                    { { ValueType::Dword, 1 } },
                    false, true, true, 6
                },
                {
                    L"disable_cortana_search",
                    L"Disable Cortana Web Search",
                    L"Prevents Cortana from sending search queries to Bing.",
                    TweakCategory::Privacy,
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Policies\\Microsoft\\Windows\\Windows Search",
                    L"DisableWebSearch",
                    { ValueType::Dword, 1 },
                    { { ValueType::Dword, 0 } },
                    false, true, true, 6
                },
                {
                    L"large_system_cache",
                    L"Optimize Memory for Programs",
                    L"Sets LargeSystemCache to 0 so memory is used for programs not system cache.",
                    TweakCategory::Performance,
                    HKEY_LOCAL_MACHINE,
                    L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management",
                    L"LargeSystemCache",
                    { ValueType::Dword, 0 },
                    { { ValueType::Dword, 0 } },
                    true, true, true, 5
                },
                {
                    L"disable_animations",
                    L"Disable Window Animations",
                    L"Disables window open/close animations for snappier UI feel.",
                    TweakCategory::Visual,
                    HKEY_CURRENT_USER,
                    L"Control Panel\\Desktop\\WindowMetrics",
                    L"MinAnimate",
                    { ValueType::String, 0, 0, L"0" },
                    { { ValueType::String, 0, 0, L"1" } },
                    false, true, true, 6
                }
            };
        }
    };

    class BackupFile {
        std::wstring path_;
        std::vector<RegistryTweak> tweaks_;

    public:
        explicit BackupFile(const std::wstring& path) : path_(path) {}

        bool Save(const std::vector<RegistryTweak>& applied) {
            std::wofstream out(path_);
            if (!out.is_open()) return false;
            out << L"REGEDIT4\n\n";
            for (auto& tw : applied) {
                if (tw.defaultValue.has_value()) {
                    auto& dv = tw.defaultValue.value();
                    if (dv.type == ValueType::Dword) {
                        out << L"[" << tw.subKey << L"]\n";
                        out << L"\"" << tw.valueName << L"\"=dword:" << std::hex << dv.dword << L"\n\n";
                    }
                }
            }
            return true;
        }
    };

    class RegistryOptimizer {
        std::vector<RegistryTweak> library_;
        std::vector<RegistryTweak> applied_;
        std::unique_ptr<BackupFile> backup_;

    public:
        RegistryOptimizer() {
            library_ = TweakLibrary::GetAll();
        }

        void SetBackupPath(const std::wstring& path) {
            backup_ = std::make_unique<BackupFile>(path);
        }

        bool ApplyTweak(const std::wstring& id) {
            for (auto& tw : library_) {
                if (tw.id == id) {
                    bool ok = RegHelper::Write(tw.rootKey, tw.subKey, tw.valueName, tw.tweakValue);
                    if (ok) applied_.push_back(tw);
                    return ok;
                }
            }
            return false;
        }

        bool ApplyAll(TweakCategory category) {
            bool ok = true;
            for (auto& tw : library_) {
                if (tw.category == category && tw.isSafe) {
                    ok &= ApplyTweak(tw.id);
                }
            }
            return ok;
        }

        bool ApplyRecommended() {
            bool ok = true;
            for (auto& tw : library_) {
                if (tw.isRecommended && tw.isSafe) {
                    ok &= ApplyTweak(tw.id);
                }
            }
            return ok;
        }

        bool RevertTweak(const std::wstring& id) {
            for (auto& tw : library_) {
                if (tw.id == id && tw.defaultValue.has_value()) {
                    return RegHelper::Write(tw.rootKey, tw.subKey, tw.valueName, tw.defaultValue.value());
                }
            }
            return false;
        }

        bool SaveBackup() {
            if (!backup_) return false;
            return backup_->Save(applied_);
        }

        const std::vector<RegistryTweak>& GetLibrary() const { return library_; }
        const std::vector<RegistryTweak>& GetApplied() const { return applied_; }
    };

}
}
}
