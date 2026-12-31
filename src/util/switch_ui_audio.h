// SPDX-License-Identifier: GPL-3.0-or-later
// Original procedural UI audio engine for DuckStation-NX.
// Zero copyrighted samples or melodies; all audio is synthesized in real time.
#pragma once

#include "common/types.h"
#include <cstddef>

namespace SwitchUIAudio {

enum class Sfx : u8
{
  Move,
  Confirm,
  Back,
  Open,
  Close,
  ToggleOn,
  ToggleOff,
  Invalid,
  Success,
  Trophy,
  Platinum,
  Count
};

struct Config
{
  bool music_enabled = true;
  u32 music_volume = 50; // 0..100
  bool sfx_enabled = true;
  u32 sfx_volume = 65;   // 0..100
  bool achievement_sfx_enabled = true;
};

// Pure-C++ DSP core (shared between Switch runtime and host unit tests).
namespace DSP {

inline constexpr u32 SAMPLE_RATE = 48000;
inline constexpr u32 LOOP_SECONDS = 32;
inline constexpr u32 LOOP_FRAMES = SAMPLE_RATE * LOOP_SECONDS;
inline constexpr u32 BOOT_DURATION_FRAMES = SAMPLE_RATE * 6 + SAMPLE_RATE / 5; // 6.2s

void SynthesizeBgmFrames(u64 start_frame, float* out_stereo_lr, u32 frames);
void SynthesizeBootFrames(u64 start_frame, float* out_stereo_lr, u32 frames);
float SampleSfx(Sfx sfx, u32 sample_idx, u32 sample_rate, bool* out_done);
u32 SfxDurationFrames(Sfx sfx, u32 sample_rate);

} // namespace DSP

void Initialize(const Config& config);
void Shutdown();
void UpdateConfig(const Config& config);
Config GetConfig();

// Safe Nintendo Switch audren handoff between dashboard UI and PS1 gameplay.
void SuspendForGame();
void ResumeAfterGame();
bool IsSuspendedForGame();

// Queue a subtle UI or achievement sound effect (lock-free, safe from any thread).
void PlaySfx(Sfx sfx);

// Console startup boot sequence audio (ducks Glass Horizon BGM until finished or skipped).
void StartBootAudio();
void StopBootAudio();
bool IsBootAudioActive();

// Mix active one-shot SFX into an interleaved s16 PCM buffer (used by SwitchAudioStream).
// Idle fast-path is a single relaxed atomic check.
void MixOneShotSfx(s16* pcm_interleaved, u32 frames, u32 sample_rate, u32 channels);

} // namespace SwitchUIAudio
