#include <string>
#include <vector>
#include <map>
#include <chrono>
#include <thread>
#include <mutex>
#include <atomic>
#include <functional>
#include <numeric>
#include <algorithm>
#include <memory>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <pdh.h>
#include <psapi.h>
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "psapi.lib")
#endif

struct CpuStats {
    float usage_percent{ 0 };
    float frequency_mhz{ 0 };
    float temperature_c{ 0 };
    int core_count{ 0 };
    int thread_count{ 0 };
    std::vector<float> per_core_usage;
};

struct MemoryStats {
    uint64_t total_mb{ 0 };
    uint64_t used_mb{ 0 };
    uint64_t available_mb{ 0 };
    float usage_percent{ 0 };
    uint64_t page_file_total_mb{ 0 };
    uint64_t page_file_used_mb{ 0 };
};

struct GpuStats {
    std::string name;
    float usage_percent{ 0 };
    uint64_t vram_total_mb{ 0 };
    uint64_t vram_used_mb{ 0 };
    float temperature_c{ 0 };
    float power_draw_w{ 0 };
};

struct DiskStats {
    std::string drive_letter;
    std::string label;
    uint64_t total_gb{ 0 };
    uint64_t free_gb{ 0 };
    float read_mb_s{ 0 };
    float write_mb_s{ 0 };
    float usage_percent{ 0 };
};

struct NetworkStats {
    std::string adapter_name;
    float download_mb_s{ 0 };
    float upload_mb_s{ 0 };
    uint64_t total_received_mb{ 0 };
    uint64_t total_sent_mb{ 0 };
    int ping_ms{ 0 };
};

struct SystemSnapshot {
    CpuStats cpu;
    MemoryStats memory;
    GpuStats gpu;
    std::vector<DiskStats> disks;
    NetworkStats network;
    std::chrono::system_clock::time_point timestamp;
};

class CpuSampler {
#ifdef _WIN32
    PDH_HQUERY query_{ nullptr };
    PDH_HCOUNTER counter_{ nullptr };
#endif
    SYSTEM_INFO sys_info_{};

public:
    CpuSampler() {
#ifdef _WIN32
        GetSystemInfo(&sys_info_);
        PdhOpenQuery(nullptr, 0, &query_);
        PdhAddEnglishCounterA(query_, "\\Processor(_Total)\\% Processor Time", 0, &counter_);
        PdhCollectQueryData(query_);
#endif
    }

    ~CpuSampler() {
#ifdef _WIN32
        if (query_) PdhCloseQuery(query_);
#endif
    }

    CpuStats Sample() {
        CpuStats stats;
#ifdef _WIN32
        stats.core_count = sys_info_.dwNumberOfProcessors;
        stats.thread_count = sys_info_.dwNumberOfProcessors;

        PdhCollectQueryData(query_);
        PDH_FMT_COUNTERVALUE val;
        PdhGetFormattedCounterValue(counter_, PDH_FMT_DOUBLE, nullptr, &val);
        stats.usage_percent = static_cast<float>(val.doubleValue);
#endif
        return stats;
    }
};

class MemorySampler {
public:
    MemoryStats Sample() {
        MemoryStats stats;
#ifdef _WIN32
        MEMORYSTATUSEX memex{};
        memex.dwLength = sizeof(memex);
        if (GlobalMemoryStatusEx(&memex)) {
            stats.total_mb = memex.ullTotalPhys / (1024 * 1024);
            stats.available_mb = memex.ullAvailPhys / (1024 * 1024);
            stats.used_mb = stats.total_mb - stats.available_mb;
            stats.usage_percent = 100.0f * (float)memex.dwMemoryLoad;
            stats.page_file_total_mb = memex.ullTotalPageFile / (1024 * 1024);
            stats.page_file_used_mb = (memex.ullTotalPageFile - memex.ullAvailPageFile) / (1024 * 1024);
        }
#endif
        return stats;
    }
};

