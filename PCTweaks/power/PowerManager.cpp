#include <windows.h>
#include <powrprof.h>
#include <powerbase.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <algorithm>
#include <stdexcept>
#include <sstream>

#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "PowrProf.lib")

namespace Tweakify {
namespace PCTweaks {
namespace Power {

    struct PowerSchemeInfo {
        GUID guid;
        std::wstring name;
        std::wstring description;
        bool isActive;
        bool isCustom;
    };

    struct PowerSetting {
        GUID subGroupGuid;
        GUID settingGuid;
        std::wstring name;
        DWORD acValue;
        DWORD dcValue;
        std::wstring unit;
        DWORD minValue;
        DWORD maxValue;
    };

    class GUIDHelper {
    public:
        static std::wstring ToString(const GUID& g) {
            wchar_t buf[64]{};
            swprintf_s(buf, L"{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
                g.Data1, g.Data2, g.Data3,
                g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
                g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
            return buf;
        }

        static bool FromString(const std::wstring& s, GUID& out) {
            return CLSIDFromString(s.c_str(), &out) == NOERROR;
        }
    };

    class PowerSchemeManager {
    public:
        static std::vector<PowerSchemeInfo> EnumerateSchemes() {
            std::vector<PowerSchemeInfo> schemes;
            GUID active{};
            PowerGetActiveScheme(nullptr, reinterpret_cast<GUID**>(&active));
            DWORD index = 0;
            GUID schemeGuid;
            while (true) {
                DWORD size = sizeof(GUID);
                DWORD ret = PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, index, reinterpret_cast<UCHAR*>(&schemeGuid), &size);
                if (ret != ERROR_SUCCESS) break;
                PowerSchemeInfo info;
                info.guid = schemeGuid;
                info.isActive = (schemeGuid.Data1 == active.Data1);
                UCHAR nameBuf[512]{};
                DWORD nameSize = sizeof(nameBuf);
                if (PowerReadFriendlyName(nullptr, &schemeGuid, nullptr, nullptr, nameBuf, &nameSize) == ERROR_SUCCESS) {
                    info.name = reinterpret_cast<wchar_t*>(nameBuf);
                }
                schemes.push_back(info);
                ++index;
            }
            return schemes;
        }

        static bool SetActiveScheme(const GUID& guid) {
            return PowerSetActiveScheme(nullptr, &guid) == ERROR_SUCCESS;
        }

        static bool CreateUltimatePerformancePlan() {
            GUID highPerf = GUID_MIN_POWER_SAVINGS;
            GUID* newPlan = nullptr;
            if (PowerDuplicateScheme(nullptr, &highPerf, &newPlan) != ERROR_SUCCESS) return false;
            const wchar_t* name = L"Tweakify Ultimate Performance";
            PowerWriteFriendlyName(nullptr, newPlan, nullptr, nullptr,
                reinterpret_cast<const UCHAR*>(name),
                static_cast<DWORD>((wcslen(name) + 1) * sizeof(wchar_t)));
            PowerSetActiveScheme(nullptr, newPlan);
            LocalFree(newPlan);
            return true;
        }
    };

