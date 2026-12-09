# SkyLyrics for LeviLauncher Android

A port of [belis-skylyrics](https://github.com/arbelonson-source/belis-skylyrics) for LeviLauncher Android using the Preloader SDK.

## Features

- **Synced lyrics** from LRCLIB and NetEase Cloud Music
- **Three layouts**: Arc, Lines, World (3D)
- **Sky backgrounds**: Aurora, Nebula, Synthwave, Eclipse, Moonlight, Galaxy, Comet
- **Animations**: Fade, Rise, Pop, Type, Slide, Word-by-word
- **Mod Menu integration** with full settings
- **HUD buttons**: Toggle, Play/Pause, Next/Prev, Lock View, Library, Settings
- **Per-world config persistence** (SQLite)
- **Media session integration** (Spotify, browser, etc.)
- **View lock** (pin lyrics to view direction)
- **Elytra mode** (lyrics follow when gliding)

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                    libminecraftpe.so                         │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │GameRenderer │  │ClientInstance│  │Font/TextRenderer    │  │
│  └──────┬──────┘  └──────┬──────┘  └──────────┬──────────┘  │
│         │                │                     │             │
│         ▼                ▼                     ▼             │
│  ┌─────────────────────────────────────────────────────┐    │
│  │              Dobby Hooks (C++)                       │    │
│  │  - renderLevel → 3D lyrics + sky rendering          │    │
│  │  - screenViewRender → Editor UI                     │    │
│  │  - touchNative → Editor input                       │    │
│  │  - storage hooks → Per-world DB                     │    │
│  └────────────────────────┬────────────────────────────┘    │
└───────────────────────────┼─────────────────────────────────┘
                            │ JNI
                            ▼
┌─────────────────────────────────────────────────────────────┐
│                    Java/Kotlin Layer                         │
│  ┌─────────────────┐  ┌─────────────────┐                  │
│  │ MediaController │  │ OkHttp/Retrofit │                  │
│  │ (now playing)   │  │ (LRCLIB/NetEase)│                  │
│  └─────────────────┘  └─────────────────┘                  │
└─────────────────────────────────────────────────────────────┘
```

## Building

### Prerequisites

1. **Android NDK** (r25c or later)
2. **libpreloader.so** from LeviLauncher-Android build
3. **libminecraftpe.so** from target Minecraft version (1.26.70)

### Setup

```bash
# Clone LeviLauncher-Android for preloader
git clone https://github.com/LiteLDev/LeviLauncher-Android
cd LeviLauncher-Android
# Build preloader (see their build instructions)

# Get libminecraftpe.so from Minecraft 1.26.70 APK
# Extract from base.apk or split APKs
```

### Generate Signatures

```bash
cd /workspaces/lviv2
python3 tools/generate_signatures_1_26_70.py /path/to/libminecraftpe.so
```

This creates `src/engine_signatures.hpp` with RVAs for your exact binary.

**You MUST fill in the RVAs in `ADDRESSES` dict in the generator script first using IDA/Ghidra.**

### Build Native Mod

```bash
# Set environment variables
export ANDROID_NDK_HOME=/path/to/android-ndk-r25c
export PRELOADER_LIB=/path/to/LeviLauncher-Android/app/src/main/cpp/preloader/libpreloader.so

# Build
./tools/build.sh "$ANDROID_NDK_HOME" "$PRELOADER_LIB" ./build/output
```

Output:
- `build/output/libskylyrics.so` - Native library
- `build/output/skylyrics.levipack` - Installable package

### Install

1. Open LeviLauncher on Android
2. Go to Mods → Import
3. Select `skylyrics.levipack`
4. Enable in Mod Menu

## Project Structure

```
skylyrics/
├── CMakeLists.txt              # Native build config
├── manifest.json               # Mod manifest (type: preload-native)
├── build.gradle.kts            # Android Gradle build
├── proguard-rules.pro          # ProGuard rules
├── tools/
│   ├── generate_signatures_1_26_70.py  # Signature generator
│   ├── build.sh                        # Build script
│   └── package.py                      # Package creator
├── src/
│   ├── engine_signatures.hpp   # GENERATED - function signatures
│   ├── native.cpp              # Main entry: hooks, render loop
│   ├── notes.hpp               # Data structures
│   ├── controller.hpp          # Note/lyrics placement logic
│   ├── lyrics_renderer.hpp/cpp # 3D lyrics rendering (Arc/Lines/World)
│   ├── sky_renderer.hpp/cpp    # Sky backgrounds (aurora, nebula, etc.)
│   ├── camera.hpp/cpp          # Camera math
│   ├── world_scope.hpp/cpp     # Per-world identity tracking
│   ├── storage.hpp/cpp         # SQLite persistence
│   ├── panel.hpp/cpp           # 3D panel mesh generation
│   ├── occlusion.hpp/cpp       # Raycasting for visibility
│   ├── text_layout.hpp/cpp     # Text formatting
│   ├── font_atlas.hpp/cpp      # Font texture atlas (placeholder)
│   ├── button_icons.hpp/cpp    # Embedded PNG icons
│   └── web_jni.inc             # JNI bridge
├── java/
│   └── org/levimc/skylyrics/MediaBridge.java  # Media session + HTTP
└── resources/
    └── buttons/                # Keycap button icons
```

## Key Hooks

| Hook | Purpose |
|------|---------|
| `renderLevel` | Main 3D render: lyrics + sky |
| `screenViewRender` | Editor UI overlay |
| `touchNative` | Editor touch input |
| `storageLoad/Save/Dtor` | Track world identity |
| `fontHandle` | Access game's Font for text rendering |

## Mod Menu Settings

All settings are exposed via Mod Menu:
- Layout (Arc/Lines/World)
- Sky effect (10 types)
- Animation (6 types)
- Colors, opacity, scale, distance
- View lock, lazy follow, elytra mode
- Star effects, constellations, shooting stars

## HUD Buttons

| Button | Action |
|--------|--------|
| ♪ | Toggle lyrics overlay |
| ▶⏸ | Play/Pause |
| ⏭ | Next song |
| ⏮ | Previous song |
| 🔒 | Lock view position |
| 📚 | Open song library |
| ⚙ | Settings |

## License

GNU AGPL v3 - same as belis-skylyrics.

## Credits

- [belis-skylyrics](https://github.com/arbelonson-source/belis-skylyrics) - Original Java Edition mod
- [SimpleNote3D](https://github.com/LiteLDev/LeviLauncher-Android/tree/main/examples/full-cpp-mod) - Reference implementation
- [LeviLamina](https://github.com/LiteLDev/LeviLamina) - Headers and Preloader SDK
- [LRCLIB](https://lrclib.net) - Lyrics API
- [NetEase Cloud Music](https://music.163.com) - Fallback lyrics API