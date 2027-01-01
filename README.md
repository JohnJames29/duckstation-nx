# DuckStation-NX (`v0.71.0`)

A modern, PlayStation-inspired **PS1 emulator designed specifically for Nintendo Switch**, built on [DuckStation](https://github.com/stenzek/duckstation) and the [`duckstation-switch`](https://github.com/SumavisionQ5/duckstation-switch) port.

DuckStation-NX brings DuckStation's PlayStation 1 compatibility and accuracy into a clean interface built for both handheld (720p) and docked (1080p) Switch play — with a disc-based Library, full controller and touchscreen support, single horizontal Joy-Con navigation, achievements, cheats, custom artwork, HOME shortcuts, and beginner-friendly settings.

<p align="center">
  <img src="docs/screenshots/home.jpg" alt="DuckStation-NX Home Screen" width="49%" />
  <img src="docs/screenshots/library.jpg" alt="DuckStation-NX Disc Library" width="49%" />
</p>

> **Important:** A PlayStation 1 BIOS file is required to play games. No BIOS files, games, or copyrighted media are included. Dump your BIOS and discs from your own console and games.

---

## Features

- **Console-Style Disc Interface**
  - Floating top bar (**Home**, **Library**, **Recents**, **Achievements**, **Settings**) navigated with `L`/`R` (`SL`/`SR` on a single Joy-Con) or touch.
  - Circular PS1 disc Library with textured disc art, subtle launch spin animation, search, sorting, filtering, favorites, and quick contextual options beside the selected game.
  - Dynamic **Home** showcase that updates artwork, game details, region, playtime, and Resume preview as you browse.
  - Subtle, animated PlayStation-symbol ambient background (can be reduced or turned off in Settings).
- **Three Built-In Themes**
  - **DuckStation Dark** (OLED-friendly), **DuckStation Light** (soft light grey), and **PlayStation 30th Anniversary**.
- **Complete Controller & Touchscreen Support**
  - Every menu, setting, slider, and dialog works with a controller alone — touchscreen is always optional.
  - Smooth capacitive touch support with tap, drag/swipe scrolling, long-press options, and captured slider dragging that won't accidentally scroll menus or select items underneath.
  - Full **single horizontal Joy-Con** support (Left & Right, including a single detached half): `SL`/`SR` tab switching, automatic **Kenney `SL`/`SR` button prompts**, and dedicated Quick Menu shortcuts (`Minus + L3` / `Plus + R3`).
  - Clean hollow Switch controller indicators with live Joy-Con colors and player LEDs in the bottom-left corner, plus official CC0 **Kenney Input Prompts** in the bottom-right corner.
- **Beginner-Friendly Settings & In-Game Quick Menu**
  - **Quick Settings** in both the main Dashboard (Global) and the in-game Quick Menu (Per-Game visual overrides clearly separated from Global options and settings that require a game restart).
  - Plain-language descriptions explaining what each option does and noting Switch recommendations.
  - Original looping background music (*"Glass Horizon"*) and gentle menu sound effects with separate volume and mute sliders in Settings and the Quick Menu, completely independent from game audio.
- **Achievements, Cheats, Artwork & HOME Shortcuts**
  - RetroAchievements and offline local trophies with PlayStation-inspired Platinum, Gold, Silver, Bronze, and 100% icons, account isolation, and Hardcore mode rules.
  - Built-in **Mods & Cheats** manager for GameShark / Action Replay `.cht` files with automatic game serial matching.
  - Local cover/disc artwork import, optional **SteamGridDB** search (using your own API key), and an interactive **Adjust Image** crop/zoom/pan tool.
  - Per-game Nintendo Switch **HOME forwarder** creation and management.
- **PlayStation 1 Core & Formats**
  - Fast ARM64 CPU emulation and hardware-accelerated Switch rendering, plus a software renderer for tricky games.
  - Optional visual upgrades: sharper 3D upscaling, smoother texture filtering, widescreen view, and **PGXP** (reduces the PS1's classic 3D wobbling).
  - Memory cards, save states, Fast Boot (skip the PS1 intro), multitap (up to 8 players), `.bin/.cue`, `.chd`, `.pbp`, `.m3u`, `.iso`, `.img`, `.mds/.mdf`, and `.ppf` patches.

---

## Installation, Upgrading & Migration

### Fresh Installation
1. Make sure your Switch is running up-to-date Atmosphère CFW.
2. Extract `DuckStation-NX-v0.71.0.zip` to the root of your SD card so the executable is placed at:
   ```text
   sdmc:/switch/duckstation-nx/duckstation.nro
   ```
3. Copy a valid PS1 BIOS file (e.g., `SCPH1001.BIN`, `SCPH5501.BIN`, or `SCPH7502.BIN`) into your DuckStation BIOS folder (configured under **Settings → System → BIOS**).
4. Launch **DuckStation-NX** in **full-RAM application mode** (title takeover — hold `R` while launching a game, or use a HOME forwarder). Applet/Album mode does not provide enough memory for reliable emulation.
5. Open **Settings → Manage Games** to add your PS1 games folder and scan your library.

### Upgrading an Existing `/switch/duckstation-nx/` Installation
Close DuckStation-NX completely, then overwrite `sdmc:/switch/duckstation-nx/duckstation.nro` with the new version. All existing saves, memory cards, save states, settings, custom artwork, BIOS configuration, and achievements remain intact.

### Migrating from a Previous `/switch/duckstation/` Installation
DuckStation-NX installs to `sdmc:/switch/duckstation-nx/` so it does **not** overwrite a previous `/switch/duckstation/` installation. To migrate safely without losing data:
1. **Back up** your existing `sdmc:/switch/duckstation/` folder (and any separate DuckStation data folder you use) to your PC first.
2. Extract `DuckStation-NX-v0.71.0.zip` to the SD card root so the new build is at `sdmc:/switch/duckstation-nx/duckstation.nro`.
3. Copy your existing user data (`bios/`, `memcards/`, `savestates/`, `covers/`, `cheats/`, `settings.ini`, and achievement caches if stored inside your old folder) into the matching location used by your new install — or point **Settings → System → BIOS** / **Settings → Save Manager** / **Settings → Manage Games** directly to your existing folders.
4. Launch the new build in full-RAM mode and verify your games, saves, memory cards, and settings load correctly before removing the old installation (you can also keep both side by side).
5. If you created old HOME forwarders pointing to `/switch/duckstation/duckstation.nro`, recreate them from **Library → Options (X) → HOME Forwarder** so they launch the updated build.

---

## Controls

| Action | Pro Controller / Paired Joy-Con / Handheld | Single Left Joy-Con (Horizontal) | Single Right Joy-Con (Horizontal) |
| --- | --- | --- | --- |
| Navigate menus / Library | D-Pad or Left Stick | Stick | Stick |
| Switch tabs / categories / Zoom | `L` / `R` | `SL` / `SR` | `SL` / `SR` |
| Confirm / Select | `A` | Bottom face (`D-Pad Down`) | `X` |
| Back / Close | `B` | Right face (`D-Pad Left`) | `A` |
| Contextual Options / Toggle | `X` | Top face (`D-Pad Right`) | `Y` |
| Search / Reset / Source | `Y` | Left face (`D-Pad Up`) | `B` |
| In-game **Quick Menu** | **`L3 + R3`** (both stick clicks) | **`Minus + L3`** | **`Plus + R3`** |
| Gameplay `Start` / `Select` | `+` / `-` | `Minus` / `L3` | `Plus` / `R3` |
| Gameplay `L1/R1` · `L2/R2` | `L/R` · `ZL/ZR` | `SL/SR` · `L/ZL` | `SL/SR` · `R/ZR` |

> **Touchscreen gestures:** Tap to select/activate, drag/swipe to scroll without accidental selection, long-press a game disc to open Contextual Options, and tap or drag any slider handle or track without scrolling the surrounding menu.

---

## Recommended Stock-Clock Settings

- **Internal Resolution:** `1x (Native)` or `2x` is recommended for most games at stock Switch clocks. Higher scales (`3x`–`5x`) improve sharpness on lighter titles, but speed varies by game and demanding 3D titles may slow down without lowering resolution.
- **Aspect Ratio:** `Auto` / `4:3` for original proportions, or `16:9` paired with **Widescreen Enhancement** for compatible 3D games.
- **Texture Filtering:** `Nearest-Neighbor` (crisp retro pixels) or `Bilinear` (softer textures).
- **PGXP Geometry Correction:** Try `On` for 3D games to reduce polygon wobble; turn `Off` per-game if minor visual glitches occur.
- **Save State on Exit:** `On` (lets you jump back in via **Resume** on the Home screen).
- **Performance Overlay:** `FPS & Speed` while checking how a specific game runs.

---

## Known Limitations

- **Full-RAM mode required:** Launching from Album/applet mode is unsupported and can crash or fail to load games.
- **Stock-clock performance varies by title:** Higher internal resolutions (`3x`–`5x`), heavy post-processing shaders, or demanding 3D scenes may drop below full speed on stock Switch clocks. Lower Internal Resolution per-game via the Quick Menu if slowdown occurs.
- **Single horizontal Joy-Con:** Provides one analog stick (no right analog stick) for PS1 games that rely on dual-stick controls.
- **RetroAchievements Hardcore mode:** Intentionally blocks cheats and save-state loading while active.
- **Online features are optional:** RetroAchievements sync and SteamGridDB artwork search require Wi-Fi (and your own SteamGridDB API key for artwork search).
- **Physical single Joy-Con & touch testing:** Automated test runs emulate a Pro Controller; community feedback on edge-case Joy-Con pairings and multitap setups is welcome.

---

## Troubleshooting

- **Crashes or black screen on launch:** Ensure you launched in **full-RAM mode** (title takeover), not Album/applet mode.
- **Game will not boot:** Confirm a valid BIOS image is selected under **Settings → System → BIOS**, and check that `.cue`/`.m3u` playlists match exact filenames (case-sensitive on some setups).
- **Slowdown in 3D games:** Lower **Internal Resolution** to `1x`–`2x` per-game in **Quick Menu → Quick Settings**, or disable **PGXP** / heavy shaders.
- **Single Joy-Con not splitting:** Open **Connect Controllers** (Quick Settings or Quick Menu) to pair the Left or Right Joy-Con horizontally.
- **SteamGridDB search unavailable:** Enter your own API key under **Manage Artwork → API Key** (stored locally on your SD card).

---

## Building from Source

### Prerequisites
- [devkitPro](https://devkitpro.org/) with `switch-dev` (`devkitA64`, `libnx`, `deko3d`, `switch-tools`, `switch-libwebp`, `switch-freetype`, `switch-curl`, `switch-zlib`, `switch-libpng`, `switch-libjpeg-turbo`, `switch-zstd`), `cmake`, and `ninja`.

### Build Switch NRO
From the repository root inside a devkitPro MSYS2 shell (or passing `/opt/devkitpro/cmake/Switch.cmake` directly with `cmake`):
```bash
cmake -S . -B build-switch-ninja -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_NOGUI_FRONTEND=ON \
  -DBUILD_QT_FRONTEND=OFF \
  -DENABLE_OPENGL=OFF \
  -DENABLE_VULKAN=OFF \
  -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build-switch-ninja --parallel 6
```
Output: `build-switch-ninja/duckstation.nro` (all assets in `data/resources/nx/` are automatically packed into RomFS).

### Host Unit Tests
```bash
./scripts/test-nx-dashboard.sh
./scripts/test-nx-artwork.sh
./scripts/test-nx-audio.sh
./scripts/test-nx-cards.sh
./scripts/test-nx-achievements.sh
```

---

## Credits & Licensing

- **DuckStation-NX Author:** JohnJames29
- **Upstream Emulator:** [DuckStation](https://github.com/stenzek/duckstation) by **stenzek** and contributors (see [`LICENSE`](LICENSE) and [`CONTRIBUTORS.md`](CONTRIBUTORS.md)).
- **Switch `deko3d` Port Base:** [SumavisionQ5/duckstation-switch](https://github.com/SumavisionQ5/duckstation-switch) (`b4474dfcb37b92f1db5581c2947ace5541816813`).
- **Button Prompt Icons:** [Kenney Input Prompts (v1.5A)](https://kenney.nl/assets/input-prompts) — **CC0 1.0 Universal (Public Domain)** (see [`data/resources/nx/prompts/KENNEY_LICENSE.txt`](data/resources/nx/prompts/KENNEY_LICENSE.txt)).
- **Dashboard Music & SFX:** Original procedural synthesis (*"Glass Horizon"*) — see [`docs/nx-audio-assets.md`](docs/nx-audio-assets.md).
- **Controller Outlines & Trophy Renders:** Original assets for DuckStation-NX — see [`docs/nx-visual-assets.md`](docs/nx-visual-assets.md).
- **Third-Party Libraries:** Dear ImGui, rcheevos, libchdr, cubeb, SoundTouch, fmt, SimpleINI, RapidJSON, RapidYAML, xxHash, and others listed in [`data/resources/thirdparty.html`](data/resources/thirdparty.html) and `dep/`.

DuckStation-NX is released under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See [`LICENSE`](LICENSE) for full terms.
