#include <string>
#include <vector>
#include <map>
#include <chrono>
#include <functional>
#include <thread>
#include <mutex>
#include <atomic>
#include <cstring>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

struct RPCActivity {
    std::string application_id;
    std::string state;
    std::string details;
    std::string large_image_key;
    std::string large_image_text;
    std::string small_image_key;
    std::string small_image_text;
    int64_t start_timestamp{ 0 };
    int64_t end_timestamp{ 0 };
    std::string party_id;
    int party_size{ 0 };
    int party_max{ 0 };
    std::string match_secret;
    std::string join_secret;
    std::string spectate_secret;
    bool instance{ false };
};

struct RPCPacket {
    uint32_t opcode;
    uint32_t length;
    std::vector<uint8_t> data;
};

enum class RPCOpcode : uint32_t {
    Handshake = 0,
    Frame = 1,
    Close = 2,
    Ping = 3,
    Pong = 4
};

class PipeConnection {
    std::string pipe_name_;
#ifdef _WIN32
    HANDLE pipe_handle_{ INVALID_HANDLE_VALUE };
#else
    int fd_{ -1 };
#endif
    bool connected_{ false };

public:
    explicit PipeConnection(const std::string& name) : pipe_name_(name) {}

    ~PipeConnection() { Close(); }

    bool Open() {
#ifdef _WIN32
        for (int i = 0; i < 10; i++) {
            std::string path = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
            pipe_handle_ = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            if (pipe_handle_ != INVALID_HANDLE_VALUE) {
                connected_ = true;
                return true;
            }
        }
        return false;
#else
        return false;
#endif
    }

    void Close() {
#ifdef _WIN32
        if (pipe_handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(pipe_handle_);
            pipe_handle_ = INVALID_HANDLE_VALUE;
        }
#endif
        connected_ = false;
    }

    bool IsConnected() const { return connected_; }

    bool Write(const void* data, size_t len) {
        if (!connected_) return false;
#ifdef _WIN32
        DWORD written = 0;
        return WriteFile(pipe_handle_, data, (DWORD)len, &written, nullptr) && written == len;
#else
        return false;
#endif
    }

    bool Read(void* buf, size_t len) {
        if (!connected_) return false;
#ifdef _WIN32
        DWORD read = 0;
        return ReadFile(pipe_handle_, buf, (DWORD)len, &read, nullptr) && read == len;
#else
        return false;
#endif
    }
};

class RPCSerializer {
public:
    static std::string ActivityToJson(const RPCActivity& act, int nonce) {
        std::string j = "{";
        j += "\"cmd\":\"SET_ACTIVITY\",";
        j += "\"nonce\":\"" + std::to_string(nonce) + "\",";
        j += "\"args\":{";
        j += "\"pid\":" + std::to_string(
#ifdef _WIN32
            (int)GetCurrentProcessId()
#else
            0
#endif
        ) + ",";
        j += "\"activity\":{";
        j += "\"state\":\"" + EscapeJson(act.state) + "\",";
        j += "\"details\":\"" + EscapeJson(act.details) + "\",";

        if (act.start_timestamp > 0) {
            j += "\"timestamps\":{\"start\":" + std::to_string(act.start_timestamp) + "},";
        }

        j += "\"assets\":{";
        j += "\"large_image\":\"" + act.large_image_key + "\",";
        j += "\"large_text\":\"" + EscapeJson(act.large_image_text) + "\"";
        if (!act.small_image_key.empty()) {
            j += ",\"small_image\":\"" + act.small_image_key + "\"";
            j += ",\"small_text\":\"" + EscapeJson(act.small_image_text) + "\"";
        }
        j += "},";

        j += "\"instance\":" + std::string(act.instance ? "true" : "false");
        j += "}}}";
        return j;
    }

    static std::string HandshakeJson(const std::string& app_id) {
        return "{\"v\":1,\"client_id\":\"" + app_id + "\"}";
    }

private:
    static std::string EscapeJson(const std::string& s) {
        std::string r;
        for (char c : s) {
            switch (c) {
            case '"': r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\n': r += "\\n"; break;
            case '\r': r += "\\r"; break;
            case '\t': r += "\\t"; break;
            default: r += c;
            }
        }
        return r;
    }
};

