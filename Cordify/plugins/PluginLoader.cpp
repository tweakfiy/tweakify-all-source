#include <windows.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <any>
#include <typeindex>
#include <optional>
#include <variant>
#include <set>

namespace Tweakify {
namespace Cordify {
namespace Plugins {

    enum class PluginStatus { Disabled, Loading, Active, Error, Crashed };
    enum class SettingType { Toggle, Slider, TextInput, Dropdown, ColorPicker, Keybind };
    enum class EventType { MessageSend, MessageReceive, VoiceConnect, VoiceDisconnect, ChannelSwitch, GuildJoin, ThemeChange };

    struct SettingDefinition {
        std::wstring key;
        std::wstring label;
        std::wstring description;
        SettingType type;
        std::variant<bool, int, double, std::wstring> defaultValue;
        std::optional<double> minValue;
        std::optional<double> maxValue;
        std::vector<std::pair<std::wstring, std::wstring>> options;
    };

    struct PluginEvent {
        EventType type;
        std::map<std::wstring, std::wstring> data;
        std::chrono::system_clock::time_point timestamp;
        bool cancelled;
    };

    using EventHandler = std::function<void(PluginEvent&)>;
    using SettingChangeCallback = std::function<void(const std::wstring&, const std::variant<bool, int, double, std::wstring>&)>;

    class PluginAPI {
    public:
        virtual ~PluginAPI() = default;
        virtual void Log(const std::wstring& msg) = 0;
        virtual void RegisterEventHandler(EventType type, EventHandler handler) = 0;
        virtual void UnregisterEventHandler(EventType type) = 0;
        virtual bool GetSetting(const std::wstring& key, std::variant<bool, int, double, std::wstring>& out) = 0;
        virtual bool SetSetting(const std::wstring& key, const std::variant<bool, int, double, std::wstring>& val) = 0;
        virtual std::wstring GetPluginDataDir() = 0;
        virtual void ShowNotification(const std::wstring& title, const std::wstring& body) = 0;
    };

    class IPlugin {
    public:
        virtual ~IPlugin() = default;
        virtual const std::wstring& GetID() const = 0;
        virtual const std::wstring& GetName() const = 0;
        virtual const std::wstring& GetDescription() const = 0;
        virtual const std::wstring& GetVersion() const = 0;
        virtual const std::wstring& GetAuthor() const = 0;
        virtual std::vector<SettingDefinition> GetSettings() const = 0;
        virtual bool Start(PluginAPI* api) = 0;
        virtual void Stop() = 0;
        virtual void OnEvent(PluginEvent& event) {}
        virtual PluginStatus GetStatus() const = 0;
    };

    class BetterMessagePlugin : public IPlugin {
        std::wstring id_ = L"better_messages";
        std::wstring name_ = L"Better Messages";
        std::wstring desc_ = L"Enhances message display with timestamps, formatting, and more";
        std::wstring version_ = L"1.4.2";
        std::wstring author_ = L"Tweakify Team";
        PluginStatus status_ = PluginStatus::Disabled;
        PluginAPI* api_ = nullptr;

    public:
        const std::wstring& GetID() const override { return id_; }
        const std::wstring& GetName() const override { return name_; }
        const std::wstring& GetDescription() const override { return desc_; }
        const std::wstring& GetVersion() const override { return version_; }
        const std::wstring& GetAuthor() const override { return author_; }
        PluginStatus GetStatus() const override { return status_; }

        std::vector<SettingDefinition> GetSettings() const override {
            return {
                { L"show_timestamps", L"Show Timestamps", L"Display message timestamps", SettingType::Toggle, true, {}, {}, {} },
                { L"timestamp_format", L"Timestamp Format", L"Format for timestamps", SettingType::Dropdown, std::wstring(L"relative"),
                  {}, {}, { {L"relative", L"Relative (2 min ago)"}, {L"24h", L"24-Hour"}, {L"12h", L"12-Hour"} } },
                { L"compact_mode", L"Compact Mode", L"Reduce message spacing", SettingType::Toggle, false, {}, {}, {} },
                { L"message_history", L"Message History", L"Characters of history to keep", SettingType::Slider, 5000.0, 1000.0, 50000.0, {} }
            };
        }