    class ProcessorPowerSettings {
    public:
        static bool SetMinMaxState(GUID* scheme, DWORD minAC, DWORD maxAC) {
            bool ok = true;
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_PROCESSOR_SETTINGS_SUBGROUP,
                &GUID_PROCESSOR_THROTTLE_MINIMUM, minAC) == ERROR_SUCCESS);
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_PROCESSOR_SETTINGS_SUBGROUP,
                &GUID_PROCESSOR_THROTTLE_MAXIMUM, maxAC) == ERROR_SUCCESS);
            return ok;
        }

        static bool DisableCoreParking(GUID* scheme) {
            GUID corePark = { 0x0cc5b647, 0xc1df, 0x4637, {0x89, 0x1a, 0xde, 0xc3, 0x5c, 0x31, 0x85, 0x83} };
            GUID minCores = { 0x0cc5b647, 0xc1df, 0x4637, {0x89, 0x1a, 0xde, 0xc3, 0x5c, 0x31, 0x85, 0x84} };
            bool ok = true;
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_PROCESSOR_SETTINGS_SUBGROUP, &corePark, 0) == ERROR_SUCCESS);
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_PROCESSOR_SETTINGS_SUBGROUP, &minCores, 100) == ERROR_SUCCESS);
            return ok;
        }

        static bool SetBoostMode(GUID* scheme, DWORD mode) {
            GUID boostGuid = { 0xbe337238, 0x0d82, 0x4146, {0xa9, 0x60, 0x4f, 0x37, 0x49, 0xd4, 0x70, 0xc7} };
            return PowerWriteACValueIndex(nullptr, scheme, &GUID_PROCESSOR_SETTINGS_SUBGROUP, &boostGuid, mode) == ERROR_SUCCESS;
        }
    };

    class SleepManager {
    public:
        static bool DisableAllSleep(GUID* scheme) {
            bool ok = true;
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_SLEEP_SUBGROUP, &GUID_STANDBY_TIMEOUT, 0) == ERROR_SUCCESS);
            ok &= (PowerWriteDCValueIndex(nullptr, scheme, &GUID_SLEEP_SUBGROUP, &GUID_STANDBY_TIMEOUT, 0) == ERROR_SUCCESS);
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_SLEEP_SUBGROUP, &GUID_HIBERNATE_TIMEOUT, 0) == ERROR_SUCCESS);
            ok &= (PowerWriteDCValueIndex(nullptr, scheme, &GUID_SLEEP_SUBGROUP, &GUID_HIBERNATE_TIMEOUT, 0) == ERROR_SUCCESS);
            return ok;
        }

        static bool DisableHibernation() {
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            std::wstring cmd = L"powercfg /hibernate off";
            return CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
        }
    };

    class DisplayPowerSettings {
    public:
        static bool SetMonitorTimeout(GUID* scheme, DWORD acMinutes, DWORD dcMinutes) {
            bool ok = true;
            ok &= (PowerWriteACValueIndex(nullptr, scheme, &GUID_VIDEO_SUBGROUP, &GUID_MONITOR_POWER_ON, acMinutes * 60) == ERROR_SUCCESS);
            ok &= (PowerWriteDCValueIndex(nullptr, scheme, &GUID_VIDEO_SUBGROUP, &GUID_MONITOR_POWER_ON, dcMinutes * 60) == ERROR_SUCCESS);
            return ok;
        }
    };

    class PowerManager {
        GUID* activeScheme_ = nullptr;

        bool GetActiveScheme() {
            return PowerGetActiveScheme(nullptr, &activeScheme_) == ERROR_SUCCESS;
        }

    public:
        PowerManager() { GetActiveScheme(); }
        ~PowerManager() { if (activeScheme_) LocalFree(activeScheme_); }

        bool ApplyGamingPowerProfile() {
            if (!GetActiveScheme()) return false;
            bool ok = true;
            ok &= ProcessorPowerSettings::SetMinMaxState(activeScheme_, 100, 100);
            ok &= ProcessorPowerSettings::DisableCoreParking(activeScheme_);
            ok &= ProcessorPowerSettings::SetBoostMode(activeScheme_, 2);
            ok &= SleepManager::DisableAllSleep(activeScheme_);
            ok &= DisplayPowerSettings::SetMonitorTimeout(activeScheme_, 0, 0);
            PowerSetActiveScheme(nullptr, activeScheme_);
            return ok;
        }

        bool CreateAndApplyTweakifyScheme() {
            return PowerSchemeManager::CreateUltimatePerformancePlan();
        }

        std::vector<PowerSchemeInfo> GetAvailableSchemes() {
            return PowerSchemeManager::EnumerateSchemes();
        }

        bool DisableHibernation() {
            return SleepManager::DisableHibernation();
        }
    };

}
}
}
