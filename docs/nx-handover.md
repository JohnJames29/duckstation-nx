# DuckStation-NX Modernization Handover & Checkpoint

## Current Branch & Build
- **Branch:** `nx-modernization` (continued from `aa2fa6b`, primary UI modernization at `db3325b`, handover at `68f7958`, final polish & hardware QA verified)
- **NRO output:** `c:\github\PS1 Emulator for Switch\build-switch-ninja\duckstation.nro`
  - Size: `26,557,209` bytes
  - SHA-256: `c943ffe906a9f25abf469b4471ffd629db2701eba6a5956f7b02138889a5e3ba`
- **Host tests verified passing (against final working tree):**
  - `scripts/test-nx-dashboard.sh` (`PASS 112 directional focus transitions across 14 Settings tiles and the sidebar`)
  - `scripts/test-nx-cards.sh` (`PASS card save, multi-block import/export, duplicate names, icons, directory integrity, stale writes, backup and restore`)
  - `scripts/test-nx-achievements.sh` (`PASS 66` offline/persistence, `PASS` trophy tiers/Platinum/account isolation, `PASS 19` batch-download, `PASS 34` support-report/redaction, compatibility fixtures, direct-byte trace replay)

## Implemented UI & Features
- **Theme, Controls & Font Ranges (`src/util/imgui_fullscreen.cpp`, `src/util/imgui_manager.cpp`):**
  - Updated Switch `Dark` palette (`#0E1322` background, `#151C2F` panels, `#23335A` hover, `#295BE8` highlight, `#2F6BFF` strong accent, `#70B5FF` focus rings).
  - Preserved `DuckStation Light` and `PlayStation 30th Anniversary` themes (`NXTheme::Light`, `NXTheme::Anniversary`).
  - Rounded `8px` highlights (`PrerenderMenuButtonBorder()` single-draw fix, `BeginMenuButtons()`, `MenuButtonFrame()`), Switch toggle tracks with non-overlapping label clip rects, and width-measured rounded value/dropdown pills (`MenuButtonWithValue()`).
  - Added FontAwesome codepoints (`0xf03e`, `0xf05a`, `0xf079` `ICON_FA_RETWEET`, `0xf093`, `0xf53f`) to `range_fa`.
- **Chrome, Home, Library & Recents (`src/core/fullscreen_ui_switch.inl`):**
  - Shared atmosphere glow, `DuckStation-NX` / `PlayStation® Emulator` header with `△ ○ × □`, fixed `186px` sidebar rail (`##nav` IDs), connected Switch controller bar (`1–4`), and circular `(Y)/(X)/(+)/(B)/(A)` footer badges.
  - Home hero banner with backdrop starting at `x=816` fading smoothly into card content, `Resume` / primary `Play` pills, `[PS1] [Region] [Time]` metadata row, and `Recently Played` / `Favorites` shelves.
  - Library & Recents 2-panel layout with segmented Grid/List toggle, Sort/Filter/Search pills, 5-column cover grid (`151px` row height, 2-line clip) + list view, and right inspector (`Play`, `Resume`, `Game Settings`, `Favorites`, `Create HOME Shortcut`).
- **PlayStation Trophy Presentation (`src/core/nx_trophies.*`, `src/core/achievements.*`, `src/core/fullscreen_ui_trophies.inl`):**
  - Added `NXTrophies::Game::TierCounts()` and `Achievements::GetCoreAchievementSummary()`.
  - Custom PlayStation-style Platinum, Gold, Silver, and Bronze trophy emblems, total trophy banner, per-game trophy rows with regional cover matching (`FindTrophyGameEntry`) and progress bars, and trophy detail view.
- **3-Column Settings & Quick Menu (`src/core/fullscreen_ui_switch.inl`, `src/core/fullscreen_ui.cpp`):**
  - 3-column Settings screen (Main Sidebar → 8-Category Rail → Embedded DuckStation Settings Panels) with clean `LEFT`/`RIGHT` focus handoff (`ImGui::IsWindowFocused()`).
  - Extracted `DrawGameListSettingsContent()` for reuse between standalone `GameListSettings` and 3-column Settings.
  - Switch Quick Menu (`DrawPauseMenu()`): left-to-right navy gradient (`248 -> 215 -> 52`) over live paused gameplay, `DuckStation Quick Menu` + 4-color `△ ○ × □`, grouped actions (`Resume Game`, `Restart`, `Save State` / `Load State` with `Slot N`, `Slot Management`, `Game Settings`, `Graphics Settings`, `Achievements`, `Game Information`, `Exit to Menu`), cover/playtime/trophy summary card, and `(Y) Controls (X) Options (B) Back (A) Confirm` footer.

## Hardware Verification Summary (Switch OLED via `sys-autopilot`)
- **UI & Navigation:** Verified live Switch OLED screenshots against all 5 approved mockups in full-RAM mode: Home (Dark), Library (Grid & List), Recents, Achievements & Crash Team Racing Trophy Detail (`0 / 117`), 3-column Settings, and in-game Quick Menu (`LSTICK + RSTICK` over live `Batman & Robin (USA)`).
- **Themes:** Verified `DuckStation Dark`, `DuckStation Light`, and `PlayStation 30th Anniversary`, and restored active theme to `DuckStation Dark`.
- **Stock-Clock Gameplay:** Verified `Batman & Robin (USA)` running smoothly at `G/V: 59.82–60.00 | 100% (100%)` and exited cleanly through Quick Menu back to `hbmenu`.
- **Minor Known Visual Quirks (non-blocking):**
  - `ChoiceDialog` focused row highlight in `DuckStation Light` / `PlayStation 30th Anniversary` has low contrast against the light modal surface.
  - Long option text on `Emulation Speed` (`100% [60 FPS (NTSC) / 50 FPS (PAL)]`) slightly clips at the `0.48f` pill width limit.

## Switch SD State
- **Production preserved (`/switch/duckstation`):** untouched (`duckstation.nro` SHA-256 `d27e61c844b8f6189625815c83a6a511b34d1792c79fe227bf4b6a092fd61f55`).
- **Development updated (`/switch/duckstation-nx`):** deployed latest NRO (`c943ffe906a9f25abf469b4471ffd629db2701eba6a5956f7b02138889a5e3ba`).
- **Obsolete test folders cleaned up:** all 7 `/switch/duckstation-nx-test-*` directories removed only after confirming 129/129 files matched SHA-256 in `private-backups/mission1-dec03/inventory.json`.
