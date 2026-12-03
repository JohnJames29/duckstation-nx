# DuckStation-NX Modernization Handover & Checkpoint

## Current Branch & Build
- **Branch:** `nx-modernization` (continued from `aa2fa6b`, primary UI modernization at `db3325b`, handover at `68f7958`, initial hardware polish at `1e3f60c`, final sharpness/navigation/splash/theme polish verified)
- **NRO output:** `c:\github\PS1 Emulator for Switch\build-switch-ninja\duckstation.nro`
  - Size: `26,557,209` bytes
  - SHA-256: `695a79bbccb0bc0f557a962361faa0aabb584910c84bb7afaeca0e580f7e70d6`
- **Host tests verified passing (against final source tree):**
  - `scripts/test-nx-dashboard.sh` (`PASS 112 directional focus transitions across 14 Settings tiles and the sidebar`)
  - `scripts/test-nx-cards.sh` (`PASS card save, multi-block import/export, duplicate names, icons, directory integrity, stale writes, backup and restore`)
  - `scripts/test-nx-achievements.sh` (`PASS 66` offline/persistence checks, `PASS` trophy tier boundaries/Platinum/account isolation, `PASS 19` batch-download checks, `PASS 34` support-report/redaction checks, compatibility fixtures, direct-byte trace replay)

## Final Polish & Bug Fixes Applied
- **Critical Settings -> Memory Cards -> Game List Freeze Fix (`src/core/fullscreen_ui.cpp`, `src/core/fullscreen_ui_switch.inl`):**
  - Eliminated non-recursive `Host::GetSettingsLock()` deadlock between `DrawDashboardSettings()` and `DrawGameListSettingsContent()` by moving the lock guard in `DrawGameListSettingsWindow()` to the caller.
  - Added `CloseNXCard()` cleanup whenever leaving category `4` (`Memory Cards`) or exiting `DashboardPage::Settings`.
- **Auto-Switching Sidebar & Settings Categories (`src/core/fullscreen_ui_switch.inl`):**
  - Added `SelectDashboardPageFromSidebar()` so moving highlight along the sidebar immediately switches between `Home`, `Library`, `Recents`, `Settings`, and `Achievements` without pressing `A`; pressing `RIGHT` or `A` enters page content.
  - Auto-switches all 8 Settings categories smoothly on highlight, preserves `settings-content` focus immediately on `RIGHT` via `ImGuiFullscreen::ForceKeyNavEnabled()`, and restores the focused setting row after closing modal dialogs.
- **Visual Sharpness, Controller Indicators & Footer Prompts (`src/util/imgui_manager.cpp`, `src/core/fullscreen_ui.cpp`, `src/core/fullscreen_ui_switch.inl`, `src/core/fullscreen_ui_trophies.inl`):**
  - Enabled Switch `PixelSnapH = true; OversampleH = 2; OversampleV = 2;` in `AddTextFont()` / `AddFixedFont()`, increased FontAwesome merge scale to `size * 0.85f`, added `SwitchFontForSize()` (`g_medium_font` for `<= 19.5px`), pixel-snapped `AddText` draw coordinates, and clamped `Library`/`Recents` grid titles cleanly to 2 lines.
  - Replaced `DrawSwitchControllersBar()` glyph hacks with crisp vector Handheld/Dual Joy-Con/Sideways Joy-Con/Gamepad outlines paired with clear `16px` `g_medium_font` port numbers (`1`–`4`).
  - Enlarged `DrawSwitchButtonHint()` badges (`13px` radius), replaced `+` glyph with a crisp filled vector plus, added `MeasureSwitchButtonHint()`, and right-aligned all footer prompts consistently across dashboard and Quick Menu.
- **PlayStation Startup Splash & Lava-Lamp Symbols (`src/core/fullscreen_ui_switch.inl`):**
  - Upgraded the skippable `1.90s` app startup splash (preserving authentic PS1 BIOS game startup) with 6-layer feathered radial glow, expanding pulse ring, 4-color `△ ○ × □` emblems, accent divider, and Light/Anniversary theme support.
  - Replaced bottom-left PlayStation symbols with independent lava-lamp floating curves (distinct periods, staggered phases, horizontal sway, rise heights, and smooth sine-power opacity fades).
- **Modal Contrast, Value Pill Clipping & 30th Anniversary Polish (`src/util/imgui_fullscreen.cpp`, `src/core/fullscreen_ui.cpp`, `src/core/fullscreen_ui_trophies.inl`):**
  - Tracked `s_hovered_menu_window_id` so focus highlights always render cleanly inside `ChoiceDialog` over Settings.
  - Made `UIPopupBackgroundColor` opaque (`0xff`), strengthened Light/Anniversary highlight tones (`0xb4d3fa` / `0xa8ccf7`), added `UIPrimaryLineColor` border for unfocused 30th Anniversary active pills, shifted Achievements source pills to `492..910` for clean clearance before `△`, and adaptively sized `MenuButtonWithValue()` pills up to `0.56f` width so `Emulation Speed` (`100% [60 FPS (NTSC) / 50 FPS (PAL)]`) fits unclipped.

## Hardware Verification Summary (Switch OLED via `sys-autopilot`, full-RAM mode)
- Verified Startup Splash mid-animation, Home, Library (2-line grid clamping), Recents, Achievements & source spacing, all 8 Settings categories traversing forward and backward past `Memory Cards` and `Game List` with zero freezes, unclipped `Emulation Speed` pill, `ChoiceDialog` focus highlight contrast & opaque backdrops across `DuckStation Dark`, `DuckStation Light`, and `PlayStation 30th Anniversary`, and restored `DuckStation Dark`.
- Verified stock-clock PS1 gameplay (`Batman & Robin (USA)` at `G: 59.82 | V: 59.82 | 100% (100%)`), in-game Quick Menu (`LSTICK + RSTICK`), and clean exit back to `hbmenu`.

## Switch SD State
- **Production preserved (`/switch/duckstation`):** untouched (`duckstation.nro` SHA-256 `d27e61c844b8f6189625815c83a6a511b34d1792c79fe227bf4b6a092fd61f55`).
- **Development updated (`/switch/duckstation-nx`):** deployed final NRO (`695a79bbccb0bc0f557a962361faa0aabb584910c84bb7afaeca0e580f7e70d6`).
- **Obsolete test folders cleaned up:** all 7 `/switch/duckstation-nx-test-*` directories removed only after confirming 129/129 files matched SHA-256 in `private-backups/mission1-dec03/inventory.json`.
