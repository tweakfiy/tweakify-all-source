#pragma once
#include <string>
#include <fstream>
#include <iostream>
#include <sstream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <functional>
#include <vector>
#include <memory>
#include <atomic>

namespace Tweakify {

enum class LogLevel { Trace = 0, Debug, Info, Warn, Error, Fatal };

struct LogEntry {
    LogLevel level;
    std::string message;
    std::string source;
    std::chrono::system_clock::time_point timestamp;
    uint64_t thread_id;
};

class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void Write(const LogEntry& entry) = 0;
    virtual void Flush() {}
};

class ConsoleSink : public ILogSink {
    static const char* LevelColor(LogLevel level) {
        switch (level) {
        case LogLevel::Trace: return "\033[37m";
        case LogLevel::Debug: return "\033[36m";
        case LogLevel::Info:  return "\033[32m";
        case LogLevel::Warn:  return "\033[33m";
        case LogLevel::Error: return "\033[31m";
        case LogLevel::Fatal: return "\033[35m";
        default: return "\033[0m";
        }
    }
    static const char* LevelName(LogLevel level) {
        switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO ";
        case LogLevel::Warn:  return "WARN ";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
        default: return "?????";
        }
    }
public:
    void Write(const LogEntry& entry) override {
        auto t = std::chrono::system_clock::to_time_t(entry.timestamp);
        std::tm tm_buf{};
#ifdef _WIN32
        localtime_s(&tm_buf, &t);
#else
        localtime_r(&t, &tm_buf);
#endif
        std::cout << LevelColor(entry.level)
                  << std::put_time(&tm_buf, "%H:%M:%S")
                  << " [" << LevelName(entry.level) << "]"
                  << " [" << entry.source << "] "
                  << entry.message
                  << "\033[0m\n";
    }
    void Flush() override { std::cout.flush(); }
};

class FileSink : public ILogSink {
    std::ofstream file_;
    std::mutex mtx_;
    static const char* LevelName(LogLevel level) {
        switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
        default: return "?";
        }
    }
public:
    explicit FileSink(const std::string& path) {
        file_.open(path, std::ios::app);
    }
    void Write(const LogEntry& entry) override {
        std::lock_guard<std::mutex> lock(mtx_);
        auto t = std::chrono::system_clock::to_time_t(entry.timestamp);
        std::tm tm_buf{};
#ifdef _WIN32
        localtime_s(&tm_buf, &t);
#else
        localtime_r(&t, &tm_buf);
#endif
        file_ << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S")
              << " [" << LevelName(entry.level) << "]"
              << " [" << entry.source << "] "
              << entry.message << "\n";
    }
    void Flush() override { file_.flush(); }
};

class Logger {
    std::string name_;
    LogLevel min_level_{ LogLevel::Info };
    std::vector<std::shared_ptr<ILogSink>> sinks_;
    std::mutex sinks_mtx_;
    std::atomic<uint64_t> entry_count_{ 0 };

    void Emit(LogLevel level, const std::string& msg) {
        if (level < min_level_) return;
        LogEntry entry;
        entry.level = level;
        entry.message = msg;
        entry.source = name_;
        entry.timestamp = std::chrono::system_clock::now();
        entry.thread_id = entry_count_++;

        std::lock_guard<std::mutex> lock(sinks_mtx_);
        for (auto& sink : sinks_) sink->Write(entry);
    }

public:
    explicit Logger(const std::string& name) : name_(name) {}

    void AddSink(std::shared_ptr<ILogSink> sink) {
        std::lock_guard<std::mutex> lock(sinks_mtx_);
        sinks_.push_back(std::move(sink));
    }

    void SetLevel(LogLevel level) { min_level_ = level; }

    void Trace(const std::string& msg) { Emit(LogLevel::Trace, msg); }
    void Debug(const std::string& msg) { Emit(LogLevel::Debug, msg); }
    void Info(const std::string& msg)  { Emit(LogLevel::Info, msg); }
    void Warn(const std::string& msg)  { Emit(LogLevel::Warn, msg); }
    void Error(const std::string& msg) { Emit(LogLevel::Error, msg); }
    void Fatal(const std::string& msg) { Emit(LogLevel::Fatal, msg); }

    template<typename... Args>
    void Infof(const char* fmt, Args&&... args) {
        char buf[2048];
        snprintf(buf, sizeof(buf), fmt, std::forward<Args>(args)...);
        Info(std::string(buf));
    }

    void Flush() {
        std::lock_guard<std::mutex> lock(sinks_mtx_);
        for (auto& sink : sinks_) sink->Flush();
    }
};

class LoggerFactory {
    static std::shared_ptr<FileSink> file_sink_;
    static std::mutex mtx_;

public:
    static void InitFileLogging(const std::string& path) {
        std::lock_guard<std::mutex> lock(mtx_);
        file_sink_ = std::make_shared<FileSink>(path);
    }

    static std::shared_ptr<Logger> Create(const std::string& name, bool with_console = true) {
        auto logger = std::make_shared<Logger>(name);
        if (with_console) logger->AddSink(std::make_shared<ConsoleSink>());
        std::lock_guard<std::mutex> lock(mtx_);
        if (file_sink_) logger->AddSink(file_sink_);
        return logger;
    }
};

inline std::shared_ptr<FileSink> LoggerFactory::file_sink_ = nullptr;
inline std::mutex LoggerFactory::mtx_;

}
