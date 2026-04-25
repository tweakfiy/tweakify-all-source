using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Threading.Tasks;

namespace Tweakify.Cordify.Themes
{
    public enum ThemeCategory { Dark, Light, Colorful, Minimal, Seasonal, Custom }

    public record ThemeColor(string Name, string CssVariable, string Value);

    public class ThemeDefinition
    {
        public string Id { get; set; } = "";
        public string Name { get; set; } = "";
        public string Author { get; set; } = "";
        public string Description { get; set; } = "";
        public string Version { get; set; } = "1.0.0";
        public ThemeCategory Category { get; set; }
        public List<ThemeColor> Colors { get; set; } = new();
        public string CustomCSS { get; set; } = "";
        public string ThumbnailUrl { get; set; } = "";
        public List<string> Tags { get; set; } = new();
        public bool IsBuiltin { get; set; }
        public DateTime CreatedAt { get; set; } = DateTime.UtcNow;
    }

    public static class BuiltinThemeLibrary
    {
        public static IReadOnlyList<ThemeDefinition> GetAll() => new List<ThemeDefinition>
        {
            new()
            {
                Id = "midnight_carbon",
                Name = "Midnight Carbon",
                Author = "Tweakify",
                Description = "Deep dark theme with carbon tones and blue accents",
                Category = ThemeCategory.Dark,
                IsBuiltin = true,
                Tags = new() { "dark", "minimal", "carbon" },
                Colors = new()
                {
                    new("Background", "--background-primary", "#161b22"),
                    new("Secondary BG", "--background-secondary", "#0d1117"),
                    new("Tertiary BG", "--background-tertiary", "#21262d"),
                    new("Accent", "--brand-experiment", "#1f6feb"),
                    new("Text Primary", "--text-normal", "#e6edf3"),
                    new("Text Muted", "--text-muted", "#8b949e"),
                    new("Channels BG", "--background-secondary-alt", "#0d1117"),
                    new("Header BG", "--channeltextarea-background", "#1c2128"),
                    new("Input BG", "--background-floating", "#21262d"),
                    new("Scrollbar", "--scrollbar-thin-thumb", "#484f58")
                },
                CustomCSS = @"
.theme-dark { --tweakify-active: 1; }
.sidebar-region { border-right: 1px solid #30363d; }
.chat-container { background: linear-gradient(180deg, #0d1117 0%, #161b22 100%); }
.message-2qnXI6:hover { background-color: rgba(31, 111, 235, 0.05); }
.scrollbar-2oUoGE::-webkit-scrollbar-thumb { border-radius: 4px; }"
            },
            new()
            {
                Id = "sakura_bloom",
                Name = "Sakura Bloom",
                Author = "Tweakify",
                Description = "Soft pink theme inspired by cherry blossoms",
                Category = ThemeCategory.Colorful,
                IsBuiltin = true,
                Tags = new() { "pink", "sakura", "soft", "cute" },
                Colors = new()
                {
                    new("Background", "--background-primary", "#1a0e14"),
                    new("Secondary BG", "--background-secondary", "#120a10"),
                    new("Tertiary BG", "--background-tertiary", "#24131d"),
                    new("Accent", "--brand-experiment", "#ff6b9d"),
                    new("Text Primary", "--text-normal", "#f8d7e8"),
                    new("Text Muted", "--text-muted", "#c4899e"),
                    new("Channels BG", "--background-secondary-alt", "#120a10"),
                    new("Header BG", "--channeltextarea-background", "#1f1019"),
                    new("Input BG", "--background-floating", "#24131d"),
                    new("Scrollbar", "--scrollbar-thin-thumb", "#ff6b9d")
                },
                CustomCSS = @"
.theme-dark { --tweakify-active: 1; }
.sidebar-region { border-right: 1px solid #3d1a2b; }
.button-38aScr.lookFilled-1Gx00P.colorBrand-3pXr91 { background: linear-gradient(135deg, #ff6b9d, #ff8dc7); }
.message-2qnXI6:hover { background-color: rgba(255, 107, 157, 0.05); }"
            },
            new()
            {
                Id = "cyberpunk_2099",
                Name = "Cyberpunk 2099",
                Author = "Tweakify",
                Description = "Neon yellow and black cyberpunk aesthetic",
                Category = ThemeCategory.Dark,
                IsBuiltin = true,
                Tags = new() { "neon", "cyberpunk", "yellow", "dark" },
                Colors = new()
                {
                    new("Background", "--background-primary", "#0a0a0a"),
                    new("Secondary BG", "--background-secondary", "#050505"),
                    new("Tertiary BG", "--background-tertiary", "#111111"),
                    new("Accent", "--brand-experiment", "#f9e900"),
                    new("Text Primary", "--text-normal", "#e8e8e8"),
                    new("Text Muted", "--text-muted", "#888888"),
                    new("Channels BG", "--background-secondary-alt", "#050505"),
                    new("Header BG", "--channeltextarea-background", "#0d0d0d"),
                    new("Input BG", "--background-floating", "#111111"),
                    new("Scrollbar", "--scrollbar-thin-thumb", "#f9e900")
                },
                CustomCSS = @"
@import url('https://fonts.googleapis.com/css2?family=Share+Tech+Mono&display=swap');
.theme-dark { --tweakify-active: 1; font-family: 'Share Tech Mono', monospace; }
.sidebar-region { border-right: 1px solid #f9e900; box-shadow: 2px 0 10px rgba(249,233,0,0.15); }
.button-38aScr.lookFilled-1Gx00P.colorBrand-3pXr91 { background: #f9e900; color: #000; font-weight: bold; }
.username-h_Y3Us { color: #f9e900 !important; }
.message-2qnXI6:hover { background-color: rgba(249, 233, 0, 0.03); border-left: 2px solid #f9e900; }"
            },
            new()
            {
                Id = "material_ocean",
                Name = "Material Ocean",
                Author = "Tweakify",
                Description = "Clean material design theme with deep ocean blues",
                Category = ThemeCategory.Dark,
                IsBuiltin = true,
                Tags = new() { "material", "ocean", "blue", "clean" },
                Colors = new()
                {
                    new("Background", "--background-primary", "#0f111a"),
                    new("Secondary BG", "--background-secondary", "#090b10"),
                    new("Tertiary BG", "--background-tertiary", "#1a1c25"),
                    new("Accent", "--brand-experiment", "#82aaff"),
                    new("Text Primary", "--text-normal", "#a6accd"),
                    new("Text Muted", "--text-muted", "#4b526d"),
                    new("Channels BG", "--background-secondary-alt", "#090b10"),
                    new("Header BG", "--channeltextarea-background", "#1a1c25"),
                    new("Input BG", "--background-floating", "#1a1c25"),
                    new("Scrollbar", "--scrollbar-thin-thumb", "#464b5d")
                }
            }
        };
    }

    public class CSSBuilder
    {
        private readonly StringBuilder _sb = new();

        public CSSBuilder AddComment(string comment)
        {
            _sb.AppendLine($"/* {comment} */");
            return this;
        }

        public CSSBuilder AddVariables(IEnumerable<ThemeColor> colors, string selector = ":root")
        {
            _sb.AppendLine($"{selector} {{");
            foreach (var c in colors)
                _sb.AppendLine($"  {c.CssVariable}: {c.Value};");
            _sb.AppendLine("}");
            return this;
        }

        public CSSBuilder AddRaw(string css)
        {
            _sb.AppendLine(css);
            return this;
        }

        public string Build() => _sb.ToString();
    }

    public class ThemeInstaller
    {
        private readonly string _discordPath;
        private readonly string _themesDirectory;

        public ThemeInstaller(string discordPath)
        {
            _discordPath = discordPath;
            _themesDirectory = Path.Combine(discordPath, "tweakify_themes");
            Directory.CreateDirectory(_themesDirectory);
        }

        public async Task<bool> InstallThemeAsync(ThemeDefinition theme)
        {
            var css = new CSSBuilder()
                .AddComment($"Tweakify Theme: {theme.Name} by {theme.Author}")
                .AddComment($"Version {theme.Version} | Category: {theme.Category}")
                .AddVariables(theme.Colors, ".theme-dark, .theme-light")
                .AddRaw(theme.CustomCSS)
                .Build();

            string filePath = Path.Combine(_themesDirectory, $"{theme.Id}.css");
            await File.WriteAllTextAsync(filePath, css);
            return true;
        }

        public async Task InstallAllBuiltinsAsync()
        {
            foreach (var theme in BuiltinThemeLibrary.GetAll())
                await InstallThemeAsync(theme);
        }

        public bool ApplyTheme(string themeId)
        {
            string cssPath = Path.Combine(_themesDirectory, $"{themeId}.css");
            if (!File.Exists(cssPath)) return false;

            string injectTarget = Path.Combine(_discordPath, "modules", "discord_desktop_core-1", "discord_desktop_core", "index.js");
            if (!File.Exists(injectTarget)) return false;

            string cssContent = File.ReadAllText(cssPath);
            string escaped = cssContent.Replace("`", "\\`").Replace("$", "\\$");
            string injection = $"\n(()=>{{const s=document.createElement('style');s.id='tweakify-theme-{themeId}';s.textContent=`{escaped}`;document.head.appendChild(s);}})();\n";

            string existing = File.ReadAllText(injectTarget);
            if (!existing.Contains($"tweakify-theme-{themeId}"))
            {
                File.AppendAllText(injectTarget, injection);
            }
            return true;
        }

        public List<string> GetInstalledThemes()
        {
            return Directory.GetFiles(_themesDirectory, "*.css")
                .Select(f => Path.GetFileNameWithoutExtension(f))
                .ToList();
        }
    }

    public class ThemeManager
    {
        private readonly string _discordPath;
        private readonly ThemeInstaller _installer;
        private string _activeThemeId = "";

        public ThemeManager(string discordPath)
        {
            _discordPath = discordPath;
            _installer = new ThemeInstaller(discordPath);
        }

        public async Task InitializeAsync()
        {
            await _installer.InstallAllBuiltinsAsync();
        }

        public bool ApplyTheme(string themeId)
        {
            bool ok = _installer.ApplyTheme(themeId);
            if (ok) _activeThemeId = themeId;
            return ok;
        }

        public List<ThemeDefinition> GetAvailableThemes()
            => BuiltinThemeLibrary.GetAll().ToList();

        public string ActiveThemeId => _activeThemeId;
    }
}
