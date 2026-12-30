// SPDX-License-Identifier: GPL-3.0-or-later
#include "util/switch_ui_audio.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

int main()
{
  using namespace SwitchUIAudio;

  // 1. Verify BGM loop continuity & zero NaN/clipping across seam.
  std::vector<float> tail(256 * 2), head(256 * 2);
  DSP::SynthesizeBgmFrames(DSP::LOOP_FRAMES - 256, tail.data(), 256);
  DSP::SynthesizeBgmFrames(0, head.data(), 256);

  float max_amp = 0.0f;
  for (float s : tail) { assert(std::isfinite(s)); max_amp = std::max(max_amp, std::fabs(s)); }
  for (float s : head) { assert(std::isfinite(s)); max_amp = std::max(max_amp, std::fabs(s)); }
  assert(max_amp > 0.05f && max_amp < 0.95f);

  const float seam_l = std::fabs(head[0] - tail[255 * 2 + 0]);
  const float seam_r = std::fabs(head[1] - tail[255 * 2 + 1]);
  assert(seam_l < 0.06f && seam_r < 0.06f);

  // 2. Verify every SFX envelope finishes cleanly, stays finite & bounded.
  for (u8 i = 0; i < static_cast<u8>(Sfx::Count); i++)
  {
    const Sfx sfx = static_cast<Sfx>(i);
    const u32 dur = DSP::SfxDurationFrames(sfx, 48000);
    assert(dur > 500 && dur < 48000);
    bool done = false;
    float peak = 0.0f;
    for (u32 f = 0; f < dur; f++)
    {
      const float v = DSP::SampleSfx(sfx, f, 48000, &done);
      assert(std::isfinite(v));
      peak = std::max(peak, std::fabs(v));
    }
    assert(done);
    assert(peak > 0.05f && peak < 1.0f);
  }

  // 3. Verify lock-free mixer + mute settings + bounds.
  Config cfg;
  cfg.music_enabled = false;
  cfg.sfx_enabled = true;
  cfg.sfx_volume = 70;
  cfg.achievement_sfx_enabled = true;
  UpdateConfig(cfg);
  assert(!GetConfig().music_enabled && GetConfig().sfx_volume == 70);

  std::vector<s16> pcm(1024 * 2, 0);
  PlaySfx(Sfx::Confirm);
  MixOneShotSfx(pcm.data(), 1024, 48000, 2);
  int max_pcm = 0;
  for (s16 s : pcm)
    max_pcm = std::max(max_pcm, std::abs(static_cast<int>(s)));
  assert(max_pcm > 500 && max_pcm <= 32767);

  // Muted SFX must not inject audio.
  cfg.sfx_enabled = false;
  UpdateConfig(cfg);
  std::fill(pcm.begin(), pcm.end(), 0);
  PlaySfx(Sfx::Move);
  MixOneShotSfx(pcm.data(), 1024, 48000, 2);
  for (s16 s : pcm)
    assert(s == 0);

  // 4. Verify console boot synth audio energy, finite bounds, and clean end silence.
  std::vector<float> boot_buf(1024 * 2, 0.0f);
  DSP::SynthesizeBootFrames(48000 * 1, boot_buf.data(), 1024); // Phase 1 chord (1.0s)
  float boot_p1 = 0.0f;
  for (float s : boot_buf) { assert(std::isfinite(s)); boot_p1 = std::max(boot_p1, std::fabs(s)); }
  assert(boot_p1 > 0.04f && boot_p1 <= 0.98f);

  DSP::SynthesizeBootFrames(48000 * 4, boot_buf.data(), 1024); // Phase 2 FM chime (4.0s)
  float boot_p2 = 0.0f;
  for (float s : boot_buf) { assert(std::isfinite(s)); boot_p2 = std::max(boot_p2, std::fabs(s)); }
  assert(boot_p2 > 0.04f && boot_p2 <= 0.98f);

  DSP::SynthesizeBootFrames(DSP::BOOT_DURATION_FRAMES, boot_buf.data(), 256);
  for (u32 i = 0; i < 256 * 2; i++)
    assert(boot_buf[i] == 0.0f);

  StartBootAudio();
  assert(IsBootAudioActive());
  StopBootAudio();
  assert(!IsBootAudioActive());

  // 5. Verify Move SFX rapid double-trigger cooldown dedup stays safe & finite.
  cfg.sfx_enabled = true;
  UpdateConfig(cfg);
  std::fill(pcm.begin(), pcm.end(), 0);
  PlaySfx(Sfx::Move);
  PlaySfx(Sfx::Move); // suppressed within 25ms cooldown
  MixOneShotSfx(pcm.data(), 512, 48000, 2);
  int move_peak = 0;
  for (s16 s : pcm)
    move_peak = std::max(move_peak, std::abs(static_cast<int>(s)));
  assert(move_peak > 50 && move_peak <= 32767);

  std::printf("PASS ui audio DSP: seamless 32s loop (seam=%.5f/%.5f, peak=%.3f), 11 SFX envelopes, boot synth (%.3f/%.3f), mixer & mute\n",
              seam_l, seam_r, max_amp, boot_p1, boot_p2);
  return 0;
}