        bool Start(PluginAPI* api) override {
            api_ = api;
            status_ = PluginStatus::Loading;
            api_->RegisterEventHandler(EventType::MessageReceive, [this](PluginEvent& e) { OnEvent(e); });
            status_ = PluginStatus::Active;
            api_->Log(L"BetterMessages plugin started");
            return true;
        }

        void Stop() override {
            if (api_) api_->UnregisterEventHandler(EventType::MessageReceive);
            status_ = PluginStatus::Disabled;
        }

        void OnEvent(PluginEvent& event) override {
            if (event.type != EventType::MessageReceive) return;
        }
    };

    class VoiceEnhancerPlugin : public IPlugin {
        std::wstring id_ = L"voice_enhancer";
        std::wstring name_ = L"Voice Enhancer";
        std::wstring desc_ = L"Adds push-to-talk indicator, voice activity display, and audio quality settings";
        std::wstring version_ = L"2.1.0";
        std::wstring author_ = L"Tweakify Team";
        PluginStatus status_ = PluginStatus::Disabled;
        PluginAPI* api_ = nullptr;

    public:
        const std::wstring& GetID() const override { return id_; }
        const std::wstring& GetName() const override { return name_; }
        const std::wstring& GetDescription() const override { return desc_; }
        const std::wstring& GetVersion() const override { return version_; }
        const std::wstring& GetAuthor() const override { return author_; }
        PluginStatus GetStatus() const override { return status_; }

        std::vector<SettingDefinition> GetSettings() const override {
            return {
                { L"noise_suppression", L"Noise Suppression", L"Reduce background noise", SettingType::Toggle, true, {}, {}, {} },
                { L"echo_cancellation", L"Echo Cancellation", L"Remove echo from voice", SettingType::Toggle, true, {}, {}, {} },
                { L"auto_gain", L"Auto Gain Control", L"Automatically adjust microphone gain", SettingType::Toggle, false, {}, {}, {} },
                { L"bitrate", L"Voice Bitrate", L"Audio bitrate in kbps", SettingType::Slider, 64.0, 8.0, 128.0, {} },
                { L"show_ptt_indicator", L"Show PTT Indicator", L"Show push-to-talk indicator", SettingType::Toggle, true, {}, {}, {} }
            };
        }

        bool Start(PluginAPI* api) override {
            api_ = api;
            status_ = PluginStatus::Active;
            return true;
        }

        void Stop() override { status_ = PluginStatus::Disabled; }
    };

    class QuickReplyPlugin : public IPlugin {
        std::wstring id_ = L"quick_reply";
        std::wstring name_ = L"Quick Reply";
        std::wstring desc_ = L"Reply to messages quickly with keyboard shortcuts";
        std::wstring version_ = L"1.0.5";
        std::wstring author_ = L"Tweakify Team";
        PluginStatus status_ = PluginStatus::Disabled;
        PluginAPI* api_ = nullptr;

    public:
        const std::wstring& GetID() const override { return id_; }
        const std::wstring& GetName() const override { return name_; }
        const std::wstring& GetDescription() const override { return desc_; }
        const std::wstring& GetVersion() const override { return version_; }
        const std::wstring& GetAuthor() const override { return author_; }
        PluginStatus GetStatus() const override { return status_; }
        std::vector<SettingDefinition> GetSettings() const override {
            return {
                { L"shortcut", L"Reply Shortcut", L"Keybind to trigger quick reply", SettingType::Keybind, std::wstring(L"R"), {}, {}, {} },
                { L"ping_on_reply", L"Ping on Reply", L"Mention user when replying", SettingType::Toggle, true, {}, {}, {} }
            };
        }
        bool Start(PluginAPI* api) override { api_ = api; status_ = PluginStatus::Active; return true; }
        void Stop() override { status_ = PluginStatus::Disabled; }
    };

