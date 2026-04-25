#include <windows.h>
#include <winternl.h>
#include <powrprof.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <thread>
#include <mutex>
#include <atomic>
#include <tlhelp32.h>
#include <psapi.h>
#include <VersionHelpers.h>
#include <dxgi.h>
#include <d3d11.h>
#include <winreg.h>
#include <pdh.h>
#include <Pdhmsg.h>

#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "psapi.lib")

namespace Tweakify {
namespace PCTweaks {
namespace Gaming {

    enum class OptimizationLevel { Minimal, Balanced, Aggressive, Extreme };
    enum class GPUVendor { Unknown, NVIDIA, AMD, Intel };

    struct SystemInfo {
        std::wstring cpuName;
        DWORD cpuCores;
        DWORD cpuLogicalProcessors;
        ULONGLONG totalRam;
        ULONGLONG availableRam;
        GPUVendor gpuVendor;
        std::wstring gpuName;
        ULONGLONG gpuVram;
        std::wstring windowsVersion;
        bool isWindows11;
        DWORD pageSize;
    };

    struct ProcessOptConfig {
        std::wstring processName;
        int priority;
        DWORD_PTR affinityMask;
        bool disableBoost;
        bool enableIoPriority;
        int ioPriority;
    };

    struct RegistryTweak {
        std::wstring keyPath;
        std::wstring valueName;
        DWORD type;
        std::vector<uint8_t> data;
        std::wstring description;
        bool requiresReboot;
    };

    class RegistryEditor {
    public:
        static bool SetDword(HKEY root, const std::wstring& subKey, const std::wstring& value, DWORD data) {
            HKEY key;
            LONG result = RegCreateKeyExW(root, subKey.c_str(), 0, nullptr,
                REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
            if (result != ERROR_SUCCESS) return false;
            result = RegSetValueExW(key, value.c_str(), 0, REG_DWORD,
                reinterpret_cast<const BYTE*>(&data), sizeof(DWORD));
            RegCloseKey(key);
            return result == ERROR_SUCCESS;
        }

        static bool SetString(HKEY root, const std::wstring& subKey, const std::wstring& value, const std::wstring& data) {
            HKEY key;
            LONG result = RegCreateKeyExW(root, subKey.c_str(), 0, nullptr,
                REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
            if (result != ERROR_SUCCESS) return false;
            result = RegSetValueExW(key, value.c_str(), 0, REG_SZ,
                reinterpret_cast<const BYTE*>(data.c_str()),
                static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(key);
            return result == ERROR_SUCCESS;
        }

        static bool DeleteValue(HKEY root, const std::wstring& subKey, const std::wstring& value) {
            HKEY key;
            LONG result = RegOpenKeyExW(root, subKey.c_str(), 0, KEY_SET_VALUE, &key);
            if (result != ERROR_SUCCESS) return false;
            result = RegDeleteValueW(key, value.c_str());
            RegCloseKey(key);
            return result == ERROR_SUCCESS;
        }

        static DWORD GetDword(HKEY root, const std::wstring& subKey, const std::wstring& value, DWORD defaultVal = 0) {
            HKEY key;
            LONG result = RegOpenKeyExW(root, subKey.c_str(), 0, KEY_QUERY_VALUE, &key);
            if (result != ERROR_SUCCESS) return defaultVal;
            DWORD data, size = sizeof(DWORD), type;
            result = RegQueryValueExW(key, value.c_str(), nullptr, &type, reinterpret_cast<BYTE*>(&data), &size);
            RegCloseKey(key);
            return (result == ERROR_SUCCESS && type == REG_DWORD) ? data : defaultVal;
        }
    };

    class PowerPlanManager {
        static constexpr GUID ULTIMATE_PERFORMANCE_GUID = {
            0xe9a42b02, 0xd5df, 0x448d, {0xaa, 0x00, 0x03, 0xf1, 0x4d, 0xde, 0x8b, 0x73} };

    public:
        static bool SetUltimatePowerPlan() {
            GUID* schemes;
            UINT count;
            if (PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, 0, nullptr, &count) != ERROR_SUCCESS) return false;
            if (SetActivePowerScheme(nullptr, &const_cast<GUID&>(ULTIMATE_PERFORMANCE_GUID)) == ERROR_SUCCESS) return true;
            return DuplicateUltimatePlan();
        }

        static bool DuplicateUltimatePlan() {
            GUID highPerf = GUID_MIN_POWER_SAVINGS;
            GUID* newPlan = nullptr;
            if (PowerDuplicateScheme(nullptr, &highPerf, &newPlan) != ERROR_SUCCESS) return false;
            SetActivePowerScheme(nullptr, newPlan);
            LocalFree(newPlan);
            return true;
        }

        static bool DisableSleep() {
            PowerSetActiveScheme(nullptr, nullptr);
            GUID* active;
            if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS) return false;
            PowerWriteACValueIndex(nullptr, active, &GUID_SLEEP_SUBGROUP, &GUID_STANDBY_TIMEOUT, 0);
            PowerWriteDCValueIndex(nullptr, active, &GUID_SLEEP_SUBGROUP, &GUID_STANDBY_TIMEOUT, 0);
            PowerSetActiveScheme(nullptr, active);
            LocalFree(active);
            return true;
        }

        static bool SetProcessorPerformance(DWORD minPercent, DWORD maxPercent) {
            GUID* active;
            if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS) return false;
            PowerWriteACValueIndex(nullptr, active, &GUID_PROCESSOR_SETTINGS_SUBGROUP, &GUID_PROCESSOR_THROTTLE_MINIMUM, minPercent);
            PowerWriteACValueIndex(nullptr, active, &GUID_PROCESSOR_SETTINGS_SUBGROUP, &GUID_PROCESSOR_THROTTLE_MAXIMUM, maxPercent);
            PowerSetActiveScheme(nullptr, active);
            LocalFree(active);
            return true;
        }
    };

