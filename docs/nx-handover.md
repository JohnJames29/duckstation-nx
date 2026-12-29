# DuckStation-NX Handover — Interaction, Animation & Modal Focus Fixes

- **Branch:** `nx-modernization` (repo: `c:\github\PS1 Emulator for Switch\duckstation`)
- **Prior Checkpoints:** `5caaef4` (v1 backup branch `backup/nx-v1-5caaef4`), `52b2250` (complete visual redesign), `71460ae` (UI polish & navigation overhaul), `662a07c` (touch gestures, modal stack & popup nav), `324381d` (calm multidirectional ambient drift)
- **Production Install (UNTOUCHED):** `/switch/duckstation/duckstation.nro` — SHA-256 `d27e61c844b8f6189625815c83a6a511b34d1792c79fe227bf4b6a092fd61f55` (`26,217,289` bytes)
- **Dev Install (Deployed & Hash-Verified):** `/switch/duckstation-nx/duckstation.nro`
  - **Build SHA-256:** `57f0f643fca2d92d0e227fb4a3b071c40078b90708916bb78885c5418fe6e2b1`
  - **Build Size:** `27,024,361` bytes

## Root Causes & Fixes (from `71460ae`)
1. **Touchscreen Gesture Recognition (`src/util/switch_touch_gesture.h`, `src/util/switch_input_source.{h,cpp}`, `src/core/fullscreen_ui_switch.inl`, `src/core/fullscreen_ui_artwork.inl`):**
   - **Root cause:** Previous `UpdateTouch()` emitted `MouseDown` immediately on touch-down before distinguishing tap vs drag, causing ImGui to latch/activate discs underneath while scrolling.
   - **Fix:** Added pure `SwitchTouchGesture` state machine (`Idle`, `Pending`, `Dragging`, `LongPressed`; `kLongPressSeconds = 0.48`, `kBaseDragThreshold = 14.0f`, `kBaseWheelUnit = 30.0f`, `kMomentumDecay = 6.5f`). Defers 2-frame tap (`MouseDown` -> `MouseUp` -> park) strictly until lift from `Pending`. Movement `>= 14px` transitions to `Dragging`, permanently cancels pending tap/long-press, emits smooth scroll deltas with exponential momentum decay, and never clicks on lift. Long-press (`>= 0.48s`) triggers contextual game options once with zero click on lift. Wired `ConsumeTouchLongPress` on Library/Recents/Home hero disc, hover suppression while dragging, and `ConsumeTouchDragDelta` for `Adjust Image` pan.
   - Also cleared touch gesture state and atomic flags (`s_touch_*`) cleanly on Switch applet focus loss and removed stale `m_touch_park_frames` references.

2. **Calm Multidirectional Ambient Background (`src/core/nx_lava_background.h`, `src/core/fullscreen_ui_switch.inl`, `src/core/fullscreen_ui.cpp`):**
   - **Root cause:** Prior upward lava-lamp drift (`-26..-62 px/s`) and `9.8%–16.2%` alpha were too energetic and prominent behind menus; earlier live `settings.ini` also carried stale `Main/NXAnimateSymbols = false`.
   - **Fix:** Migrated config key to `Main/NXAmbientBackground` (default `true`). Replaced upward motion with calm 2D `4x3` cell-balanced drifting (`24` `xorshift32` particles, live `CellForPos` `LeastPopulatedSector()` respawn, uniform cell spawning, random 360° heading at `2.8–7.2 px/s`, gentle perpendicular micro-wander, minimal rotation `±0.015–0.055 rad/s`, fixed radii `16–30px` with no pulsing, `18–36s` lifetimes, randomized `fade_in_frac 0.24–0.36` / `fade_out_frac 0.26–0.40`, smooth border fade, base `peak_alpha 0.032–0.078`, thin `1.75px` scaled stroke, softened dark corner wash).
   - **Per-theme hardware-tuned opacity & tint:**
     - **DuckStation Dark:** `theme_mult = 0.92f`, `ImVec4(0.76f, 0.83f, 0.95f)` (~3.0%–7.2% peak).
     - **DuckStation Light:** `theme_mult = 1.18f`, `ImVec4(0.14f, 0.20f, 0.30f)` (~3.8%–9.2% alpha, matching perceived subtlety on `#D8DDE5`).
     - **PlayStation 30th Anniversary:** `theme_mult = 1.32f`, `ImVec4(0.16f, 0.17f, 0.19f)` (~4.2%–10.3% alpha, matching perceived subtlety on `#C9CAC4`).

