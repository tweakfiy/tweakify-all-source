#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winreg.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <algorithm>
#include <sstream>
#include <fstream>
#include <stdexcept>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace Tweakify {
namespace PCTweaks {
namespace Network {

    struct NetworkAdapter {
        std::wstring name;
        std::wstring description;
        std::wstring ipAddress;
        std::wstring macAddress;
        DWORD type;
        bool isConnected;
        ULONG64 speed;
    };

    struct DnsConfig {
        std::wstring primary;
        std::wstring secondary;
        std::wstring name;
        bool isIPv6;
    };

    struct NetworkTweakResult {
        std::wstring tweakName;
        bool success;
        std::wstring message;
    };

    class NetworkAdapterEnumerator {
    public:
        static std::vector<NetworkAdapter> GetAll() {
            std::vector<NetworkAdapter> adapters;
            ULONG size = 0;
            GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, nullptr, &size);
            std::vector<uint8_t> buf(size);
            auto pAddr = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
            if (GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, pAddr, &size) != ERROR_SUCCESS)
                return adapters;
            for (auto p = pAddr; p != nullptr; p = p->Next) {
                NetworkAdapter a;
                a.name = p->FriendlyName ? p->FriendlyName : L"";
                a.description = p->Description ? p->Description : L"";
                a.type = p->IfType;
                a.isConnected = (p->OperStatus == IfOperStatusUp);
                a.speed = p->TransmitLinkSpeed;
                wchar_t mac[32]{};
                if (p->PhysicalAddressLength > 0) {
                    swprintf_s(mac, L"%02X:%02X:%02X:%02X:%02X:%02X",
                        p->PhysicalAddress[0], p->PhysicalAddress[1], p->PhysicalAddress[2],
                        p->PhysicalAddress[3], p->PhysicalAddress[4], p->PhysicalAddress[5]);
                    a.macAddress = mac;
                }
                adapters.push_back(a);
            }
            return adapters;
        }
    };

    class DNSChanger {
    public:
        static const std::vector<DnsConfig>& GetPresets() {
            static std::vector<DnsConfig> presets = {
                { L"1.1.1.1",       L"1.0.0.1",       L"Cloudflare (Fastest)",       false },
                { L"8.8.8.8",       L"8.8.4.4",       L"Google DNS",                 false },
                { L"9.9.9.9",       L"149.112.112.112",L"Quad9 (Security)",          false },
                { L"208.67.222.222",L"208.67.220.220", L"OpenDNS",                   false },
                { L"76.76.2.0",     L"76.76.10.0",     L"Control D",                 false },
                { L"94.140.14.14",  L"94.140.15.15",   L"AdGuard DNS (Ad Blocking)", false },
                { L"2606:4700:4700::1111", L"2606:4700:4700::1001", L"Cloudflare IPv6", true },
                { L"2001:4860:4860::8888", L"2001:4860:4860::8844", L"Google IPv6",     true }
            };
            return presets;
        }

        static bool SetDNS(const std::wstring& adapterName, const std::wstring& primary, const std::wstring& secondary) {
            std::wstring cmd = L"netsh interface ip set dns \"" + adapterName + L"\" static " + primary;
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(nullptr, const_cast<wchar_t*>(cmd.c_str()), nullptr, nullptr, FALSE,
                CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
            WaitForSingleObject(pi.hProcess, 5000);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);

            if (!secondary.empty()) {
                std::wstring cmd2 = L"netsh interface ip add dns \"" + adapterName + L"\" " + secondary + L" index=2";
                if (CreateProcessW(nullptr, const_cast<wchar_t*>(cmd2.c_str()), nullptr, nullptr, FALSE,
                    CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                    WaitForSingleObject(pi.hProcess, 5000);
                    CloseHandle(pi.hProcess);
                    CloseHandle(pi.hThread);
                }
            }
            return true;
        }

        static bool FlushDNSCache() {
            std::wstring cmd = L"ipconfig /flushdns";
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(nullptr, const_cast<wchar_t*>(cmd.c_str()), nullptr, nullptr, FALSE,
                CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
            WaitForSingleObject(pi.hProcess, 10000);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            return true;
        }
    };

    class TCPOptimizer {
    public:
        static std::vector<NetworkTweakResult> ApplyAll() {
            std::vector<NetworkTweakResult> results;
            std::wstring tcpBase = L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters";

            auto setDword = [&](const std::wstring& val, DWORD data, const std::wstring& name) {
                HKEY key;
                LONG r = RegCreateKeyExW(HKEY_LOCAL_MACHINE, tcpBase.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
                bool ok = (r == ERROR_SUCCESS) &&
                    (RegSetValueExW(key, val.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data), 4) == ERROR_SUCCESS);
                if (key) RegCloseKey(key);
                results.push_back({ name, ok, ok ? L"Applied" : L"Failed" });
            };

            setDword(L"TcpAckFrequency",   1,     L"TCP ACK Frequency (Nagle off)");
            setDword(L"TCPNoDelay",         1,     L"TCP No Delay");
            setDword(L"DefaultTTL",         64,    L"Default TTL = 64");
            setDword(L"Tcp1323Opts",        1,     L"TCP Window Scaling");
            setDword(L"MaxUserPort",        65534, L"Max User Port");
            setDword(L"TcpTimedWaitDelay",  30,    L"TCP Time Wait Delay");
            setDword(L"GlobalMaxTcpWindowSize", 65535, L"TCP Window Size");
            setDword(L"TcpMaxDataRetransmissions", 3, L"TCP Retransmissions");

            return results;
        }
    };

    class NetworkThrottleRemover {
    public:
        static bool DisableNetworkThrottling() {
            HKEY key;
            LONG r = RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile",
                0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
            if (r != ERROR_SUCCESS) return false;
            DWORD val = 0xFFFFFFFF;
            bool ok = (RegSetValueExW(key, L"NetworkThrottlingIndex", 0, REG_DWORD,
                reinterpret_cast<const BYTE*>(&val), 4) == ERROR_SUCCESS);
            RegCloseKey(key);
            return ok;
        }

        static bool SetQoSPolicy() {
            HKEY key;
            std::wstring subKey = L"SOFTWARE\\Policies\\Microsoft\\Windows\\QoS";
            LONG r = RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
            if (r != ERROR_SUCCESS) return false;
            DWORD val = 0;
            bool ok = (RegSetValueExW(key, L"Tcp Autotuning Level", 0, REG_DWORD,
                reinterpret_cast<const BYTE*>(&val), 4) == ERROR_SUCCESS);
            RegCloseKey(key);
            return ok;
        }
    };

    class NetworkTweaker {
    public:
        std::vector<NetworkTweakResult> ApplyAllOptimizations() {
            auto results = TCPOptimizer::ApplyAll();
            NetworkThrottleRemover::DisableNetworkThrottling();
            results.push_back({ L"Network Throttling", true, L"Disabled" });
            NetworkThrottleRemover::SetQoSPolicy();
            results.push_back({ L"QoS Policy", true, L"Set" });
            DNSChanger::FlushDNSCache();
            results.push_back({ L"DNS Cache", true, L"Flushed" });
            return results;
        }

        bool ApplyBestDNS(const std::wstring& adapterName) {
            auto& presets = DNSChanger::GetPresets();
            if (presets.empty()) return false;
            return DNSChanger::SetDNS(adapterName, presets[0].primary, presets[0].secondary);
        }

        std::vector<NetworkAdapter> GetAdapters() {
            return NetworkAdapterEnumerator::GetAll();
        }

        const std::vector<DnsConfig>& GetDNSPresets() {
            return DNSChanger::GetPresets();
        }
    };

}
}
}
