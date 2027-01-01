# DuckStation-NX Visual Assets & Licensing

All visual assets shipped under `data/resources/nx/` are packed into `romfs:/resources/nx/`.

## 1. Nintendo Switch Button Prompts (`data/resources/nx/prompts/`)
- **Source:** Official **Kenney Input Prompts (v1.5A)** — Nintendo Switch `Double` (128x128 PNG) pack (`https://kenney.nl/assets/input-prompts`).
- **License:** **CC0 1.0 Universal (Public Domain)** — see `data/resources/nx/prompts/KENNEY_LICENSE.txt`.
- **Files included (29 PNGs):**
  - Filled: `switch_button_a.png`, `switch_button_b.png`, `switch_button_x.png`, `switch_button_y.png`, `switch_button_plus.png`, `switch_button_minus.png`, `switch_button_l.png`, `switch_button_r.png`, `switch_button_sl.png`, `switch_button_sr.png`, `switch_button_zl.png`, `switch_button_zr.png`, `switch_dpad.png`, `switch_dpad_all.png`, `switch_stick_l.png`, `switch_stick_r.png`, `switch_stick_l_press.png`, `switch_stick_r_press.png`
  - Outline: `switch_button_a_outline.png`, `switch_button_b_outline.png`, `switch_button_x_outline.png`, `switch_button_y_outline.png`, `switch_button_plus_outline.png`, `switch_button_minus_outline.png`, `switch_button_l_outline.png`, `switch_button_r_outline.png`, `switch_button_sl_outline.png`, `switch_button_sr_outline.png`, `switch_dpad_none.png`

## 2. Nintendo Switch Controller Outline Indicators (`data/resources/nx/controllers/`)
- **Origin:** Directly traced hollow outline vector geometry converted to 8x box-antialiased RGBA PNGs at exact 1:1 native 720p and 1080p pixel metrics (no solid fills or containers; theme-adaptive outline polarity and actual Joy-Con colors where reported by Horizon OS).
- **Files included (16 PNGs):**
  - 720p: `pro_outline_720.png`, `pair_left_outline_720.png`, `pair_right_outline_720.png`, `horiz_left_outline_720.png`, `horiz_right_outline_720.png`, `handheld_tablet_outline_720.png`, `handheld_left_outline_720.png`, `handheld_right_outline_720.png`
  - 1080p: `pro_outline_1080.png`, `pair_left_outline_1080.png`, `pair_right_outline_1080.png`, `horiz_left_outline_1080.png`, `horiz_right_outline_1080.png`, `handheld_tablet_outline_1080.png`, `handheld_left_outline_1080.png`, `handheld_right_outline_1080.png`
- **Usage:** Bottom-left connected controller indicators mapped live to `SwitchInputSource::PhysicalStyle(player)` with native Switch-style P1-P8 LED strips.

## 3. PlayStation-Inspired Trophy Illustrations (`data/resources/nx/trophies/`)
- **Origin:** Original bespoke 3D metallic chalice renders generated specifically for DuckStation-NX (chroma-keyed, despilled, tightly cropped, and downsampled to `160x160` RGBA PNGs).
- **Files included (5 PNGs):** `trophy_complete.png` (100% completion mastery), `trophy_platinum.png`, `trophy_gold.png`, `trophy_silver.png`, `trophy_bronze.png`.
- **Usage:** Achievements horizontal summary, game trophy collections, detail views, and metallic unlock toast notifications.

## 4. Audio Assets
See [nx-audio-assets.md](nx-audio-assets.md) for *"Glass Horizon"* background music and UI SFX documentation (100% original pure-C++ procedural DSP synthesis).
