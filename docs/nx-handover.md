# DuckStation-NX Modernization Handover & Acceptance Summary

## Current Branch & Release-Ready Build
- **Branch:** `nx-modernization` (local commits only — never pushed to GitHub)
- **Key Checkpoints:**
  - `aa2fa6b` — handover baseline
  - `9d2edea` — FocusZones, HID touchscreen, light-grey `DuckStation Light`, PlayStation trophy emblems, motion system, anchored contextual menus
  - `b7c2b02` — Procedural UI audio (*"Glass Horizon"* BGM + 11 SFX, safe `audren` handoff), 10-category console Settings, enhanced Quick Menu, per-game override banner
  - *(final commit)* — Interactive Mods & Cheat Manager (`fullscreen_ui_cheats.inl`), PlayStation trophy unlock toast cards, SteamGridDB v2 & local artwork manager, interactive Adjust Image (`512x512` cover / `256x256` HOME icon), HOME Forwarder Setup & Manager, deterministic custom modal focus, `LibGrid` navigation fix, `ToggleButton` single-line ellipsis, standardized modal footers, Quick Menu active-pill polish, Light Grey unfocused-pill contrast fix, `Adjust Image` Switch X/Y mapping, and handover docs
- **NRO output:** `c:\github\PS1 Emulator for Switch\build-switch-ninja\duckstation.nro`
  - Size: `26,716,953` bytes
  - SHA-256: `3073afd7408b99480ac5aa940656f9a1ab2c4c1fccc194f55e62e6968a616a02`
- **Audio Asset Licensing:** See `docs/nx-audio-assets.md` (100% original pure-C++ procedural DSP synthesis — zero external/copyrighted audio assets).

## Host Automated Test Results (All 5 Suites PASS)
Run via MSYS2 bash against the final source tree:
- `scripts/test-nx-dashboard.sh`:
  `PASS 112 directional focus transitions across 14 Settings tiles and the sidebar`
- `scripts/test-nx-cards.sh`:
  `PASS card save, multi-block import/export, duplicate names, icons, directory integrity, stale writes, backup and restore`
- `scripts/test-nx-achievements.sh`:
  - `PASS 66 real rcheevos/local store checks: offline load/trigger, restart persistence, duplicates, regional hashes, safe cache repair, reset and validation. No native network/hardware.`
  - `PASS trophy tier boundaries, Platinum, retroactive unlocks, account isolation, verification, duplicate awards and persistence.`
  - `PASS 19 production batch-download checks: no credentials, cancel, network failure, unsupported hash, invalid definitions, cache reuse, persistent unlock preservation and missing badge retry. Transport/hash are fixtures.`
  - `PASS 34 production support-report/redaction checks: regional mismatch, official version labels, no forced mapping, offline cache, network errors, cancellation, changed entries and unlock preservation. Server/hash replies are fixtures.`
  - `PASS compatibility fixtures: official precedence, pinned database, coverage, adapted conditions, isolated progress, revocation and invalid downloads. No production profiles.`
  - `PASS direct-byte trace replay, ambiguous address rejection, negative controls and unsupported indirect conditions.`
- `scripts/test-nx-audio.sh`:
  `PASS ui audio DSP: seamless 32s loop (seam=0.01140/0.01302, peak=0.366), 11 SFX envelopes, mixer & mute`
- `scripts/test-nx-artwork.sh`:
  `PASS artwork core: Fill/Fit aspect preservation, pan/zoom clamp, key mask, JSON parsers, batch policy`

## Summary of Changes (Milestones 1–7)
- **Navigation & Touchscreen (`src/util/switch_input_source.*`, `src/core/fullscreen_ui_switch.inl`):**
  - Explicit `FocusZone` state machine across Sidebar, HomeHero, HomeRecent, HomeFavorites, LibToolbar, LibGrid, LibInspector (6 buttons), SettingsCats, SettingsContent, TrophyToolbar, TrophyList.
  - Fixed `LibGrid` directional navigation overwrite bug (`if (clicked)` instead of stale `IsItemFocused()` overwriting `s_lib_grid_idx` before `FocusDashboardItem()`).
  - Fixed `ForceKeyNavEnabled()` preserving `ImGuiInputSource_Gamepad` so `SettingsCats -> SettingsContent` works cleanly without stalling.
  - Full Switch HID touchscreen support (`hidInitializeTouchScreen`, swipe scroll, 14px drag threshold, seamless controller <-> touch switching).
  - Deterministic explicit controller focus + `open_frame` guard + full touch support across all 5 custom Switch modals (`Mods & Cheats`, `Manage Artwork`, `Adjust Image`, `HOME Forwarder Setup`, `Manage HOME Forwarders`).
  - Added `ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs` on `nx-dashboard` while modals are open so background never steals input.