    class ProcessPriorityManager {
    public:
        static bool SetPriority(const std::wstring& processName, int priorityClass) {
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snap == INVALID_HANDLE_VALUE) return false;
            PROCESSENTRY32W pe{};
            pe.dwSize = sizeof(pe);
            bool found = false;
            if (Process32FirstW(snap, &pe)) {
                do {
                    if (std::wstring(pe.szExeFile) == processName) {
                        HANDLE proc = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
                        if (proc) {
                            SetPriorityClass(proc, priorityClass);
                            CloseHandle(proc);
                            found = true;
                        }
                    }
                } while (Process32NextW(snap, &pe));
            }
            CloseHandle(snap);
            return found;
        }

        static bool SetAffinity(const std::wstring& processName, DWORD_PTR mask) {
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snap == INVALID_HANDLE_VALUE) return false;
            PROCESSENTRY32W pe{};
            pe.dwSize = sizeof(pe);
            bool found = false;
            if (Process32FirstW(snap, &pe)) {
                do {
                    if (std::wstring(pe.szExeFile) == processName) {
                        HANDLE proc = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pe.th32ProcessID);
                        if (proc) {
                            SetProcessAffinityMask(proc, mask);
                            CloseHandle(proc);
                            found = true;
                        }
                    }
                } while (Process32NextW(snap, &pe));
            }
            CloseHandle(snap);
            return found;
        }
    };

    class NetworkOptimizer {
    public:
        static bool OptimizeTCPSettings() {
            bool ok = true;
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"TcpAckFrequency", 1);
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"TCPNoDelay", 1);
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"DefaultTTL", 64);
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"Tcp1323Opts", 1);
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"MaxUserPort", 65534);
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"TcpTimedWaitDelay", 30);
            return ok;
        }

        static bool DisableNetworkThrottling() {
            return RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile",
                L"NetworkThrottlingIndex", 0xFFFFFFFF);
        }

        static bool OptimizeNagle() {
            bool ok = true;
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces",
                L"TcpAckFrequency", 1);
            ok &= RegistryEditor::SetDword(HKEY_LOCAL_MACHINE,
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces",
                L"TCPNoDelay", 1);
            return ok;
        }
    };

    class GamingOptimizer {
        OptimizationLevel level_;
        SystemInfo sysInfo_;
        std::mutex mutex_;
        std::vector<RegistryTweak> appliedTweaks_;

        std::vector<RegistryTweak> BuildTweakList() {
            std::vector<RegistryTweak> tweaks;

            tweaks.push_back({
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games",
                L"Priority", REG_DWORD, {0x06, 0, 0, 0},
                L"Set game scheduler priority to High", false
            });
            tweaks.push_back({
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games",
                L"Scheduling Category", REG_SZ, {},
                L"Set game scheduling to High", false
            });
            tweaks.push_back({
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile",
                L"SystemResponsiveness", REG_DWORD, {0x00, 0, 0, 0},
                L"Maximize system responsiveness for games", false
            });
            tweaks.push_back({
                L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers",
                L"HwSchMode", REG_DWORD, {0x02, 0, 0, 0},
                L"Enable Hardware Accelerated GPU Scheduling", true
            });
            tweaks.push_back({
                L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management",
                L"LargeSystemCache", REG_DWORD, {0x00, 0, 0, 0},
                L"Optimize memory for programs not file cache", false
            });
            tweaks.push_back({
                L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\GameDVR",
                L"AppCaptureEnabled", REG_DWORD, {0x00, 0, 0, 0},
                L"Disable Game DVR capture overhead", false
            });
            tweaks.push_back({
                L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters",
                L"TcpAckFrequency", REG_DWORD, {0x01, 0, 0, 0},
                L"Reduce TCP ack delay for lower latency", false
            });

            return tweaks;
        }

        void CollectSystemInfo() {
            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            sysInfo_.cpuCores = si.dwNumberOfProcessors;
            sysInfo_.cpuLogicalProcessors = si.dwNumberOfProcessors;
            sysInfo_.pageSize = si.dwPageSize;
            MEMORYSTATUSEX mem{};
            mem.dwLength = sizeof(mem);
            GlobalMemoryStatusEx(&mem);
            sysInfo_.totalRam = mem.ullTotalPhys;
            sysInfo_.availableRam = mem.ullAvailPhys;
            sysInfo_.isWindows11 = IsWindowsVersionOrGreater(10, 0, 22000);
        }

    public:
        explicit GamingOptimizer(OptimizationLevel level = OptimizationLevel::Balanced)
            : level_(level) {
            CollectSystemInfo();
        }

        bool OptimizeForGaming() {
            std::lock_guard<std::mutex> lock(mutex_);
            bool ok = true;
            ok &= PowerPlanManager::SetUltimatePowerPlan();
            ok &= PowerPlanManager::SetProcessorPerformance(100, 100);
            ok &= PowerPlanManager::DisableSleep();
            ok &= NetworkOptimizer::OptimizeTCPSettings();
            ok &= NetworkOptimizer::DisableNetworkThrottling();
            ok &= NetworkOptimizer::OptimizeNagle();
            auto tweaks = BuildTweakList();
            for (auto& tweak : tweaks) {
                if (!tweak.data.empty() && tweak.type == REG_DWORD) {
                    DWORD val = *reinterpret_cast<const DWORD*>(tweak.data.data());
                    if (RegistryEditor::SetDword(HKEY_LOCAL_MACHINE, tweak.keyPath, tweak.valueName, val)) {
                        appliedTweaks_.push_back(tweak);
                    }
                }
            }
            return ok;
        }

        bool OptimizeProcess(const std::wstring& processName) {
            bool ok = ProcessPriorityManager::SetPriority(processName, ABOVE_NORMAL_PRIORITY_CLASS);
            if (level_ == OptimizationLevel::Aggressive || level_ == OptimizationLevel::Extreme) {
                ok &= ProcessPriorityManager::SetPriority(processName, HIGH_PRIORITY_CLASS);
            }
            return ok;
        }

        const SystemInfo& GetSystemInfo() const { return sysInfo_; }
        const std::vector<RegistryTweak>& GetAppliedTweaks() const { return appliedTweaks_; }
    };

}
}
}
