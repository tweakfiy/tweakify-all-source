<img width="1120" height="210" alt="Tweakfiy Banner" src="https://github.com/user-attachments/assets/c8fa0cc6-1977-49cc-9e29-8ead58ce835e" />

# tweakfiy · Tweaks & Customization Lab

**Welcome to the official source repository of [Tweakfiy.com](https://tweakfiy.com/)** — your ultimate destination for high-quality tweaks, mods, scripts, and performance enhancements.

---

## 🎯 What does Tweakfiy specialize in?

We create and provide exclusive tweaks for:

- 💻 **PCTweaks (Windows / Performance)** — Gaming optimizer, debloat engine, registry optimizer, power & network manager, system monitor, and startup manager.
- 🎵 **Spictify / Modified Spotify** — Remove ads, enable unlimited skips, unlock premium features, customize UI, and built-in lyrics engine.
- 🎮 **Cordify / Modified Discord** — Asar patcher, plugin loader, theme manager, voice processor, and Discord RPC engine.
- 🎙️ **Micify (Windows) / Modified Audio Cleaner** — Core filter engine, parametric EQ, mic presets, and device manager for optimal audio input.

---

## 🧩 About Tweakfiy

Tweakfiy is a tech platform dedicated to:

- Tweaks & mods for apps and systems
- Performance optimization scripts
- UI/UX enhancements
- Open-source customization tools

Our mission: *"Small changes, big impact."*

---

## 📍 Headquarters

`High Tech Campus, Eindhoven, Netherlands — Tweakfiy HQ`

---

## 🚀 Repository Structure

```
tweakify/
├── Spictify/                  # Modified Spotify client
│   ├── core/                  # SpictifyCore engine (C++)
│   ├── patches/               # Ad removal & premium unlock (C++)
│   ├── themes/                # Built-in theme engine (C++)
│   ├── lyrics/                # LRC lyrics engine (C++)
│   ├── installer/             # Windows installer (C#)
│   ├── updater/               # Auto-update manager (C#)
│   ├── config/                # JSON configuration
│   └── CMakeLists.txt
│
├── Cordify/                   # Modified Discord client
│   ├── patcher/               # Asar patcher (C++)
│   ├── plugins/               # Plugin loader & built-ins (C++)
│   ├── themes/                # Theme manager (C#)
│   ├── voice/                 # Voice processor (C++)
│   ├── rpc/                   # Discord RPC engine (C++)
│   └── config/                # JSON configuration
│
├── Micify/                    # Microphone audio enhancer
│   ├── filters/               # Core filter engine (C++)
│   ├── eq/                    # Parametric EQ (C++)
│   ├── presets/               # Mic presets (C++)
│   ├── devices/               # Device manager (C#)
│   └── config/                # JSON configuration
│
├── PCTweaks/                  # Windows performance optimizer
│   ├── gaming/                # Gaming optimizer (C++)
│   ├── debloat/               # Debloat engine (C#)
│   ├── registry/              # Registry optimizer (C++)
│   ├── power/                 # Power manager (C++)
│   ├── network/               # Network tweaker (C++)
│   ├── monitor/               # System monitor (C++)
│   ├── startup/               # Startup manager (C#)
│   └── config/                # JSON configuration
│
├── shared/
│   ├── utils/                 # TweakifyUtils.hpp, Logger.hpp
│   └── ipc/                   # IPCChannel.hpp
│
└── CMakeLists.txt             # Root build file
```

---

## 🔧 Components

| Component | Language | Description |
|-----------|----------|-------------|
| 🎵 Spictify  | C++ / C# | Spotify patcher, themes, lyrics |
| 🎮 Cordify   | C++ / C# | Discord patcher, voice, RPC |
| 🎙️ Micify    | C++ / C# | Mic processing, EQ, presets |
| 💻 PCTweaks  | C++ / C# | Gaming, registry, network, power |

---

## ⚙️ Build Requirements

- CMake 3.20+
- MSVC 2022 or Clang 15+ (Windows)
- .NET 8 SDK (for C# components)
- Windows 10/11 SDK

## 🛠️ Build

```bash
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Tweakify_All
```

---

## 🔗 Connect with us

- 🌐 Website: [https://tweakfiy.com/](https://tweakfiy.com/)
- 📧 Support: [support@tweakfiy.com](mailto:support@tweakfiy.com)

---

## 📌 Note

This repository is the **official source hub** for [Tweakfiy.com](https://tweakfiy.com/). All tweaks shared here are for educational and customization purposes.

> 🛠️ Tweak everything. Tweakfiy.