- **Visual Polish, Themes & Motion (`src/util/imgui_fullscreen.*`, `src/core/fullscreen_ui.cpp`, `src/core/fullscreen_ui_trophies.inl`):**
  - 3 cohesive themes: `DuckStation Dark`, refined light-grey `DuckStation Light` (`#dde1e9`/`#e7ebf1`), and `PlayStation 30th Anniversary` (rainbow accent bars, PS grey, classic stripes).
  - Fixed unfocused active pill text contrast in `DuckStation Light` (`Settings`, `Quick Settings`, `Play`, `Grid`, `Local`) so dark charcoal ink stays crisp on light blue.
  - Zero-banding vertex-colored radial PlayStation splash animation (skippable; preserves authentic PS1 BIOS on game launch) + independent lava-lamp `△ ○ × □` ambient symbols.
  - `ToggleButton()` single-line ellipsis on Switch (`ImGui::RenderTextEllipsis`) eliminating sliced 2nd wrapped summary lines (`Confirm Power Off`, `Save State On Exit`).
  - Standardized modal footer text (`D-Pad: Navigate  |  A: Select  |  B: Cancel`), removed legacy `?` glyphs (ASCII `-`/`|` + verified `range_fa` icons), suppressed faint white ImGui `NavHighlight` border inside Quick Menu rail.
  - Added `Reduce interface animations` (`NXReduceAnimations`), animated toggles, gliding active pills, cross-fades, and anchored contextual dropdowns.
  - Polished PlayStation-inspired Platinum/Gold/Silver/Bronze trophy goblets and metallic accent slide-in unlock notification cards.
- **Audio Identity (`src/util/switch_ui_audio.*`, `src/util/switch_audio_stream.cpp`, `src/util/platform_misc_switch.cpp`):**
  - Original seamless 32s procedural ambient loop *"Glass Horizon"* + 11 lock-free polyphonic navigation/achievement SFX.
  - Safe Switch `audren` handoff (`SuspendForGame()` / `ResumeAfterGame()`) verified on hardware with zero hangs or crashes.
  - Persisted `[NXAudio]` settings (`MusicEnabled`, `MusicVolume`, `SfxEnabled`, `SfxVolume`, `AchievementSfxEnabled`) under `Personalization` and `Quick Settings`.
- **10-Category Settings & Enhanced Quick Menu (`src/core/fullscreen_ui_switch.inl`, `src/core/fullscreen_ui.cpp`):**
  - Reorganized Settings into 10 720p-friendly categories: `Quick Settings`, `Graphics & Perf`, `Controllers`, `Mods & Cheats`, `Save Manager`, `Manage Games`, `Achievements`, `Personalization`, `System`, `Advanced` with per-category scroll preservation and clear `Per-Game Overrides` banner.
  - Enhanced in-game Quick Menu with prioritized actions, active cheat badge, smooth slide/fade, and integrated `Mods & Cheats` modal.
- **Interactive Mods & Cheat Code Manager (`src/core/fullscreen_ui_cheats.inl`):**
  - Works in BOTH Dashboard (`Settings -> Mods & Cheats`) and in-game Quick Menu (`Mods & Cheats`).
  - Loads `<title>.cht` (matching `System::GetCheatFileName()`), falls back to `<serial>.cht`, then built-in `chtdb.txt` database (`LoadFromPackage`).
  - Supports Master Enable, group filter chips, Add/Edit/Delete GameShark codes via Switch `swkbd`, Activation (`EndFrame` / `Manual`), Import `.cht`/`.txt`, Reload Built-in DB, and RetroAchievements Hardcore mode blocking banner.