3. **Centralized Exclusive Modal Input Stack & `BeginChild` Lockout (`src/core/nx_dashboard_navigation.h`, `src/core/fullscreen_ui_switch.inl`, `src/core/fullscreen_ui_trophies.inl`, `src/core/fullscreen_ui_cheats.inl`, `src/core/fullscreen_ui_artwork.inl`):**
   - **Root cause:** `DrawDiscContextMenu()` drew onto `ImGui::GetForegroundDrawList()` without opening a focused ImGui window, leaving `GImGui->NavWindow` stuck on `"library-discs"` `BeginChild` (which also lacked `NoNav | NoInputs | NoScrollWithMouse`).
   - **Fix:** Added `ModalLayer`, `ModalState`, `TopLayer()`, `LayerHasInput()`. Upgraded `DrawDiscContextMenu()` to a topmost focused window (`##nx-disc-context` with `FocusWindow`, `NavMoveRequestCancel`, dimmer backdrop, click-catcher, `InvisibleButton` rows), added `s_ctx_guard` 1-frame close guard and exact `saved_selected_path` / `saved_grid_idx` / `saved_scroll_y` restore. Applied `ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse` to all `BeginChild` windows when overlays are active (`library-discs`, `DrawDiscShelf`, `DrawDashboardSettings`, Trophy details/collections, `nx-cheat-list`, `nx-sgdb-results`, `nx-fwd-list`).

4. **Live Hardware Regression Fixes Discovered & Verified in This Session:**
   - **`ChoiceDialog` / `+ Menu` / Anchored Dropdown D-pad Freeze (`src/core/fullscreen_ui_switch.inl`):** `if (AnyOverlayActive()) ImGui::NavMoveRequestCancel();` ran before `ImGuiFullscreen::EndLayout()`, canceling D-pad nav requests queued inside `DrawChoiceDialog()`. Changed to `if (!s_modal_blocked && (s_ctx_blocked || !s_launching_path.empty())) ImGui::NavMoveRequestCancel();` so ImGui modals receive full D-pad nav while background remains locked.
   - **Long Cheat Description Clipping (`src/core/fullscreen_ui_cheats.inl`):** Added width-measured `"..."` ellipsis truncation (`max_title_w = main_w - pad_x - LayoutScale(98.0f)`) and widened clip margin to `LayoutScale(96.0f)`.

5. **Native Console Startup Screen (Clean Dual BIOS -> OLED, No CRT Effects) (`src/core/nx_startup_screen.h`, `src/util/switch_ui_audio.{h,cpp}`, `src/core/fullscreen_ui.cpp`, `src/core/fullscreen_ui_switch.inl`):**
   - Replaced the legacy circular splash with a native C++/ImGui port of the approved DuckStation Console Boot Sequence (CRT effects removed per user request: no scanlines, no vignette, no glass sheen/flicker, no phosphor wake line, no raster squeeze, no text halo, no wake sweep whine).
   - **Phase 1 (`0.00–3.55s`):** Clean fade from black into silky 4-quadrant GPU light-grey gradient (`#F7F7F9 -> #F0F1F5 -> #E6E7EC`, zero banding), corner brackets, `DS-BIOS • REV 1.0` (crisp vector dot replacing missing bullet glyph in RobotoMono), exact 30° isometric 9-layer 3D voxel duck assembly + `2.35s` twin eye blink, tracked heavy `"DUCKSTATION"` wipe + faded rule + orange pip + `"PS1 EMULATION SYSTEM // BIOS 1.0"`.
   - **Transition (`3.55–3.72s`):** Crisp white sync flash.
   - **Phase 2 (`3.72–5.80s`):** Pure `#000000` pitch-black OLED lockup, subtle floor shadow, concentric amber/orange isometric diamond shockwaves, duck impact punch/shimmer (square-clipped gloss quad removed after live capture caught a corner triangle), crisp white `"DuckStation"` / `"PS1 EMULATION ENGINE"`, bottom footer (`DUCKSTATION • 32-BIT EMULATION SYSTEM` / `OPEN SOURCE SOFTWARE • READY` + blinking amber square), smooth fade into Home (`5.80–6.20s`). Skippable after `0.18s`; reduced-motion mode (`1.45s`) supported.
   - **Procedural Boot Audio (`SwitchUIAudio::DSP::SynthesizeBootFrames`):** Power click/thump, Phase 1 analog power chord, 10 voxel pop foley tones, Phase 2 bass punch + 2:1 FM glass chime chord, READY confirm ping; ducks `Glass Horizon` BGM until finished or skipped. Authentic PS1 BIOS game boot is untouched.

## Verification Results
- **Host Test Suites (5/5 PASS):**
  - `scripts/test-nx-dashboard.sh`: **PASS 163 checks** (Settings tiles, `ModalGuard`, `ModalStack`, `BeginChild` lockout, `BeginPopupModal` D-pad regression, L/R TopNav, Contextual panel placement, `SwitchTouchGesture`, calm multidirectional `NXLavaBackground`, `NXStartupScreen` phases & iso projection bounds)
  - `scripts/test-nx-artwork.sh`: **PASS** (Fill/Fit aspect preservation, pan/zoom clamp, key mask, JSON parsers, batch policy)
  - `scripts/test-nx-audio.sh`: **PASS** (seamless 32s loop `seam=0.01140/0.01302`, `peak=0.366`, 11 SFX envelopes, boot synth `0.231/0.428`, mixer & mute)
  - `scripts/test-nx-cards.sh`: **PASS** (save, multi-block import/export, duplicate names, icons, integrity, stale writes, backup/restore)
  - `scripts/test-nx-achievements.sh`: **PASS** (`66` real rcheevos/local store checks, trophy tier boundaries, `19` batch-download checks, `34` support-report/redaction checks, compatibility fixtures, trace replay)
