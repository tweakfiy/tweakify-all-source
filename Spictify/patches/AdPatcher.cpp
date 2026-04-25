#include "../core/SpictifyCore.hpp"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <regex>
#include <filesystem>
#include <winhttp.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <chrono>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <functional>
#include <memory>
#include <algorithm>
#include <iterator>

#pragma comment(lib, "winhttp.lib")

namespace Spictify {
namespace Patches {

    struct AdPattern {
        std::wstring name;
        std::wregex pattern;
        std::wstring replacement;
        bool isCritical;
        std::wstring targetFile;
    };

    struct NetworkRule {
        std::wstring host;
        std::wstring path;
        int action;
        std::wstring redirectTo;
    };

    class DnsBlocker {
        std::vector<std::wstring> blockedHosts_;
        std::wstring hostsFilePath_;
        static constexpr wchar_t TWEAKIFY_MARKER[] = L"# Tweakify Spictify Block";

    public:
        DnsBlocker() : hostsFilePath_(L"C:\\Windows\\System32\\drivers\\etc\\hosts") {
            blockedHosts_ = {
                L"pubads.g.doubleclick.net",
                L"securepubads.g.doubleclick.net",
                L"www.googletagservices.com",
                L"pagead2.googlesyndication.com",
                L"spclient.wg.spotify.com",
                L"audio-fa.spotifycdn.com",
                L"heads4-t1.spotify.com",
                L"heads4-t2.spotify.com",
                L"heads4-t3.spotify.com",
                L"crashdump.spotify.com",
                L"ads-fa.spotify.com",
                L"log.spotify.com",
                L"analytics.spotify.com"
            };
        }

        bool Apply() {
            std::wifstream check(hostsFilePath_);
            std::wstringstream buf;
            buf << check.rdbuf();
            std::wstring content = buf.str();
            check.close();
            if (content.find(TWEAKIFY_MARKER) != std::wstring::npos) {
                return true;
            }
            std::wofstream hosts(hostsFilePath_, std::ios::app);
            if (!hosts.is_open()) return false;
            hosts << L"\n" << TWEAKIFY_MARKER << L"\n";
            for (const auto& host : blockedHosts_) {
                hosts << L"0.0.0.0 " << host << L"\n";
            }
            return true;
        }

        bool Revert() {
            std::wifstream in(hostsFilePath_);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring content = buf.str();
            in.close();
            size_t markerPos = content.find(TWEAKIFY_MARKER);
            if (markerPos == std::wstring::npos) return true;
            content = content.substr(0, markerPos);
            std::wofstream out(hostsFilePath_);
            out << content;
            return true;
        }
    };

    class JSAdRemover {
        std::wstring spotifyPath_;

        std::vector<AdPattern> BuildPatterns() {
            return {
                { L"AudioAdBlock",      std::wregex(L"adPlayback\\s*\\("), L"_blocked_adPlayback(", true, L"xpui.js" },
                { L"VideoAdBlock",      std::wregex(L"videoAd\\.show\\("), L"_blocked_videoAd.show(", true, L"xpui.js" },
                { L"SkipLimitRemove",   std::wregex(L"cannotSkip\\s*=\\s*!0"), L"cannotSkip=!1", true, L"xpui.js" },
                { L"AdSlotRemove",      std::wregex(L"adSlot\\.load\\("), L"_blocked_adSlot.load(", false, L"xpui.js" },
                { L"TelemetryBlock",    std::wregex(L"sendEvent\\(.*?\\)"), L"_noop()", false, L"xpui.js" },
                { L"BannerAdCSS",       std::wregex(L"\\.ad-slot\\s*\\{"), L"._ad-slot{display:none!important;._ad-slot{", false, L"xpui.css" },
                { L"SponsoredBlock",    std::wregex(L"sponsored-content"), L"_blocked-content", false, L"xpui.css" },
                { L"InterstitialBlock", std::wregex(L"interstitialAd"), L"_interstitialAd", false, L"xpui.js" }
            };
        }

