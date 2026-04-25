#include "../filters/AudioFilterEngine.cpp"
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <fstream>
#include <sstream>
#include <filesystem>

namespace Tweakify {
namespace Micify {
namespace Presets {

    struct PresetMetadata {
        std::wstring id;
        std::wstring name;
        std::wstring description;
        std::wstring category;
        std::wstring iconName;
        bool isBuiltin;
        int qualityRating;
        std::vector<std::wstring> useCases;
    };

    struct MicPreset {
        PresetMetadata metadata;
        FilterConfig config;
    };

    class BuiltinPresets {
    public:
        static std::vector<MicPreset> GetAll() {
            std::vector<MicPreset> presets;

            {
                MicPreset gaming;
                gaming.metadata = { L"gaming", L"Gaming Voice", L"Optimized for gaming sessions: clear voice, reduced background noise from keyboard/mouse clicks and fan noise",
                    L"Gaming", L"gamepad", true, 9, {L"FPS Games", L"Streaming", L"Discord Voice Chat"} };
                gaming.config.enableHighPassFilter = true;
                gaming.config.highPassCutoffHz = 120.0f;
                gaming.config.noiseReductionAmount = 0.9f;
                gaming.config.enableCompressor = true;
                gaming.config.compressorRatio = 3.5f;
                gaming.config.compressorThreshold = -18.0f;
                gaming.config.compressorAttack = 3.0f;
                gaming.config.compressorRelease = 80.0f;
                gaming.config.enableAGC = true;
                gaming.config.agcTargetLevel = -16.0f;
                gaming.config.enableLimiter = true;
                gaming.config.limiterCeiling = -1.0f;
                presets.push_back(gaming);
            }

            {
                MicPreset podcast;
                podcast.metadata = { L"podcast", L"Podcast Studio", L"Broadcast-quality voice processing for podcasts and recordings",
                    L"Studio", L"mic", true, 10, {L"Podcasting", L"Voice Recording", L"YouTube Videos", L"Twitch Streaming"} };
                podcast.config.enableHighPassFilter = true;
                podcast.config.highPassCutoffHz = 80.0f;
                podcast.config.enableLowPassFilter = true;
                podcast.config.lowPassCutoffHz = 12000.0f;
                podcast.config.noiseReductionAmount = 0.75f;
                podcast.config.enableCompressor = true;
                podcast.config.compressorRatio = 2.5f;
                podcast.config.compressorThreshold = -24.0f;
                podcast.config.compressorAttack = 10.0f;
                podcast.config.compressorRelease = 200.0f;
                podcast.config.enableAGC = true;
                podcast.config.agcTargetLevel = -18.0f;
                podcast.config.gainDb = 3.0f;
                podcast.config.enableLimiter = true;
                podcast.config.limiterCeiling = -0.3f;
                presets.push_back(podcast);
            }

            {
                MicPreset meeting;
                meeting.metadata = { L"meeting", L"Business Meeting", L"Professional voice clarity for online meetings and calls",
                    L"Business", L"briefcase", true, 8, {L"Zoom", L"Teams", L"Google Meet", L"Business Calls"} };
                meeting.config.enableHighPassFilter = true;
                meeting.config.highPassCutoffHz = 100.0f;
                meeting.config.noiseReductionAmount = 0.95f;
                meeting.config.echoReductionAmount = 0.8f;
                meeting.config.enableCompressor = true;
                meeting.config.compressorRatio = 5.0f;
                meeting.config.compressorThreshold = -20.0f;
                meeting.config.compressorAttack = 5.0f;
                meeting.config.compressorRelease = 100.0f;
                meeting.config.enableAGC = true;
                meeting.config.agcTargetLevel = -20.0f;
                meeting.config.enableLimiter = true;
                meeting.config.limiterCeiling = -1.5f;
                presets.push_back(meeting);
            }

            {
                MicPreset streaming;
                streaming.metadata = { L"streaming", L"Live Streaming", L"Optimized for content creation with loud environments and varying distances from mic",
                    L"Streaming", L"broadcast", true, 9, {L"Twitch", L"YouTube Live", L"Kick", L"Content Creation"} };
                streaming.config.enableHighPassFilter = true;
                streaming.config.highPassCutoffHz = 90.0f;
                streaming.config.noiseReductionAmount = 0.88f;
                streaming.config.enableCompressor = true;
                streaming.config.compressorRatio = 4.0f;
                streaming.config.compressorThreshold = -16.0f;
                streaming.config.compressorAttack = 2.0f;
                streaming.config.compressorRelease = 60.0f;
                streaming.config.enableAGC = true;
                streaming.config.agcTargetLevel = -14.0f;
                streaming.config.agcMaxGain = 25.0f;
                streaming.config.enableLimiter = true;
                streaming.config.limiterCeiling = -0.5f;
                presets.push_back(streaming);
            }

            {
                MicPreset raw;
                raw.metadata = { L"raw", L"Raw Input", L"No processing, direct microphone input",
                    L"Advanced", L"sliders", true, 5, {L"Recording Engineers", L"Testing", L"Reference"} };
                raw.config.enableHighPassFilter = false;
                raw.config.enableLowPassFilter = false;
                raw.config.noiseReductionAmount = 0.0f;
                raw.config.echoReductionAmount = 0.0f;
                raw.config.enableCompressor = false;
                raw.config.enableAGC = false;
                raw.config.enableLimiter = false;
                raw.config.gainDb = 0.0f;
                presets.push_back(raw);
            }

            return presets;
        }

