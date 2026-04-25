#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <optional>
#include <variant>
#include <map>
#include <sstream>
#include <chrono>
#include <thread>
#include <mutex>
#include <atomic>
#include <filesystem>
#include <fstream>

namespace Tweakify {
namespace Utils {

    class StringUtils {
    public:
        static std::wstring ToWString(const std::string& s) {
            if (s.empty()) return {};
            int size = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
            std::wstring ws(size - 1, 0);
            MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, ws.data(), size);
            return ws;
        }

        static std::string ToUTF8(const std::wstring& ws) {
            if (ws.empty()) return {};
            int size = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string s(size - 1, 0);
            WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, s.data(), size, nullptr, nullptr);
            return s;
        }

        static std::wstring ToUpper(std::wstring s) {
            for (auto& c : s) c = towupper(c);
            return s;
        }

        static std::wstring ToLower(std::wstring s) {
            for (auto& c : s) c = towlower(c);
            return s;
        }

        static bool StartsWith(const std::wstring& s, const std::wstring& prefix) {
            return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
        }

        static bool EndsWith(const std::wstring& s, const std::wstring& suffix) {
            return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
        }

        static std::vector<std::wstring> Split(const std::wstring& s, wchar_t delim) {
            std::vector<std::wstring> parts;
            std::wistringstream ss(s);
            std::wstring part;
            while (std::getline(ss, part, delim)) parts.push_back(part);
            return parts;
        }

        static std::wstring Join(const std::vector<std::wstring>& parts, const std::wstring& sep) {
            std::wstring result;
            for (size_t i = 0; i < parts.size(); ++i) {
                if (i > 0) result += sep;
                result += parts[i];
            }
            return result;
        }

        static std::wstring Trim(std::wstring s) {
            auto notSpace = [](wchar_t c) { return !iswspace(c); };
            s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
            s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
            return s;
        }

