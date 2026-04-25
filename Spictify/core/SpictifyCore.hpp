#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <map>
#include <atomic>

namespace Spictify {
namespace Core {

    enum class PatchStatus { NotApplied, Applied, Failed, Pending };
    enum class AudioQuality { Low = 96, Normal = 160, High = 256, VeryHigh = 320 };
    enum class ThemeMode { Light, Dark, System, Custom };

    struct SpictifyConfig;
    struct PatchEntry;
    class SpictifyEngine;
    class AdRemover;
    class SkipUnlocker;
    class AudioQualityBooster;
    class ProcessScanner;
    class FileBackupManager;
    class BinaryPatcher;

    using PatchCallback = std::function<void(const std::wstring&, PatchStatus)>;
    using ProgressCallback = std::function<void(int, int, const std::wstring&)>;

    struct VersionInfo {
        int major;
        int minor;
        int patch;
        std::wstring build;
        std::wstring channel;
        std::wstring ToWString() const;
    };

    struct ThemeDefinition {
        std::wstring name;
        std::wstring author;
        ThemeMode mode;
        std::map<std::wstring, std::wstring> colorMap;
        std::wstring customCSS;
        std::wstring previewUrl;
    };

    struct EqualizerProfile {
        std::wstring name;
        std::vector<float> bands;
        float preamp;
        bool enabled;
    };

    class ISpictifyModule {
    public:
        virtual ~ISpictifyModule() = default;
        virtual bool Initialize(const std::wstring& spotifyPath) = 0;
        virtual bool Apply() = 0;
        virtual bool Revert() = 0;
        virtual std::wstring GetName() const = 0;
        virtual std::wstring GetVersion() const = 0;
        virtual bool IsApplied() const = 0;
    };

    class SpictifyEngine {
        struct Impl;
        std::unique_ptr<Impl> impl_;
    public:
        SpictifyEngine();
        ~SpictifyEngine();
        bool Initialize();
        bool DetectSpotify();
        bool ApplyAllPatches();
        bool RevertAllPatches();
        bool ApplyModule(const std::wstring& moduleName);
        bool RevertModule(const std::wstring& moduleName);
        void SetPatchCallback(PatchCallback cb);
        void SetProgressCallback(ProgressCallback cb);
        SpictifyConfig& GetConfig();
        std::vector<VersionInfo> GetSupportedVersions() const;
        bool IsSpotifyRunning() const;
        bool RestartSpotify();
    };

}
}
