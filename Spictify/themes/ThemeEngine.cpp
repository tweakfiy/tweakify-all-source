#include "../core/SpictifyCore.hpp"
#include <windows.h>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <memory>
#include <functional>
#include <algorithm>
#include <nlohmann/json.hpp>

namespace Spictify {
namespace Themes {

    struct ColorToken {
        std::wstring name;
        std::wstring cssVar;
        std::wstring lightValue;
        std::wstring darkValue;
        std::wstring description;
    };

    struct FontConfig {
        std::wstring family;
        std::wstring url;
        int weightRegular;
        int weightBold;
        bool useLigatures;
    };

    struct AnimationConfig {
        bool enableTransitions;
        int transitionDurationMs;
        std::wstring easingFunction;
        bool enableHoverEffects;
        bool enableScrollAnimations;
    };

    class CSSGenerator {
    public:
        static std::wstring GenerateVariables(const std::map<std::wstring, std::wstring>& vars) {
            std::wostringstream css;
            css << L":root {\n";
            for (const auto& [key, val] : vars) {
                css << L"  " << key << L": " << val << L";\n";
            }
            css << L"}\n";
            return css.str();
        }

        static std::wstring GenerateThemeOverrides(const std::wstring& themeName) {
            std::wostringstream css;
            css << L"[data-theme=\"" << themeName << L"\"] {\n";
            css << L"  --spictify-active: 1;\n";
            css << L"}\n";
            return css.str();
        }
    };

    class BuiltinThemes {
    public:
        static std::map<std::wstring, std::map<std::wstring, std::wstring>> GetAll() {
            return {
                { L"CatppuccinMocha", {
                    { L"--spice-main",        L"#1e1e2e" },
                    { L"--spice-sidebar",     L"#181825" },
                    { L"--spice-player",      L"#181825" },
                    { L"--spice-card",        L"#313244" },
                    { L"--spice-shadow",      L"#11111b" },
                    { L"--spice-selected",    L"#585b70" },
                    { L"--spice-text",        L"#cdd6f4" },
                    { L"--spice-subtext",     L"#a6adc8" },
                    { L"--spice-nav",         L"#cba6f7" },
                    { L"--spice-accent",      L"#cba6f7" },
                    { L"--spice-button",      L"#cba6f7" },
                    { L"--spice-button-active", L"#b4befe" },
                    { L"--spice-notification", L"#a6e3a1" },
                    { L"--spice-equalizer",   L"#cba6f7" }
                }},
                { L"Gruvbox", {
                    { L"--spice-main",        L"#282828" },
                    { L"--spice-sidebar",     L"#1d2021" },
                    { L"--spice-player",      L"#1d2021" },
                    { L"--spice-card",        L"#3c3836" },
                    { L"--spice-shadow",      L"#000000" },
                    { L"--spice-text",        L"#ebdbb2" },
                    { L"--spice-subtext",     L"#d5c4a1" },
                    { L"--spice-nav",         L"#fabd2f" },
                    { L"--spice-accent",      L"#fe8019" },
                    { L"--spice-button",      L"#fabd2f" },
                    { L"--spice-button-active", L"#d79921" },
                    { L"--spice-notification", L"#b8bb26" },
                    { L"--spice-equalizer",   L"#fabd2f" }
                }},
                { L"Nord", {
                    { L"--spice-main",        L"#2e3440" },
                    { L"--spice-sidebar",     L"#242933" },
                    { L"--spice-player",      L"#242933" },
                    { L"--spice-card",        L"#3b4252" },
                    { L"--spice-shadow",      L"#191d24" },
                    { L"--spice-text",        L"#eceff4" },
                    { L"--spice-subtext",     L"#d8dee9" },
                    { L"--spice-nav",         L"#88c0d0" },
                    { L"--spice-accent",      L"#81a1c1" },
                    { L"--spice-button",      L"#5e81ac" },
                    { L"--spice-button-active", L"#81a1c1" },
                    { L"--spice-notification", L"#a3be8c" },
                    { L"--spice-equalizer",   L"#88c0d0" }
                }},
                { L"TokyoNight", {
                    { L"--spice-main",        L"#1a1b26" },
                    { L"--spice-sidebar",     L"#16161e" },
                    { L"--spice-player",      L"#16161e" },
                    { L"--spice-card",        L"#24283b" },
                    { L"--spice-shadow",      L"#0d0e17" },
                    { L"--spice-text",        L"#c0caf5" },
                    { L"--spice-subtext",     L"#a9b1d6" },
                    { L"--spice-nav",         L"#7aa2f7" },
                    { L"--spice-accent",      L"#bb9af7" },
                    { L"--spice-button",      L"#7aa2f7" },
                    { L"--spice-button-active", L"#2ac3de" },
                    { L"--spice-notification", L"#9ece6a" },
                    { L"--spice-equalizer",   L"#e0af68" }
                }},
                { L"Dracula", {
                    { L"--spice-main",        L"#282a36" },
                    { L"--spice-sidebar",     L"#21222c" },
                    { L"--spice-player",      L"#21222c" },
                    { L"--spice-card",        L"#44475a" },
                    { L"--spice-shadow",      L"#191a21" },
                    { L"--spice-text",        L"#f8f8f2" },
                    { L"--spice-subtext",     L"#6272a4" },
                    { L"--spice-nav",         L"#bd93f9" },
                    { L"--spice-accent",      L"#ff79c6" },
                    { L"--spice-button",      L"#bd93f9" },
                    { L"--spice-button-active", L"#ff79c6" },
                    { L"--spice-notification", L"#50fa7b" },
                    { L"--spice-equalizer",   L"#ffb86c" }
                }}
            };
        }
    };

