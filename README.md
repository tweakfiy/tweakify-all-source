# Tweakify — Source Repository

**Tweaks & Customization Lab**  
Website: [https://tweakify.com](https://tweakify.com)  
Support: support@tweakify.com  
HQ: High Tech Campus, Eindhoven, Netherlands

---

## Repository Structure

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

## Build Requirements

- CMake 3.20+
- MSVC 2022 or Clang 15+ (Windows)
- .NET 8 SDK (for C# components)
- Windows 10/11 SDK

## Build

```bash
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Tweakify_All
```

---

## Components

| Component | Language | Description |
|-----------|----------|-------------|
| Spictify  | C++ / C# | Spotify patcher, themes, lyrics |
| Cordify   | C++ / C# | Discord patcher, voice, RPC |
| Micify    | C++ / C# | Mic processing, EQ, presets |
| PCTweaks  | C++ / C# | Gaming, registry, network, power |

---

*"Small changes, big impact."* — Tweakify
