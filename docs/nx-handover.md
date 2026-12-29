# DuckStation-NX Handover — Complete Visual Redesign

- **Branch:** `nx-modernization` (repo: `c:\github\PS1 Emulator for Switch\duckstation`)
- **Prior v1 Backup:** Git branch `backup/nx-v1-5caaef4` (`5caaef4`) | binary backup `private-backups/v1-5caaef4/duckstation.nro` (SHA-256 `3073afd7408b99480ac5aa940656f9a1ab2c4c1fccc194f55e62e6968a616a02`)
- **Production Install (UNTOUCHED):** `/switch/duckstation/duckstation.nro` — SHA-256 `d27e61c844b8f6189625815c83a6a511b34d1792c79fe227bf4b6a092fd61f55` (`26,217,289` bytes)
- **Dev Install (Verified on Switch OLED):** `/switch/duckstation-nx/duckstation.nro`
  - **Build SHA-256:** `d9f44981c9baf90e68a9baed13856d6de6272ec70ac3519b1bc9196e9f6772ea`
  - **Build Size:** `26,954,729` bytes
  - **RomFS Assets (`data/resources/nx/`):** `controllers/` (4 PNGs), `prompts/` (25 PNGs + `KENNEY_LICENSE.txt`), `trophies/` (5 PNGs)

## What Changed (Complete Redesign from Hand-Drawn Sketches)
1. **Top Pill Navigation & Zero Sidebar (`src/core/fullscreen_ui_switch.inl`):**
   - Removed vertical sidebar and permanent right-hand Library inspector.
   - Stationary centered floating rounded Top Pill Nav (`Home`, `Library`, `Recents`, `Achievements`, `Settings`) flanked by Kenney `L`/`R` icons with gliding highlight pill, `L`/`R` global switching, D-pad/stick navigation, and direct touch tapping.
2. **Full-Screen Ambient Rotating PS Symbols:**
   - 22 barely visible floating/rotating `△ ○ × □` symbols distributed across the full 1280×720 canvas (respects `NXAnimateSymbols` and `NXReduceAnimations`).
3. **Disc-Based Home, Library & Recents:**
   - 5-column circular PS1 disc grid using hardware-accelerated 48-segment textured annulus (`NXUIAssets::DrawTexturedDisc`) with real transparent spindle hole, clear polycarbonate clamping ring, diagonal sheen, favorite jewel, and center-square UV cropping.
   - Custom disc artwork override lookup: `EmuFolders::Covers/discs/<title or serial>.{png,jpg,jpeg,webp}` with fallback to cover art. Added **Import Disc Art...** with circular disc + spindle hole guide in `src/core/fullscreen_ui_artwork.inl`.
   - **Spin-to-Launch:** Smooth 0.42s accelerating disc spin into authentic Sony PS1 BIOS startup (instant when `Reduce Animations` is enabled).
   - **Compact Contextual Game Options Panel beside selected disc:** Triggered by `X` (or touch `Options`), auto-flips left/right cleanly inside screen bounds (col 0 & col 4 verified), clamps `py >= 118` to clear header subtitle, unlocks `GameList::GetLock()` prior to action dispatch, and restores exact disc focus on dismiss.
4. **Achievements (`src/core/fullscreen_ui_trophies.inl` & `src/util/imgui_fullscreen.cpp`):**
   - Full-width 5-column horizontal summary (`100% Complete`, `Platinum`, `Gold`, `Silver`, `Bronze`) rendered with bespoke 3D sculpted PlayStation-inspired trophy PNGs.
   - Inline source pills (`Local`, `Account`, `Unofficial`, `Setup`), circular mini-disc game rows, and sculpted trophy PNG fallback in unlock toast notifications.
5. **Settings & Quick Menu:**
   - 10-category frosted rail under stationary Top Pill Nav with anchored dropdown menus beneath selected value pills (`src/core/fullscreen_ui_switch.inl`).
   - Redesigned in-game Quick Menu (`src/core/fullscreen_ui.cpp` `DrawPauseMenu`) with frosted floating dock, spinning circular PS1 disc game info card, realistic Switch hardware controllers, and theme-tinted Kenney Switch prompts.
6. **Three Redesigned Themes (`src/util/imgui_fullscreen.cpp` `SetTheme`):**
   - **DuckStation Dark:** Obsidian OLED (`#0A0D14` bg, `#141A26` surface, `#3B82F6` accent)
   - **DuckStation Light:** Nordic Mist Light Grey (`#D8DDE5` bg, `#E8ECF1` surface, no pure white)
   - **PlayStation 30th Anniversary:** 1994 Heritage Grey (`#C9CAC4` bg, `#DCDDD7` surface, 4-color heritage accents & `PS 30th` watermark)
7. **Preserved Systems:**
   - All existing emulator features, saves, memory cards, RetroAchievements/local trophy store, Cheat Manager, SteamGridDB v2 + local artwork + Adjust Image, HOME Forwarders, and procedural UI audio (*"Glass Horizon"* BGM + 11 SFX with safe `audren` handoff).

## Verification Results
- **Host Tests (5/5 PASSED):** `test-nx-achievements.sh`, `test-nx-artwork.sh`, `test-nx-audio.sh`, `test-nx-cards.sh`, `test-nx-dashboard.sh`.
- **Switch OLED Hardware QA (`d9f44981...`, stock clocks):**
  - Verified **Dark** (Home seamless backdrop + 2-line shelf titles + no scrollbar stub, Library 5-col discs + centered titles, Contextual Options col 0 right & col 4 left flip, Achievements 5-col sculpted trophies, Settings + anchored Theme dropdown, Spin-to-Launch -> Sony PS1 BIOS 59.82 FPS / 100%, live *Batman & Robin* gameplay, redesigned Quick Menu dock, clean Exit back to Dashboard with play time persisted `00:31:32 -> 00:37:21` and clean `audren` handoff).
  - Verified **Light Grey** (Settings, Home, Library, Achievements) with razor-sharp charcoal Kenney Switch prompts.
  - Verified **PlayStation 30th Anniversary** (Settings, Home, Library) with 4-color heritage ribbons and `PS 30th` watermark.

## Asset Licensing & Docs
- Visual assets: [`docs/nx-visual-assets.md`](nx-visual-assets.md) (Kenney Input Prompts v1.5A CC0 1.0, generated realistic Switch controller renders, generated 3D PlayStation-inspired trophy renders).
- Audio assets: [`docs/nx-audio-assets.md`](nx-audio-assets.md) (original procedural *"Glass Horizon"* ambient loop + 11 SFX).

## Manual Checks Remaining (Cannot Be Automated via `sys-autopilot`)
- Physical handheld touchscreen swiping, dragging inside `Adjust Image`, and direct tap switching with controller.
- 1080p docked TV output verification.
- Multi-controller physical pairing (2–4 Joy-Con / single horizontal Joy-Con / handheld indicator live swap).