    class ThemeInstaller {
        std::wstring spotifyPath_;
        std::wstring themesDir_;

    public:
        explicit ThemeInstaller(const std::wstring& path)
            : spotifyPath_(path)
            , themesDir_(path + L"\\tweakify_themes") {
            std::filesystem::create_directories(themesDir_);
        }

        bool InstallTheme(const std::wstring& name, const std::map<std::wstring, std::wstring>& colors) {
            std::wstring css = CSSGenerator::GenerateVariables(colors);
            css += CSSGenerator::GenerateThemeOverrides(name);
            std::wstring themeFile = themesDir_ + L"\\" + name + L".css";
            std::wofstream out(themeFile);
            out << css;
            return true;
        }

        bool InstallAllBuiltins() {
            auto themes = BuiltinThemes::GetAll();
            bool ok = true;
            for (auto& [name, colors] : themes) {
                ok &= InstallTheme(name, colors);
            }
            return ok;
        }

        bool ApplyTheme(const std::wstring& name) {
            std::wstring themeFile = themesDir_ + L"\\" + name + L".css";
            if (!std::filesystem::exists(themeFile)) return false;
            std::wstring targetCSS = spotifyPath_ + L"\\Apps\\xpui\\xpui.css";
            std::wifstream themeIn(themeFile);
            std::wstringstream themeBuf;
            themeBuf << themeIn.rdbuf();
            std::wofstream target(targetCSS, std::ios::app);
            target << L"\n" << themeBuf.str();
            return true;
        }

        std::vector<std::wstring> ListInstalledThemes() {
            std::vector<std::wstring> themes;
            for (auto& entry : std::filesystem::directory_iterator(themesDir_)) {
                if (entry.path().extension() == L".css") {
                    themes.push_back(entry.path().stem().wstring());
                }
            }
            return themes;
        }
    };

    class ThemeEngine {
        std::wstring spotifyPath_;
        std::unique_ptr<ThemeInstaller> installer_;
        std::wstring activeTheme_;

    public:
        explicit ThemeEngine(const std::wstring& path)
            : spotifyPath_(path)
            , installer_(std::make_unique<ThemeInstaller>(path)) {}

        bool Initialize() { return installer_->InstallAllBuiltins(); }
        bool ApplyTheme(const std::wstring& name) { return installer_->ApplyTheme(name); }
        std::vector<std::wstring> GetAvailableThemes() { return installer_->ListInstalledThemes(); }
        const std::wstring& GetActiveTheme() const { return activeTheme_; }
    };

}
}