- **SteamGridDB v2, Local Artwork, Adjust Image & HOME Forwarders (`src/core/nx_artwork.*`, `src/core/fullscreen_ui_artwork.inl`, `src/util/http_downloader*`, `src/util/switch_shortcuts.*`):**
  - Added custom request header support to `HTTPDownloader` / `HTTPDownloaderCurl` (`Authorization: Bearer <key>`, never logged).
  - API key stored locally at `sdmc:/switch/duckstation-nx/steamgriddb.key` and masked in UI (`****XXXX` / `Not configured`).
  - Non-blocking SteamGridDB v2 search/grids/heroes + disk cache + non-overwriting Batch Download Missing Artwork.
  - Interactive **Adjust Image** editor with live bilinear GPU preview, `Fill`/`Fit` toggle (`X`), `Zoom` (`L`/`R`), `Pan` (D-pad/stick or touch drag), `Reset` (`Y`), `Save` (`A` -> `512x512` PNG cover or `256x256` JPEG HOME icon), and `Cancel` (`B`).
  - **HOME Forwarder Setup & Manager** accessible from both Library Inspector (`HOME Shortcut`) and `Settings -> Manage Games` (`Manage HOME Forwarders...` / `Create HOME Forwarder...`).

## Physical Switch OLED Verification Summary (`sys-autopilot`, full-RAM via Big Brain Academy + R -> Sphaira)
- **Verified Dev & Production Hashes:**
  - Dev `/switch/duckstation-nx/duckstation.nro`: `3073afd7408b99480ac5aa940656f9a1ab2c4c1fccc194f55e62e6968a616a02` (`26,716,953` bytes — exact match with local build).
  - Production `/switch/duckstation/duckstation.nro`: `d27e61c844b8f6189625815c83a6a511b34d1792c79fe227bf4b6a092fd61f55` (`26,217,289` bytes — completely untouched).
- **Verified Flows & Screenshots (zero `?` glyphs, crisp alignment, responsive D-pad):**
  - **Navigation:** `Library -> LibGrid -> Bugs Bunny - Lost in Time -> LibInspector` (all 6 buttons fit cleanly), `Settings` auto-switching across all 10 categories including `Memory Cards` (zero freeze), anchored `Theme` and `Internal Resolution Scale` dropdowns with new Switch footer (`D-Pad: Navigate  |  A: Select  |  B: Cancel`).
  - **Modals:** Dashboard `Mods & Cheats` (`Bugs Bunny & Taz`, 68 built-in `chtdb.txt` codes, glowing row focus), In-Game `Mods & Cheats` (`Batman & Robin`, 9 live `chtdb.txt` codes over paused gameplay), `Manage Artwork` (transparent right pane, real cover preview), `Adjust Image` (live bilinear `Zoom: 1.51x | Pan: 0.30, 0.00`), `HOME Forwarder Setup` (`256x256` rounded icon preview), `Manage HOME Forwarders (0)`.
  - **Settings Polish:** `Personalization` `Audio Personalization` section, `ToggleButton` single-line ellipsis (`Confirm Power Off`, `Save State On Exit`), `Manage Games` (`Artwork & SteamGridDB` + `HOME Forwarders`).
  - **3 Themes:** `DuckStation Dark`, `DuckStation Light` (including verified unfocused active pill dark-text contrast fix on `Settings` / `Quick Settings`), and `PlayStation 30th Anniversary` (Home, Library, Settings, Achievements, Quick Menu, In-Game Cheat Manager). Restored `DuckStation Dark` + `Dashboard Music: ON`.
  - **Stock-Clock Gameplay & `audren` Handoff:** Reset `ResolutionScale` from `9x` to `1x (Native)`. Verified `Batman & Robin (USA)` running at `V: 59.82 | 100% (100%)`, opened Quick Menu (`LSTICK + RSTICK`, zero white `NavHighlight` border), selected `Exit Game -> Exit Without Saving`, and returned cleanly to responsive Home Dashboard (`00:28:01` -> `00:28:42`).

## Honest Manual Checks Remaining (Cannot Be Automated via `sys-autopilot`)
1. **Physical touchscreen gestures:** Finger taps, swipe scrolling, slider dragging, and dragging inside `Adjust Image` preview.
2. **Speaker/headphone audio listening:** Confirm *"Glass Horizon"* BGM warmth, seamless loop, fade into/out of gameplay, and SFX volume balance relative to PS1 games.
3. **1080p docked TV output:** Inspect sharpness, font sizing, and layout scaling on a physical TV.
4. **Live SteamGridDB v2 download:** Configure your own SteamGridDB API key in `Manage Games` and verify search/batch downloads over Wi-Fi.
5. **Installed HOME forwarder launch:** Create a forwarder for one game and launch it directly from the Switch HOME menu (verify `SwitchShortcuts::Resolve` and `Adjust Image` `256x256` icon appearance).
6. **Physical sleep/wake & multi-controller pairing:** Confirm clean sleep/wake during active gameplay and multi-Joy-Con/Pro Controller pairing.