        bool PatchJSFile(const std::wstring& file, const AdPattern& pattern) {
            std::filesystem::path p(spotifyPath_ + L"\\" + file);
            if (!std::filesystem::exists(p)) return false;
            std::wifstream in(p);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring content = buf.str();
            in.close();
            std::wstring patched = std::regex_replace(content, pattern.pattern, pattern.replacement);
            if (patched == content) return false;
            std::wofstream out(p);
            out << patched;
            return true;
        }

    public:
        explicit JSAdRemover(const std::wstring& path) : spotifyPath_(path) {}

        bool Apply() {
            auto patterns = BuildPatterns();
            bool anyApplied = false;
            for (auto& p : patterns) {
                if (PatchJSFile(p.targetFile, p)) anyApplied = true;
            }
            return anyApplied;
        }
    };

    class CSSAdRemover {
        std::wstring spotifyPath_;

    public:
        explicit CSSAdRemover(const std::wstring& path) : spotifyPath_(path) {}

        bool Apply() {
            std::wstring cssPath = spotifyPath_ + L"\\xpui.css";
            std::wstring injectCSS = LR"(
.ad-slot, .ad-slot * { display: none !important; visibility: hidden !important; }
.advertisement { display: none !important; }
[data-testid*="ad"] { display: none !important; }
[class*="advertisement"] { display: none !important; }
[id*="advertisement"] { display: none !important; }
.sponsored-content { display: none !important; }
.audio-ad-overlay { display: none !important; }
.takeover-ad { display: none !important; }
.homepage-billboard-container { display: none !important; }
.gens-ad-block { display: none !important; }
.upgrade-button-wrapper:not(.your-library) { display: none !important; }
)";
            std::wofstream out(cssPath, std::ios::app);
            if (!out.is_open()) return false;
            out << injectCSS;
            return true;
        }
    };

    class ManifestPatcher {
        std::wstring spotifyPath_;

    public:
        explicit ManifestPatcher(const std::wstring& path) : spotifyPath_(path) {}

        bool DisableAdsManifest() {
            std::wstring manifestPath = spotifyPath_ + L"\\Apps\\xpui\\manifest.json";
            if (!std::filesystem::exists(manifestPath)) return false;
            std::wifstream in(manifestPath);
            std::wstringstream buf;
            buf << in.rdbuf();
            std::wstring content = buf.str();
            in.close();
            std::wregex permPattern(L"\"ads\"\\s*:\\s*true");
            std::wstring patched = std::regex_replace(content, permPattern, L"\"ads\":false");
            std::wofstream out(manifestPath);
            out << patched;
            return true;
        }

        bool PatchFeatureFlags() {
            std::wstring flagsFile = spotifyPath_ + L"\\Apps\\xpui\\feature_flags.js";
            if (!std::filesystem::exists(flagsFile)) return false;
            std::wofstream out(flagsFile, std::ios::app);
            out << L"\nwindow._tweakify_flags = { adsEnabled: false, skipLimit: false, premiumRequired: false };\n";
            return true;
        }
    };

    class AdPatcher {
        std::wstring spotifyPath_;
        std::unique_ptr<DnsBlocker> dnsBlocker_;
        std::unique_ptr<JSAdRemover> jsRemover_;
        std::unique_ptr<CSSAdRemover> cssRemover_;
        std::unique_ptr<ManifestPatcher> manifestPatcher_;

    public:
        explicit AdPatcher(const std::wstring& path)
            : spotifyPath_(path)
            , dnsBlocker_(std::make_unique<DnsBlocker>())
            , jsRemover_(std::make_unique<JSAdRemover>(path))
            , cssRemover_(std::make_unique<CSSAdRemover>(path))
            , manifestPatcher_(std::make_unique<ManifestPatcher>(path)) {}

        bool ApplyAll() {
            bool ok = true;
            ok &= dnsBlocker_->Apply();
            ok &= jsRemover_->Apply();
            ok &= cssRemover_->Apply();
            ok &= manifestPatcher_->DisableAdsManifest();
            ok &= manifestPatcher_->PatchFeatureFlags();
            return ok;
        }

        bool RevertAll() {
            return dnsBlocker_->Revert();
        }
    };

}
}
