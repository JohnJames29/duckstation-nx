# DuckStation-NX Audio Assets & Licensing

All dashboard background music and navigation sound effects in DuckStation-NX are **100% original real-time procedural DSP compositions** implemented in [`src/util/switch_ui_audio.cpp`](../src/util/switch_ui_audio.cpp).

No external audio recordings, samples, copyrighted melodies, PlayStation BIOS chimes, or third-party music assets are bundled for the Switch UI audio engine.

## Included Procedural Audio

- **Background theme:** *"Glass Horizon"* (original 32-second seamless stereo ambient loop at 48 kHz).
  - Chord progression: `Dmaj9 -> Bm9 -> Gmaj9 -> A13sus4` with cycle-quantized harmonic partials so the loop wraps mathematically with zero click or discontinuity.
  - Gentle stereo breathing LFO and glassy shimmer overtone pad.
  - Smooth fade-in on startup, automatic fade/suspend on game launch (`SwitchUIAudio::SuspendForGame()`), and clean resume on return to the dashboard (`SwitchUIAudio::ResumeAfterGame()`).
- **Navigation sound effects:**
  - `Move`, `Confirm`, `Back`, `Open`, `Close`, `ToggleOn`, `ToggleOff`, `Invalid`, `Success`, `Trophy`, and `Platinum`.
  - Polyphonic 4-voice lock-free mixing with voice stealing, rapid-scroll move debounce, and soft limiting.
  - During gameplay and the in-game Quick Menu, `SwitchAudioStream::AudioThread` mixes active one-shot SFX with a single relaxed atomic check when idle (zero overhead when silent).

## License

- Copyright (c) DuckStation-NX contributors.
- Released under the same license as DuckStation-NX (`GPL-3.0-or-later`).