class DiskSampler {
public:
    std::vector<DiskStats> Sample() {
        std::vector<DiskStats> results;
#ifdef _WIN32
        DWORD drives = GetLogicalDrives();
        for (int i = 0; i < 26; i++) {
            if (!(drives & (1 << i))) continue;
            char letter = 'A' + i;
            std::string root = std::string(1, letter) + ":\\";
            if (GetDriveTypeA(root.c_str()) != DRIVE_FIXED) continue;

            ULARGE_INTEGER free_bytes{}, total_bytes{};
            if (!GetDiskFreeSpaceExA(root.c_str(), nullptr, &total_bytes, &free_bytes)) continue;

            DiskStats ds;
            ds.drive_letter = std::string(1, letter) + ":";
            ds.total_gb = total_bytes.QuadPart / (1024ull * 1024 * 1024);
            ds.free_gb = free_bytes.QuadPart / (1024ull * 1024 * 1024);
            ds.usage_percent = 100.0f * (1.0f - (float)ds.free_gb / (float)ds.total_gb);

            char label[MAX_PATH]{};
            GetVolumeInformationA(root.c_str(), label, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
            ds.label = label;
            results.push_back(ds);
        }
#endif
        return results;
    }
};

class ProcessList {
public:
    struct ProcessInfo {
        uint32_t pid;
        std::string name;
        float cpu_percent;
        uint64_t ram_mb;
        std::string priority;
    };

    std::vector<ProcessInfo> GetTopByRam(size_t limit = 10) {
        std::vector<ProcessInfo> processes;
#ifdef _WIN32
        DWORD pids[1024]{};
        DWORD needed = 0;
        if (!EnumProcesses(pids, sizeof(pids), &needed)) return processes;

        for (DWORD i = 0; i < needed / sizeof(DWORD); i++) {
            if (!pids[i]) continue;
            HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pids[i]);
            if (!h) continue;

            char name[MAX_PATH]{};
            HMODULE mod;
            DWORD needed2;
            if (EnumProcessModules(h, &mod, sizeof(mod), &needed2)) {
                GetModuleBaseNameA(h, mod, name, MAX_PATH);
            }

            PROCESS_MEMORY_COUNTERS pmc{};
            pmc.cb = sizeof(pmc);
            GetProcessMemoryInfo(h, &pmc, sizeof(pmc));
            CloseHandle(h);

            ProcessInfo pi;
            pi.pid = pids[i];
            pi.name = name;
            pi.ram_mb = pmc.WorkingSetSize / (1024 * 1024);
            pi.cpu_percent = 0;
            processes.push_back(pi);
        }
#endif
        std::sort(processes.begin(), processes.end(), [](const ProcessInfo& a, const ProcessInfo& b) {
            return a.ram_mb > b.ram_mb;
        });
        if (processes.size() > limit) processes.resize(limit);
        return processes;
    }
};

class SystemMonitor {
    std::unique_ptr<CpuSampler> cpu_sampler_;
    std::unique_ptr<MemorySampler> mem_sampler_;
    std::unique_ptr<DiskSampler> disk_sampler_;
    std::atomic<bool> running_{ false };
    std::thread poll_thread_;
    std::mutex snapshot_mtx_;
    SystemSnapshot latest_snapshot_;
    std::function<void(const SystemSnapshot&)> on_snapshot_;
    int poll_interval_ms_{ 1000 };

    void PollLoop() {
        while (running_) {
            SystemSnapshot snap;
            snap.cpu = cpu_sampler_->Sample();
            snap.memory = mem_sampler_->Sample();
            snap.disks = disk_sampler_->Sample();
            snap.timestamp = std::chrono::system_clock::now();

            {
                std::lock_guard<std::mutex> lock(snapshot_mtx_);
                latest_snapshot_ = snap;
            }

            if (on_snapshot_) on_snapshot_(snap);
            std::this_thread::sleep_for(std::chrono::milliseconds(poll_interval_ms_));
        }
    }

public:
    SystemMonitor() {
        cpu_sampler_ = std::make_unique<CpuSampler>();
        mem_sampler_ = std::make_unique<MemorySampler>();
        disk_sampler_ = std::make_unique<DiskSampler>();
    }

    void SetInterval(int ms) { poll_interval_ms_ = ms; }

    void OnSnapshot(std::function<void(const SystemSnapshot&)> cb) {
        on_snapshot_ = std::move(cb);
    }

    void Start() {
        if (running_) return;
        running_ = true;
        poll_thread_ = std::thread(&SystemMonitor::PollLoop, this);
    }

    void Stop() {
        running_ = false;
        if (poll_thread_.joinable()) poll_thread_.join();
    }

    SystemSnapshot GetLatest() {
        std::lock_guard<std::mutex> lock(snapshot_mtx_);
        return latest_snapshot_;
    }

    ~SystemMonitor() { Stop(); }
};
