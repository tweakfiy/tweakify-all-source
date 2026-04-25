#pragma once
#include <string>
#include <vector>
#include <functional>
#include <thread>
#include <mutex>
#include <atomic>
#include <queue>
#include <condition_variable>
#include <memory>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Tweakify {

struct IPCMessage {
    uint32_t type;
    uint32_t flags;
    std::string payload;
    uint64_t id;
};

enum class MessageType : uint32_t {
    Ping          = 0x0001,
    Pong          = 0x0002,
    Subscribe     = 0x0010,
    Unsubscribe   = 0x0011,
    EventEmit     = 0x0020,
    CommandCall   = 0x0030,
    CommandResult = 0x0031,
    ErrorResult   = 0x0032,
    Shutdown      = 0xFFFF
};

class MessageQueue {
    std::queue<IPCMessage> queue_;
    std::mutex mtx_;
    std::condition_variable cv_;
    size_t max_size_;

public:
    explicit MessageQueue(size_t max_size = 1024) : max_size_(max_size) {}

    void Push(IPCMessage msg) {
        std::unique_lock<std::mutex> lock(mtx_);
        if (queue_.size() >= max_size_) queue_.pop();
        queue_.push(std::move(msg));
        cv_.notify_one();
    }

    bool Pop(IPCMessage& msg, int timeout_ms = 100) {
        std::unique_lock<std::mutex> lock(mtx_);
        if (cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                [this] { return !queue_.empty(); })) {
            msg = std::move(queue_.front());
            queue_.pop();
            return true;
        }
        return false;
    }

    size_t Size() const {
        std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(mtx_));
        return queue_.size();
    }
};

class IPCServer {
    std::string pipe_name_;
    std::atomic<bool> running_{ false };
    std::thread accept_thread_;
    std::function<void(const IPCMessage&)> on_message_;
    uint64_t next_id_{ 1 };

public:
    explicit IPCServer(const std::string& name) : pipe_name_(name) {}

    void OnMessage(std::function<void(const IPCMessage&)> cb) {
        on_message_ = std::move(cb);
    }

    bool Start() {
        running_ = true;
        accept_thread_ = std::thread(&IPCServer::AcceptLoop, this);
        return true;
    }

    void Stop() {
        running_ = false;
        if (accept_thread_.joinable()) accept_thread_.join();
    }

    ~IPCServer() { Stop(); }

private:
    void AcceptLoop() {
        while (running_) {
#ifdef _WIN32
            std::string full = "\\\\.\\pipe\\" + pipe_name_;
            HANDLE h = CreateNamedPipeA(full.c_str(),
                PIPE_ACCESS_DUPLEX,
                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
                PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }
            if (ConnectNamedPipe(h, nullptr)) {
                std::thread([this, h]() { HandleClient(h); }).detach();
            } else {
                CloseHandle(h);
            }
#else
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
#endif
        }
    }

    void HandleClient([[maybe_unused]] void* handle) {
#ifdef _WIN32
        HANDLE h = static_cast<HANDLE>(handle);
        char buf[65536];
        DWORD read = 0;
        while (ReadFile(h, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
            buf[read] = 0;
            IPCMessage msg;
            msg.payload = std::string(buf, read);
            msg.id = next_id_++;
            if (on_message_) on_message_(msg);
        }
        CloseHandle(h);
#endif
    }
};

class IPCClient {
    std::string pipe_name_;
    std::atomic<bool> connected_{ false };
    uint64_t next_id_{ 1 };

#ifdef _WIN32
    HANDLE handle_{ INVALID_HANDLE_VALUE };
#endif

public:
    explicit IPCClient(const std::string& name) : pipe_name_(name) {}

    bool Connect(int retry_ms = 500) {
#ifdef _WIN32
        std::string full = "\\\\.\\pipe\\" + pipe_name_;
        for (int attempt = 0; attempt < 5; attempt++) {
            handle_ = CreateFileA(full.c_str(), GENERIC_READ | GENERIC_WRITE,
                0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (handle_ != INVALID_HANDLE_VALUE) {
                connected_ = true;
                return true;
            }
            if (!WaitNamedPipeA(full.c_str(), retry_ms)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(retry_ms));
            }
        }
#endif
        return false;
    }

    bool Send(const IPCMessage& msg) {
        if (!connected_) return false;
#ifdef _WIN32
        DWORD written = 0;
        return WriteFile(handle_, msg.payload.data(),
            (DWORD)msg.payload.size(), &written, nullptr)
            && written == (DWORD)msg.payload.size();
#else
        return false;
#endif
    }

    void Disconnect() {
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
#endif
        connected_ = false;
    }

    bool IsConnected() const { return connected_; }
    ~IPCClient() { Disconnect(); }
};

}
