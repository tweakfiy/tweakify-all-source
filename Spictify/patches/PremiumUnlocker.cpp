#include "../core/SpictifyCore.hpp"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <regex>
#include <filesystem>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <memory>
#include <algorithm>
#include <winreg.h>

namespace Spictify {
namespace Patches {

    struct FeatureFlag {
        std::wstring key;
        std::wstring type;
        std::wstring value;
        bool critical;
    };

    class FeatureFlagOverrider {
        std::wstring spotifyPath_;
        std::vector<FeatureFlag> flags_;

    public:
        explicit FeatureFlagOverrider(const std::wstring& path) : spotifyPath_(path) {
            flags_ = {
                { L"feature.audio_quality",         L"string",  L"very_high",  true  },
                { L"feature.skip_limit_enabled",    L"boolean", L"false",      true  },
                { L"feature.ads_enabled",           L"boolean", L"false",      true  },
                { L"feature.lyrics_enabled",        L"boolean", L"true",       false },
                { L"feature.full_screen_enabled",   L"boolean", L"true",       false },
                { L"feature.hifi_enabled",          L"boolean", L"true",       false },
                { L"feature.social_listening",      L"boolean", L"true",       false },
                { L"feature.group_session_enabled", L"boolean", L"true",       false },
                { L"feature.podcast_enabled",       L"boolean", L"true",       false },
                { L"feature.canvas_enabled",        L"boolean", L"true",       false },
                { L"feature.blend_enabled",         L"boolean", L"true",       false },
                { L"feature.nft_enabled",           L"boolean", L"false",      false },
                { L"feature.dj_enabled",            L"boolean", L"true",       false }
            };
        }

        bool InjectFlags() {
            std::wstring xpuiPath = spotifyPath_ + L"\\Apps\\xpui\\xpui.js";
            if (!std::filesystem::exists(xpuiPath)) return false;
            std::wostringstream inject;
            inject << L"\n(function() {\n";
            inject << L"  if (!window.Tweakify) window.Tweakify = {};\n";
            inject << L"  window.Tweakify.features = {\n";
            for (size_t i = 0; i < flags_.size(); ++i) {
                const auto& f = flags_[i];
                inject << L"    \"" << f.key << L"\": ";
                if (f.type == L"boolean") inject << f.value;
                else inject << L"\"" << f.value << L"\"";
                if (i + 1 < flags_.size()) inject << L",";
                inject << L"\n";
            }
            inject << L"  };\n";
            inject << L"  const origGet = Object.getOwnPropertyDescriptor;\n";
            inject << L"  if (window.remoteconfig) { Object.assign(window.remoteconfig, window.Tweakify.features); }\n";
            inject << L"})();\n";
            std::wofstream out(xpuiPath, std::ios::app);
            out << inject.str();
            return true;
        }
    };

    class AccountTierSpoofer {
        std::wstring spotifyPath_;

    public:
        explicit AccountTierSpoofer(const std::wstring& path) : spotifyPath_(path) {}

        bool SpoofPremium() {
            std::wstring xpui = spotifyPath_ + L"\\Apps\\xpui\\xpui.js";
            if (!std::filesystem::exists(xpui)) return false;
            std::wifstream in(xpui);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring js = buf.str();
            in.close();
            std::vector<std::pair<std::wregex, std::wstring>> replacements = {
                { std::wregex(L"\"free\""),   L"\"premium\"" },
                { std::wregex(L"isPremium\\s*:\\s*false"), L"isPremium:true" },
                { std::wregex(L"hasPremium\\s*:\\s*false"), L"hasPremium:true" },
                { std::wregex(L"userType\\s*:\\s*\"free\""), L"userType:\"premium\"" },
                { std::wregex(L"product\\s*:\\s*\"free\""), L"product:\"premium\"" }
            };
            for (auto& [pattern, replacement] : replacements) {
                js = std::regex_replace(js, pattern, replacement);
            }
            std::wofstream out(xpui);
            out << js;
            return true;
        }

        bool UnlockPremiumFeatures() {
            std::wstring prefs = spotifyPath_ + L"\\prefs";
            std::wofstream out(prefs, std::ios::app);
            if (!out.is_open()) return false;
            out << L"\nautopay.enabled=true\n";
            out << L"\naudio.quality=very_high\n";
            out << L"\nui.track_notifications=1\n";
            out << L"\nstorage.size=0\n";
            out << L"\nui.no_ads=true\n";
            return true;
        }
    };

    class SkipController {
        std::wstring spotifyPath_;

    public:
        explicit SkipController(const std::wstring& path) : spotifyPath_(path) {}

        bool RemoveSkipLimit() {
            std::wstring xpui = spotifyPath_ + L"\\Apps\\xpui\\xpui.js";
            if (!std::filesystem::exists(xpui)) return false;
            std::wifstream in(xpui);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring js = buf.str();
            in.close();
            std::vector<std::pair<std::wregex, std::wstring>> patches = {
                { std::wregex(L"e\\.skipsLeft\\s*<=\\s*0"), L"false" },
                { std::wregex(L"cannotSkip\\s*=\\s*!0"), L"cannotSkip=!1" },
                { std::wregex(L"isSkipAllowed\\s*=\\s*!1"), L"isSkipAllowed=!0" },
                { std::wregex(L"skipCount\\s*>=\\s*\\d+"), L"skipCount>=999999" },
                { std::wregex(L"maxSkips\\s*:\\s*\\d+"), L"maxSkips:999999" }
            };
            for (auto& [pat, rep] : patches) {
                js = std::regex_replace(js, pat, rep);
            }
            std::wofstream out(xpui);
            out << js;
            return true;
        }

        bool EnableInstantSkip() {
            std::wstring xpui = spotifyPath_ + L"\\Apps\\xpui\\xpui.js";
            std::wofstream out(xpui, std::ios::app);
            out << L"\nwindow._tweakify_skip_override = true;\n";
            return true;
        }
    };

    class PremiumUnlocker {
        std::wstring spotifyPath_;
        std::unique_ptr<FeatureFlagOverrider> flagOverrider_;
        std::unique_ptr<AccountTierSpoofer> tierSpoofer_;
        std::unique_ptr<SkipController> skipController_;

    public:
        explicit PremiumUnlocker(const std::wstring& path)
            : spotifyPath_(path)
            , flagOverrider_(std::make_unique<FeatureFlagOverrider>(path))
            , tierSpoofer_(std::make_unique<AccountTierSpoofer>(path))
            , skipController_(std::make_unique<SkipController>(path)) {}

        bool ApplyAll() {
            bool ok = true;
            ok &= flagOverrider_->InjectFlags();
            ok &= tierSpoofer_->SpoofPremium();
            ok &= tierSpoofer_->UnlockPremiumFeatures();
            ok &= skipController_->RemoveSkipLimit();
            ok &= skipController_->EnableInstantSkip();
            return ok;
        }
    };

}
}