- **Live Switch OLED Verification (`sys-autopilot`, full-RAM Sphaira launch of `57f0f643...`):**
  - **Clean non-CRT startup screen:** Phase 1 light-grey BIOS (`steps/3679`) verified smooth zero-banding gradient, crisp vector dot (`DS-BIOS • REV 1.0`), all 9 voxel duck parts, heavy `"DUCKSTATION"` + orange pip, zero CRT. Phase 2 pitch-black OLED (`steps/3760`) verified pure `#000000` canvas, zero corner-triangle artifact, crisp duck + floor shadow, `"DuckStation"` / `"PS1 EMULATION ENGINE"`, bottom footer with crisp vector dots & blinking amber square, seamless fade to Home (`steps/3764`).
  - **Calm multidirectional ambient background (3 themes verified on `1f14e55c...`):**
    - **Dark OLED (`0.92f`):** Sequential Home frames (`steps/3483`, `3487`) + Library (`3490`) confirm ultra-slow multidirectional drift, minimal rotation, distinct whisper-faint opacities, balanced coverage, zero glow.
    - **DuckStation Light (`1.18f`):** Verified on Library (`steps/3545`) — delicate matching presence across `#D8DDE5`.
    - **PlayStation 30th Anniversary (`1.32f`):** Verified on Home (`steps/3542`) — balanced, subtle presence across `#C9CAC4`, restored Dark OLED (`steps/3548`).
  - **Exclusive contextual menu & nested modal lockout:** `UP` from Library top row focuses `Title (A-Z)` sort pill (never enters Top Pill Nav). `X` on `Batman & Robin` opens contextual panel beside disc (`B Close | A Select`). `DOWN` x3 advances highlight to `Mods & Cheats` while `Batman & Robin` remains completely frozen. `R` while open does NOT switch tabs. Opening nested `Mods & Cheats` modal + `DOWN` x3 moves to `Infinite Coins` with `R` blocked and Library frozen; `B` restores `Batman & Robin` without launching.
  - **`+ Menu` D-pad fix:** `+` opens anchored above bottom-right prompt; `DOWN` x2 visibly highlights `Connect Controllers` while Library stays frozen and `R` stays blocked (`steps/3358`).
  - **`Mods & Cheats` ellipsis fix:** Long row 7 description ends cleanly with `"..."` before `OFF` badge (`steps/3362`).
  - **Settings & Themes:** Anchored `Theme` dropdown renders sharply below setting (`steps/3366`). Verified **DuckStation Light** (Nordic Mist light grey, `steps/3370`), **PlayStation 30th Anniversary** (heritage grey + PS1 diagonal stripes, `steps/3374`), and restored **DuckStation Dark** OLED (`steps/3378`). Spot-checked `Recents`, `Achievements` (3D sculpted trophies), and `Personalization`.
  - **In-Game Quick Menu & Modernized Settings:** Launched `Pink Panther - Pinkadelic Pursuit` (stock-clock `G: 24.87 | V: 49.74 | 100% (100%)` PAL full speed). Opened Quick Menu (`LSTICK`+`RSTICK`): long title displays cleanly on 1 line with zero clock/metadata overlap and rotating disc (`steps/3394`, `3406`). Opened `Per-Game Settings` -> `Graphics & Perf`: unified modern Switch Settings shell, no legacy desktop top icon bar, uniform dimming, ASCII `-` overrides banner (`steps/3398`). Cleanly exited without saving back to Home (`steps/3419`).
  - **Production install untouched:** Re-verified `/switch/duckstation/duckstation.nro` SHA-256 unchanged.

## Manual Physical Touch Verification Checklist
`sys-autopilot` cannot inject physical capacitive touch events; perform these quick checks in handheld mode:
1. **Tap:** Single tap on a disc in Home, Library, and Recents selects/launches cleanly.
2. **Drag-scroll:** Vertical swipe/drag in Library, Recents, Settings, and Achievements scrolls smoothly without selecting or launching any item underneath on finger lift.
3. **Momentum:** Quick vertical flick in Library/Settings continues scrolling smoothly and decelerates naturally; no accidental click when stopping.
4. **Long-press:** Hold finger stationary on a disc for `>= 0.48s` — contextual options menu opens once beside the disc and does NOT launch the game on lift. Moving finger `>= 14px` before `0.48s` switches to drag-scroll and cancels long-press.
5. **Adjust Image pan:** Dragging inside the preview rectangle in `Artwork -> Adjust Image` pans artwork smoothly without triggering underlying UI elements.
6. **Modal touch dismiss:** Tapping outside the contextual options panel or anchored dropdown dismisses it without activating underlying discs or tabs.