    class PluginLoader {
        std::vector<std::unique_ptr<IPlugin>> plugins_;
        std::map<std::wstring, PluginStatus> statusMap_;
        std::map<std::wstring, bool> enabledMap_;
        std::wstring pluginsDir_;
        std::mutex mutex_;

        class PluginAPIImpl : public PluginAPI {
            std::wstring pluginId_;
            std::wstring dataDir_;
            std::map<EventType, EventHandler> handlers_;

        public:
            PluginAPIImpl(const std::wstring& id, const std::wstring& dataDir)
                : pluginId_(id), dataDir_(dataDir + L"\\" + id) {
                std::filesystem::create_directories(dataDir_);
            }

            void Log(const std::wstring& msg) override {
                OutputDebugStringW((L"[Tweakify/" + pluginId_ + L"] " + msg + L"\n").c_str());
            }

            void RegisterEventHandler(EventType type, EventHandler handler) override {
                handlers_[type] = std::move(handler);
            }

            void UnregisterEventHandler(EventType type) override {
                handlers_.erase(type);
            }

            bool GetSetting(const std::wstring&, std::variant<bool, int, double, std::wstring>&) override {
                return false;
            }

            bool SetSetting(const std::wstring&, const std::variant<bool, int, double, std::wstring>&) override {
                return false;
            }

            std::wstring GetPluginDataDir() override { return dataDir_; }

            void ShowNotification(const std::wstring& title, const std::wstring& body) override {
                OutputDebugStringW((L"[NOTIFY] " + title + L": " + body).c_str());
            }
        };

        std::map<std::wstring, std::unique_ptr<PluginAPIImpl>> apiInstances_;

    public:
        explicit PluginLoader(const std::wstring& dir) : pluginsDir_(dir) {
            std::filesystem::create_directories(dir);
        }

        void RegisterBuiltinPlugins() {
            RegisterPlugin(std::make_unique<BetterMessagePlugin>());
            RegisterPlugin(std::make_unique<VoiceEnhancerPlugin>());
            RegisterPlugin(std::make_unique<QuickReplyPlugin>());
        }

        void RegisterPlugin(std::unique_ptr<IPlugin> plugin) {
            std::lock_guard<std::mutex> lock(mutex_);
            std::wstring id = plugin->GetID();
            statusMap_[id] = PluginStatus::Disabled;
            enabledMap_[id] = false;
            plugins_.push_back(std::move(plugin));
        }

        bool EnablePlugin(const std::wstring& id) {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto& plugin : plugins_) {
                if (plugin->GetID() == id) {
                    auto apiImpl = std::make_unique<PluginAPIImpl>(id, pluginsDir_);
                    bool ok = plugin->Start(apiImpl.get());
                    if (ok) {
                        apiInstances_[id] = std::move(apiImpl);
                        enabledMap_[id] = true;
                        statusMap_[id] = PluginStatus::Active;
                    }
                    return ok;
                }
            }
            return false;
        }

        bool DisablePlugin(const std::wstring& id) {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto& plugin : plugins_) {
                if (plugin->GetID() == id) {
                    plugin->Stop();
                    apiInstances_.erase(id);
                    enabledMap_[id] = false;
                    statusMap_[id] = PluginStatus::Disabled;
                    return true;
                }
            }
            return false;
        }

        std::vector<IPlugin*> GetPlugins() {
            std::vector<IPlugin*> result;
            for (auto& p : plugins_) result.push_back(p.get());
            return result;
        }

        void EnableAll() {
            for (auto& p : plugins_) EnablePlugin(p->GetID());
        }

        void DisableAll() {
            for (auto& p : plugins_) DisablePlugin(p->GetID());
        }
    };

}
}
}
