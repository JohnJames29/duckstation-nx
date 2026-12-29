# DuckStation-NX Handover — Comprehensive UI Polish & Navigation Fixes

- **Branch:** `nx-modernization` (repo: `c:\github\PS1 Emulator for Switch\duckstation`)
- **Prior Checkpoints:** `5caaef4` (v1 backup branch `backup/nx-v1-5caaef4`), `52b2250` (complete visual redesign)
- **Production Install (UNTOUCHED):** `/switch/duckstation/duckstation.nro` — SHA-256 `d27e61c844b8f6189625815c83a6a511b34d1792c79fe227bf4b6a092fd61f55` (`26,217,289` bytes)
- **Dev Install (Deployed & Hash-Verified):** `/switch/duckstation-nx/duckstation.nro`
  - **Build SHA-256:** `961f808529a535499773fa896eb3f687f25292e72d11f15c6a646bb509a24cb4`
  - **Build Size:** `27,020,265` bytes

## Completed in This Pass (from `52b2250`)
1. **Exclusive Input Focus & L/R-Only Top Nav (`src/core/nx_dashboard_navigation.h`, `src/core/fullscreen_ui_switch.inl`):**
   - Added pure testable `ModalGuard` (1-frame close guard + exact restore signal), `StepTopTabLR`, and `PlaceContextualPanel`.
   - Removed `FocusZone::TopNav`: D-pad/analog stick NEVER enters the top pill bar or switches main tabs. Only `L`/`R` shoulder buttons or direct touch taps switch main tabs and focus page content.
   - Expanded `ModalActive()` / `AnyOverlayActive()` across `DrawSwitchShell`, `DrawSettingsWindow`, `DrawPauseMenu`, and `DrawStartGameWindow` (includes `s_about_window_open`, `s_input_binding_type`, Cheat Manager, Artwork/Forwarder modals, Save State selector, and all ImGui popups/dialogs) with `ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs` lockout and exact focus restoration on close.
2. **Contextual Anchoring & Eliminated Legacy Interfaces (`src/core/fullscreen_ui.cpp`, `src/core/fullscreen_ui_switch.inl`):**
   - Replaced centered `+ Menu` popup with compact `OpenAnchoredChoiceDialog` anchored above the bottom-right `+ Menu` prompt.
   - Replaced legacy desktop top-icon-bar in-game/per-game `DrawSettingsWindow()` with the unified modern Switch Settings Shell (frosted header, left category rail with gliding pill + `L`/`R` switching, right content panel, uniform dimmed backdrop across ALL pages including Post-Processing, `Per-Game Overrides` banner using ASCII `-`, enlarged realistic controllers, enlarged Kenney Switch prompts).
   - Fixed long-title collision in Quick Menu game info card (*Pink Panther* Europe region/lang tags stripped, card widened `438..918`, 2-line wrap + ellipsis, metadata placed dynamically below `title_bottom`).
   - Modernized `DrawExitWindow()` and `DrawStartGameWindow()` with enlarged realistic Switch controllers and official Kenney Switch prompts.
   - Updated outdated `"Beneath the sidebar"` description in `DrawInterfaceSettingsPage()` to `"Gently float and rotate PlayStation symbols across the background."`.
3. **Enlarged Top Nav, Typography, Realistic Controllers & Official Kenney Prompts:**
   - Top Pill Nav enlarged (`492x58`, `24px` icons, `30px` Kenney `L`/`R`, bold active capsule).
   - Enlarged typography across Home, Library, Recents, Achievements, Settings, Quick Menu.
   - Enlarged `DrawRealisticControllersBar` (`36px` tall, `17px` player digits) and bottom-right Kenney Switch prompts (`29px` icons, `18px` labels).
   - Added Kenney Switch PNG prompt rendering inside `ImGuiFullscreen::DrawFullscreenFooter()` for remaining dialogs (`ChoiceDialog`, `FileSelector`, `InputDialog`, `MessageDialog`, `SaveStateSelector`) and replaced plain-text footers in `fullscreen_ui_cheats.inl` and `fullscreen_ui_artwork.inl`.
   - Strengthened selected disc bloom (`1.15R`) and ring (`3.2px`).
4. **Genuine Animated Lava-Lamp Background (`DrawFullScreenAmbientSymbols`):**
   - 20 PlayStation `△ ○ × □` symbols continuously drift upward (`y=760 -> -50`, staggered `10.9s..19.4s` periods), independent horizontal sway, continuous rotation, varied sizes (`18..30px`), smooth `pow(sin(pi * u), 1.25)` fade-in/out.
   - Note: live `/switch/duckstation-nx/settings.ini` had `NXAnimateSymbols = false` (default for new installs is `true`); re-enable in `Personalization` / `Appearance` to see motion.

## Verification Status
- **Host Regression Tests (5/5 PASS):**
  - `test-nx-dashboard.sh`: **PASS 127 navigation checks** (Settings tiles, `ModalGuard`, `StepTopTabLR`, `PlaceContextualPanel` cols 0..4)
  - `test-nx-artwork.sh`: PASS
  - `test-nx-audio.sh`: PASS
  - `test-nx-cards.sh`: PASS
  - `test-nx-achievements.sh`: PASS
- **Hardware Verification:** Pending live visual QA on Switch OLED — `sys-autopilot` `hiddbg` input returned `rc=0x1c24ca` after manual handheld testing (`controllerAttached: true` but input injection rejected until Switch reboot or manual launch).