        static MicPreset* FindById(std::vector<MicPreset>& presets, const std::wstring& id) {
            for (auto& p : presets) {
                if (p.metadata.id == id) return &p;
            }
            return nullptr;
        }
    };

    class PresetStorage {
        std::wstring storageDir_;

    public:
        explicit PresetStorage(const std::wstring& dir) : storageDir_(dir) {
            std::filesystem::create_directories(dir);
        }

        bool SavePreset(const MicPreset& preset) {
            std::wstring path = storageDir_ + L"\\" + preset.metadata.id + L".preset";
            std::wofstream out(path);
            if (!out.is_open()) return false;
            out << L"id=" << preset.metadata.id << L"\n";
            out << L"name=" << preset.metadata.name << L"\n";
            out << L"description=" << preset.metadata.description << L"\n";
            out << L"category=" << preset.metadata.category << L"\n";
            out << L"hpf_enabled=" << preset.config.enableHighPassFilter << L"\n";
            out << L"hpf_cutoff=" << preset.config.highPassCutoffHz << L"\n";
            out << L"noise_amount=" << preset.config.noiseReductionAmount << L"\n";
            out << L"echo_amount=" << preset.config.echoReductionAmount << L"\n";
            out << L"compressor_enabled=" << preset.config.enableCompressor << L"\n";
            out << L"compressor_ratio=" << preset.config.compressorRatio << L"\n";
            out << L"compressor_threshold=" << preset.config.compressorThreshold << L"\n";
            out << L"agc_enabled=" << preset.config.enableAGC << L"\n";
            out << L"agc_target=" << preset.config.agcTargetLevel << L"\n";
            out << L"gain_db=" << preset.config.gainDb << L"\n";
            out << L"limiter_enabled=" << preset.config.enableLimiter << L"\n";
            out << L"limiter_ceiling=" << preset.config.limiterCeiling << L"\n";
            return true;
        }

        std::vector<std::wstring> ListSaved() {
            std::vector<std::wstring> ids;
            for (auto& e : std::filesystem::directory_iterator(storageDir_)) {
                if (e.path().extension() == L".preset") {
                    ids.push_back(e.path().stem().wstring());
                }
            }
            return ids;
        }
    };

    class PresetManager {
        std::vector<MicPreset> builtins_;
        std::vector<MicPreset> custom_;
        std::unique_ptr<PresetStorage> storage_;
        std::wstring activePresetId_;
        AudioFilterEngine* engine_;

    public:
        PresetManager(AudioFilterEngine* engine, const std::wstring& storageDir)
            : engine_(engine)
            , storage_(std::make_unique<PresetStorage>(storageDir)) {
            builtins_ = BuiltinPresets::GetAll();
        }

        bool ApplyPreset(const std::wstring& id) {
            for (auto& p : builtins_) {
                if (p.metadata.id == id) {
                    engine_->UpdateConfig(p.config);
                    activePresetId_ = id;
                    return true;
                }
            }
            return false;
        }

        bool SaveCustomPreset(const MicPreset& preset) {
            custom_.push_back(preset);
            return storage_->SavePreset(preset);
        }

        std::vector<MicPreset> GetAllPresets() {
            std::vector<MicPreset> all = builtins_;
            all.insert(all.end(), custom_.begin(), custom_.end());
            return all;
        }

        const std::wstring& GetActivePresetId() const { return activePresetId_; }
    };

}
}
}