        static std::wstring Format(const wchar_t* fmt, ...) {
            va_list args;
            va_start(args, fmt);
            int size = _vscwprintf(fmt, args) + 1;
            std::wstring result(size, 0);
            vswprintf_s(result.data(), size, fmt, args);
            va_end(args);
            result.pop_back();
            return result;
        }
    };

    class FileUtils {
    public:
        static bool Exists(const std::wstring& path) {
            return std::filesystem::exists(path);
        }

        static bool IsDirectory(const std::wstring& path) {
            return std::filesystem::is_directory(path);
        }

        static bool CreateDirs(const std::wstring& path) {
            std::error_code ec;
            return std::filesystem::create_directories(path, ec);
        }

        static bool Copy(const std::wstring& src, const std::wstring& dst, bool overwrite = true) {
            std::error_code ec;
            auto options = overwrite
                ? std::filesystem::copy_options::overwrite_existing
                : std::filesystem::copy_options::none;
            std::filesystem::copy_file(src, dst, options, ec);
            return !ec;
        }

        static bool Delete(const std::wstring& path) {
            std::error_code ec;
            return std::filesystem::remove(path, ec);
        }

        static uintmax_t FileSize(const std::wstring& path) {
            std::error_code ec;
            return std::filesystem::file_size(path, ec);
        }

        static std::vector<std::wstring> ListFiles(const std::wstring& dir, const std::wstring& ext = L"") {
            std::vector<std::wstring> files;
            if (!std::filesystem::exists(dir)) return files;
            for (auto& entry : std::filesystem::directory_iterator(dir)) {
                if (ext.empty() || entry.path().extension() == ext) {
                    files.push_back(entry.path().wstring());
                }
            }
            return files;
        }

        static std::wstring ReadAllText(const std::wstring& path) {
            std::wifstream f(path);
            std::wstringstream ss;
            ss << f.rdbuf();
            return ss.str();
        }

        static bool WriteAllText(const std::wstring& path, const std::wstring& content) {
            std::wofstream f(path);
            f << content;
            return f.good();
        }

        static bool AppendText(const std::wstring& path, const std::wstring& content) {
            std::wofstream f(path, std::ios::app);
            f << content;
            return f.good();
        }

        static std::wstring GetExtension(const std::wstring& path) {
            return std::filesystem::path(path).extension().wstring();
        }

        static std::wstring GetFileName(const std::wstring& path) {
            return std::filesystem::path(path).filename().wstring();
        }

        static std::wstring GetDirectory(const std::wstring& path) {
            return std::filesystem::path(path).parent_path().wstring();
        }
    };

    class ProcessUtils {
    public:
        static bool Run(const std::wstring& exe, const std::wstring& args = L"",
            bool wait = true, bool hidden = true, DWORD* exitCode = nullptr) {
            std::wstring cmd = L"\"" + exe + L"\" " + args;
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            if (hidden) {
                si.dwFlags = STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;
            }
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                hidden ? CREATE_NO_WINDOW : 0, nullptr, nullptr, &si, &pi)) return false;
            if (wait) {
                WaitForSingleObject(pi.hProcess, INFINITE);
                if (exitCode) GetExitCodeProcess(pi.hProcess, exitCode);
            }
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            return true;
        }

        static bool RunPowerShell(const std::wstring& script, std::wstring* output = nullptr) {
            std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + script + L"\"";
            if (!output) return Run(L"powershell.exe", L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + script + L"\"");
            HANDLE readPipe, writePipe;
            SECURITY_ATTRIBUTES sa{};
            sa.nLength = sizeof(sa);
            sa.bInheritHandle = TRUE;
            CreatePipe(&readPipe, &writePipe, &sa, 0);
            SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
            si.hStdOutput = writePipe;
            si.hStdError = writePipe;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                CloseHandle(readPipe);
                CloseHandle(writePipe);
                return false;
            }
            CloseHandle(writePipe);
            std::string outBuf;
            char buf[4096];
            DWORD read;
            while (ReadFile(readPipe, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
                buf[read] = 0;
                outBuf += buf;
            }
            WaitForSingleObject(pi.hProcess, INFINITE);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            CloseHandle(readPipe);
            if (output) *output = StringUtils::ToWString(outBuf);
            return true;
        }
    };

    class SystemInfoUtils {
    public:
        static bool IsAdmin() {
            HANDLE token;
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
            TOKEN_ELEVATION elevation{};
            DWORD size;
            bool ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
            CloseHandle(token);
            return ok && elevation.TokenIsElevated;
        }

        static std::wstring GetWindowsVersion() {
            OSVERSIONINFOEXW osvi{};
            osvi.dwOSVersionInfoSize = sizeof(osvi);
            typedef NTSTATUS(WINAPI* RtlGetVersionFunc)(OSVERSIONINFOEXW*);
            auto rtlGetVersion = reinterpret_cast<RtlGetVersionFunc>(
                GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
            if (rtlGetVersion) rtlGetVersion(&osvi);
            return StringUtils::Format(L"%d.%d.%d", osvi.dwMajorVersion, osvi.dwMinorVersion, osvi.dwBuildNumber);
        }

        static ULONGLONG GetTotalRAM() {
            MEMORYSTATUSEX mem{};
            mem.dwLength = sizeof(mem);
            GlobalMemoryStatusEx(&mem);
            return mem.ullTotalPhys;
        }

        static DWORD GetCPUCores() {
            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            return si.dwNumberOfProcessors;
        }

        static std::wstring GetComputerName() {
            wchar_t name[MAX_COMPUTERNAME_LENGTH + 1]{};
            DWORD size = sizeof(name) / sizeof(name[0]);
            GetComputerNameW(name, &size);
            return name;
        }
    };

    class Logger {
        std::wofstream file_;
        std::mutex mutex_;
        bool toConsole_ = true;

    public:
        enum class Level { Debug, Info, Warning, Error };

        Logger() = default;
        explicit Logger(const std::wstring& filePath) : file_(filePath, std::ios::app) {}

        void Log(Level level, const std::wstring& message) {
            std::lock_guard<std::mutex> lock(mutex_);
            auto now = std::chrono::system_clock::now();
            auto t = std::chrono::system_clock::to_time_t(now);
            wchar_t timeStr[32]{};
            struct tm tm_info{};
            localtime_s(&tm_info, &t);
            wcsftime(timeStr, sizeof(timeStr) / sizeof(wchar_t), L"%Y-%m-%d %H:%M:%S", &tm_info);
            const wchar_t* levelStr[] = { L"DEBUG", L"INFO", L"WARN", L"ERROR" };
            std::wstring line = StringUtils::Format(L"[%s] [%s] %s\n",
                timeStr, levelStr[static_cast<int>(level)], message.c_str());
            if (file_.is_open()) file_ << line;
            if (toConsole_) OutputDebugStringW(line.c_str());
        }

        void Info(const std::wstring& msg) { Log(Level::Info, msg); }
        void Warn(const std::wstring& msg) { Log(Level::Warning, msg); }
        void Error(const std::wstring& msg) { Log(Level::Error, msg); }
        void Debug(const std::wstring& msg) { Log(Level::Debug, msg); }
    };

}
}