class RPCClient {
    std::unique_ptr<PipeConnection> pipe_;
    std::string app_id_;
    std::atomic<bool> running_{ false };
    std::thread read_thread_;
    std::mutex send_mtx_;
    int nonce_{ 1 };
    std::function<void(const std::string&)> on_message_;
    std::function<void()> on_ready_;
    std::function<void(int, const std::string&)> on_error_;

    void SendPacket(RPCOpcode op, const std::string& payload) {
        std::lock_guard<std::mutex> lock(send_mtx_);
        uint32_t opcode = static_cast<uint32_t>(op);
        uint32_t len = static_cast<uint32_t>(payload.size());
        pipe_->Write(&opcode, 4);
        pipe_->Write(&len, 4);
        pipe_->Write(payload.data(), len);
    }

    void ReadLoop() {
        while (running_) {
            uint32_t opcode = 0, len = 0;
            if (!pipe_->Read(&opcode, 4) || !pipe_->Read(&len, 4)) {
                running_ = false;
                break;
            }
            std::vector<char> buf(len + 1, 0);
            if (len > 0) pipe_->Read(buf.data(), len);

            if (opcode == static_cast<uint32_t>(RPCOpcode::Frame)) {
                if (on_message_) on_message_(std::string(buf.data()));
            } else if (opcode == static_cast<uint32_t>(RPCOpcode::Ping)) {
                SendPacket(RPCOpcode::Pong, std::string(buf.data(), len));
            }
        }
    }

public:
    explicit RPCClient(const std::string& app_id)
        : app_id_(app_id)
        , pipe_(std::make_unique<PipeConnection>("discord-ipc"))
    {}

    ~RPCClient() { Disconnect(); }

    void OnMessage(std::function<void(const std::string&)> cb) { on_message_ = std::move(cb); }
    void OnReady(std::function<void()> cb) { on_ready_ = std::move(cb); }
    void OnError(std::function<void(int, const std::string&)> cb) { on_error_ = std::move(cb); }

    bool Connect() {
        if (!pipe_->Open()) return false;
        SendPacket(RPCOpcode::Handshake, RPCSerializer::HandshakeJson(app_id_));
        running_ = true;
        read_thread_ = std::thread(&RPCClient::ReadLoop, this);
        if (on_ready_) on_ready_();
        return true;
    }

    void Disconnect() {
        running_ = false;
        pipe_->Close();
        if (read_thread_.joinable()) read_thread_.join();
    }

    void SetActivity(const RPCActivity& act) {
        if (!pipe_->IsConnected()) return;
        std::string json = RPCSerializer::ActivityToJson(act, nonce_++);
        SendPacket(RPCOpcode::Frame, json);
    }

    void ClearActivity() {
        if (!pipe_->IsConnected()) return;
        std::string json = "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\"" +
            std::to_string(nonce_++) + "\",\"args\":{\"pid\":" +
            std::to_string(
#ifdef _WIN32
                (int)GetCurrentProcessId()
#else
                0
#endif
            ) + "}}";
        SendPacket(RPCOpcode::Frame, json);
    }
};

class CordifyRPC {
    std::unique_ptr<RPCClient> client_;
    RPCActivity current_activity_;
    std::string default_app_id_{ "1234567890123456789" };

public:
    void Initialize(const std::string& app_id = "") {
        std::string id = app_id.empty() ? default_app_id_ : app_id;
        client_ = std::make_unique<RPCClient>(id);
        client_->OnReady([this]() { ApplyDefaultActivity(); });
        client_->Connect();
    }

    void SetCustomStatus(const std::string& state, const std::string& details,
        const std::string& image = "cordify_logo") {
        RPCActivity act;
        act.application_id = default_app_id_;
        act.state = state;
        act.details = details;
        act.large_image_key = image;
        act.large_image_text = "Cordify";
        act.start_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        current_activity_ = act;
        if (client_) client_->SetActivity(act);
    }

    void Clear() {
        if (client_) client_->ClearActivity();
    }

    void Shutdown() {
        if (client_) client_->Disconnect();
    }

private:
    void ApplyDefaultActivity() {
        SetCustomStatus("Using Cordify", "Enhanced Discord", "cordify_logo");
    }
};
