# DuckStation-NX (`v0.71.0`)

A modern, PlayStation-inspired **PlayStation 1 (PSX) emulator for Nintendo Switch**, built on [DuckStation](https://github.com/stenzek/duckstation) and the [`duckstation-switch`](https://github.com/SumavisionQ5/duckstation-switch) `deko3d` port.

Designed specifically for handheld (720p) and docked (1080p) console play, DuckStation-NX combines DuckStation's full emulation accuracy, compatibility, and stock-clock performance with a ground-up Switch-native interface, complete controller & touchscreen parity, single horizontal Joy-Con support, procedural ambient audio, artwork management, cheats, achievements, and HOME menu forwarders.

<p align="center">
  <img src="docs/screenshots/home.jpg" alt="DuckStation-NX Home Screen" width="49%" />
  <img src="docs/screenshots/library.jpg" alt="DuckStation-NX Disc Library" width="49%" />
</p>

> **Important:** A PlayStation 1 BIOS image is required to play games. No BIOS files, games, or copyrighted assets are included. Dump your BIOS and discs from your own hardware.

---

## Features

- **Console-Native Disc Interface**
  - Floating horizontal top navigation pill (**Home**, **Library**, **Recents**, **Achievements**, **Settings**) controlled by `L`/`R` (`SL`/`SR` on single Joy-Con) or direct touch.
  - Circular PS1 disc Library with textured disc art, transparent center spindle hole, smooth launch spin animation, search, sorting, filtering, favorites, and contextual options beside the selected disc.
  - Dynamic **Home** game showcase that cross-fades artwork, metadata, playtime, region, and save-state backdrops as you browse.
  - Calm, subtle multidirectional PlayStation-symbol ambient background (configurable or disableable).
- **Three Redesigned Themes**
  - **DuckStation Dark** (OLED-friendly), **DuckStation Light** (refined light grey), and **PlayStation 30th Anniversary**.
- **Full Controller & Touchscreen Parity**
  - Every menu, submenu, dialog, slider, and setting is 100% usable with a controller alone — touchscreen is never required.
  - Native capacitive touch support with tap/drag/long-press gesture recognition, momentum scrolling, and captured drag sliders that never accidentally scroll or click items underneath.
  - Dedicated **single horizontal Joy-Con** support (Left & Right, including single-half paired Joy-Con): `SL`/`SR` UI navigation, dynamic Kenney `SL`/`SR` button prompts, and dedicated Quick Menu chords (`Minus + L3` / `Plus + R3`).
  - Traced hollow outline controller indicators with live Joy-Con colors and Switch-style player LEDs in the bottom-left corner, plus official CC0 **Kenney Input Prompts** in the bottom-right corner.
- **Beginner-Friendly Settings & In-Game Quick Menu**
  - **Quick Settings** available from both the main Dashboard (Global) and the in-game Quick Menu (Per-Game overrides clearly separated from Global and restart-required options).
  - Compact rounded inline sliders shared across Settings, Per-Game overrides, Quick Menu Audio, and Artwork Image Adjustment.
  - Original procedural background music (*"Glass Horizon"*) and navigation SFX with independent volume and mute sliders in Settings and the Quick Menu, completely separate from emulated game audio.
- **Achievements, Cheats, Artwork & HOME Forwarders**
  - RetroAchievements + local offline trophies with PlayStation-inspired Platinum, Gold, Silver, Bronze, and 100% completion icons, account isolation, and Hardcore mode enforcement.
  - Built-in **Mods & Cheats** manager supporting GameShark/Action Replay `.cht` files and game-specific serial detection.
  - Local artwork importing + **SteamGridDB** search (using your own API key) and an interactive **Adjust Image** crop/zoom/pan tool (512×512 covers and 256×256 HOME icons).
  - Per-game Nintendo Switch **HOME Forwarder** creation and management.
- **Full DuckStation PS1 Core**
  - AArch64 recompiler, `deko3d` hardware renderer, software renderer, PGXP geometry correction, widescreen hack, upscaling, texture filtering, memory cards, save states, Fast Boot, multitap (up to 8 players), `.bin/.cue`, `.chd`, `.pbp`, `.m3u`, `.iso`, `.img`, `.mds/.mdf`, and `.ppf` patches.

---

## Installation & Upgrading

### Fresh Installation
1. Ensure your Switch is running current Atmosphère CFW.
2. Extract the release zip to the root of your SD card so the executable lands at:
   ```text
   sdmc:/switch/duckstation-nx/duckstation.nro
   ```
3. Place a valid PS1 BIOS image (for example `SCPH1001.BIN`, `SCPH5501.BIN`, or `SCPH7502.BIN`) in your DuckStation BIOS folder (configured under **Settings → System → BIOS**).
4. Launch **DuckStation-NX** in **full-RAM application mode** (title takeover — hold `R` while launching a game, or use a HOME forwarder). Applet mode does not provide enough memory for stable PS1 emulation.
5. Open **Settings → Manage Games** to add your PS1 ROM folder and scan your library.

### Upgrading
Replace `sdmc:/switch/duckstation-nx/duckstation.nro` with the new version (close the emulator first). Your existing saves, memory cards, save states, settings, custom artwork, BIOS configuration, and achievements are preserved automatically.

---

## Controls

| Action | Pro Controller / Paired Joy-Con / Handheld | Single Left Joy-Con (Horizontal) | Single Right Joy-Con (Horizontal) |
| --- | --- | --- | --- |
| Navigate menus / Library | D-Pad or Left Stick | Stick | Stick |
| Switch tabs / categories / Zoom | `L` / `R` | `SL` / `SR` | `SL` / `SR` |
| Confirm / Select | `A` | Bottom face button (`D-Pad Down`) | `X` |
| Back / Close | `B` | Right face button (`D-Pad Left`) | `A` |
| Contextual Options / Toggle | `X` | Top face button (`D-Pad Right`) | `Y` |
| Search / Reset / Source | `Y` | Left face button (`D-Pad Up`) | `B` |
| In-game **Quick Menu** | **`L3 + R3`** (both stick clicks) | **`Minus + L3`** | **`Plus + R3`** |
| Gameplay `Start` / `Select` | `+` / `-` | `Minus` / `L3` | `Plus` / `R3` |
| Gameplay `L1/R1` · `L2/R2` | `L/R` · `ZL/ZR` | `SL/SR` · `L/ZL` | `SL/SR` · `R/ZR` |

> **Touchscreen gestures:** Tap to select/activate, drag/swipe to scroll without accidental selection, long-press a game disc to open Contextual Options, and tap or drag any slider handle/track without scrolling the surrounding menu.

---

## Recommended Stock-Clock Settings

- **Internal Resolution:** `1x (Native)` or `2x` for locked full speed at stock clocks; higher scales (3x–5x) work on lighter 2D/3D titles at higher GPU cost.
- **Aspect Ratio:** `Auto` / `4:3` for original proportions, or `16:9` paired with **Widescreen Enhancement** for 3D games.
- **Texture Filtering:** `Nearest-Neighbor` (crisp) or `Bilinear` (smooth).
- **PGXP Geometry Correction:** `On` for most 3D games to reduce PS1 polygon wobbling; disable per-game if minor glitches appear.
- **Save State on Exit:** `On` (enables instant **Resume** from the Home showcase).
- **Performance Overlay:** `FPS & Speed` while tuning per-game overrides.

---

## Troubleshooting

- **Crashes or black screen on launch:** Make sure DuckStation-NX is launched in **full-RAM mode** (title takeover), not Album/applet mode.
- **Game will not boot:** Verify your BIOS file is present and valid under **Settings → System → BIOS**, and that multi-disc `.cue`/`.m3u` files reference exact filenames.
- **Slowdown in 3D games:** Lower **Internal Resolution** to `1x`–`2x` per-game via the Quick Menu (**Quick Settings**), or turn off **PGXP** / heavy post-processing shaders.
- **Single Joy-Con not splitting:** Use **Connect Controllers** (in Quick Settings or Quick Menu) to pair the individual Left or Right Joy-Con horizontally.
- **SteamGridDB search disabled:** Add your own API key under **Manage Artwork → API Key** (stored locally on your SD card, never bundled or transmitted elsewhere).

---

## Building from Source

### Prerequisites
- [devkitPro](https://devkitpro.org/) with `switch-dev` (`devkitA64`, `libnx`, `deko3d`, `switch-tools`, `switch-libwebp`, `switch-freetype`, `switch-curl`, etc.), `cmake`, and `ninja`.

### Build Switch NRO
```bash
export DEVKITPRO=/opt/devkitpro
"$DEVKITPRO/portlibs/switch/bin/aarch64-none-elf-cmake" \
  -S . -B build-switch-ninja -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_NOGUI_FRONTEND=ON \
  -DBUILD_QT_FRONTEND=OFF \
  -DENABLE_OPENGL=OFF \
  -DENABLE_VULKAN=OFF \
  -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build-switch-ninja --parallel 6
```
Output: `build-switch-ninja/duckstation.nro` (with all RomFS assets under `data/resources/nx/` embedded automatically).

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

- **Author (DuckStation-NX):** JohnJames29
- **Upstream Emulator:** [DuckStation](https://github.com/stenzek/duckstation) by **stenzek** and contributors (`GPL-3.0-or-later` / see `LICENSE` and `CONTRIBUTORS.md`).
- **Switch `deko3d` Port Base:** [SumavisionQ5/duckstation-switch](https://github.com/SumavisionQ5/duckstation-switch) (`b4474dfcb37b92f1db5581c2947ace5541816813`).
- **Button Prompt Icons:** [Kenney Input Prompts (v1.5A)](https://kenney.nl/assets/input-prompts) — **CC0 1.0 Universal** (see `data/resources/nx/prompts/KENNEY_LICENSE.txt`).
- **Dashboard Music & SFX:** Original pure-C++ procedural DSP synthesis (*"Glass Horizon"*) — see [`docs/nx-audio-assets.md`](docs/nx-audio-assets.md).
- **Controller Outlines & Trophy Renders:** Original assets for DuckStation-NX — see [`docs/nx-visual-assets.md`](docs/nx-visual-assets.md).
- **Third-Party Libraries:** Dear ImGui, rcheevos, libchdr, cubeb, SoundTouch, fmt, SimpleINI, RapidJSON, RapidYAML, xxHash, and others listed in `data/resources/thirdparty.html` and `dep/`.

DuckStation-NX is distributed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See [`LICENSE`](LICENSE) for full terms.
