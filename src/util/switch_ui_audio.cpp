// SPDX-License-Identifier: GPL-3.0-or-later
// Original procedural ambient dashboard soundtrack ("Glass Horizon") and UI SFX.
#include "switch_ui_audio.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

#ifdef __SWITCH__
#include "common/log.h"
#include <cstdlib>
#include <switch.h>
Log_SetChannel(SwitchUIAudio);
#endif

namespace SwitchUIAudio {
namespace {

constexpr float TWO_PI = 6.28318530717958647692f;

// Original 4-chord nostalgic ambient progression: Dmaj9 -> Bm9 -> Gmaj9 -> A13sus4.
// Frequencies quantized to integer cycles over 8s bars guarantee zero-click 32s wrap.
struct Chord
{
  std::array<float, 5> hz;
  float shimmer_hz;
};

constexpr std::array<Chord, 4> kProgression = {{
  {{{146.875f, 220.000f, 277.125f, 329.625f, 369.994f}}, 587.375f}, // Dmaj9
  {{{123.500f, 185.000f, 220.000f, 277.125f, 293.625f}}, 493.875f}, // Bm9
  {{{98.000f, 146.875f, 185.000f, 220.000f, 246.875f}}, 587.375f},  // Gmaj9
  {{{110.000f, 164.875f, 196.000f, 246.875f, 293.625f}}, 659.250f}, // A13sus4
}};

float QuantizeCycleHz(float hz, float period_sec)
{
  const float cycles = std::round(hz * period_sec);
  return std::max(1.0f, cycles) / period_sec;
}

float SmoothStep(float t)
{
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

struct SfxVoice
{
  std::atomic<u32> active{0}; // 0 = free, else 1 + static_cast<u32>(Sfx)
  std::atomic<u32> sample_pos{0};
  std::atomic<u64> stamp{0};
};

constexpr size_t kMaxVoices = 4;
std::array<SfxVoice, kMaxVoices> s_voices;
std::atomic<u32> s_active_hint{0};
std::atomic<u64> s_voice_counter{1};
std::atomic<u64> s_last_move_stamp{0};
std::atomic<s64> s_last_move_ns{0};

std::atomic<bool> s_music_enabled{true};
std::atomic<float> s_music_volume{0.50f};
std::atomic<bool> s_sfx_enabled{true};
std::atomic<float> s_sfx_volume{0.65f};
std::atomic<bool> s_ach_sfx_enabled{true};
std::atomic<bool> s_suspended_for_game{false};
std::atomic<bool> s_initialized{false};
std::atomic<bool> s_boot_audio_active{false};
std::atomic<u64> s_boot_frame_cursor{0};

bool IsAchievementSfx(Sfx sfx)
{
  return sfx == Sfx::Trophy || sfx == Sfx::Platinum;
}

void MixVoicesInternal(float* out_lr_add, u32 frames, u32 sample_rate, float sfx_gain, float ach_gain)
{
  if (s_active_hint.load(std::memory_order_relaxed) == 0)
    return;

  bool any_left = false;
  for (auto& voice : s_voices)
  {
    const u32 encoded = voice.active.load(std::memory_order_relaxed);
    if (encoded == 0)
      continue;

    const Sfx sfx = static_cast<Sfx>(encoded - 1);
    const float gain = IsAchievementSfx(sfx) ? ach_gain : sfx_gain;
    u32 pos = voice.sample_pos.load(std::memory_order_relaxed);
    bool done = false;

    for (u32 i = 0; i < frames; i++)
    {
      const float s = DSP::SampleSfx(sfx, pos, sample_rate, &done) * gain;
      out_lr_add[i * 2 + 0] += s;
      out_lr_add[i * 2 + 1] += s;
      pos++;
      if (done)
        break;
    }

    if (done)
    {
      voice.active.store(0, std::memory_order_relaxed);
      voice.sample_pos.store(0, std::memory_order_relaxed);
    }
    else
    {
      voice.sample_pos.store(pos, std::memory_order_relaxed);
      any_left = true;
    }
  }

  if (!any_left)
    s_active_hint.store(0, std::memory_order_relaxed);
}

#ifdef __SWITCH__
std::mutex s_lifecycle_mutex;
AudioDriver s_ui_driver{};
u8* s_ui_mem_pool = nullptr;
Thread s_ui_thread{};
std::atomic<bool> s_ui_thread_running{false};
std::atomic<bool> s_ui_thread_stop{false};
u32 s_ui_frames_per_buf = 960; // 20 ms at 48kHz
u64 s_bgm_frame_cursor = 0;
float s_bgm_fade = 0.0f;

void UIAudioThread(void*)
{
  AudioDriverWaveBuf bufs[2]{};
  for (int i = 0; i < 2; i++)
  {
    bufs[i].data_pcm16 = reinterpret_cast<s16*>(s_ui_mem_pool);
    bufs[i].size = s_ui_frames_per_buf * 2 * sizeof(s16);
    bufs[i].start_sample_offset = i * s_ui_frames_per_buf;
    bufs[i].end_sample_offset = bufs[i].start_sample_offset + s_ui_frames_per_buf;
  }

  std::array<float, 960 * 2> mix{};
  s_bgm_fade = 0.0f;

  while (!s_ui_thread_stop.load(std::memory_order_relaxed))
  {
    AudioDriverWaveBuf* refill = nullptr;
    for (int i = 0; i < 2; i++)
    {
      if (bufs[i].state == AudioDriverWaveBufState_Free || bufs[i].state == AudioDriverWaveBufState_Done)
      {
        refill = &bufs[i];
        break;
      }
    }

    if (refill)
    {
      const bool music_on = s_music_enabled.load(std::memory_order_relaxed);
      const float music_target = music_on ? s_music_volume.load(std::memory_order_relaxed) : 0.0f;
      const float sfx_gain = s_sfx_enabled.load(std::memory_order_relaxed) ?
                               s_sfx_volume.load(std::memory_order_relaxed) :
                               0.0f;
      const float ach_gain = s_ach_sfx_enabled.load(std::memory_order_relaxed) ?
                               std::max(0.55f, s_sfx_volume.load(std::memory_order_relaxed)) :
                               0.0f;

      const bool boot_active = s_boot_audio_active.load(std::memory_order_relaxed);
      if (boot_active)
      {
        const u64 cur = s_boot_frame_cursor.load(std::memory_order_relaxed);
        const bool audio_on = music_on || s_sfx_enabled.load(std::memory_order_relaxed);
        const float boot_gain = audio_on ? std::max(s_music_volume.load(std::memory_order_relaxed),
                                                    s_sfx_volume.load(std::memory_order_relaxed)) :
                                           0.0f;
        if (boot_gain > 0.001f)
        {
          DSP::SynthesizeBootFrames(cur, mix.data(), s_ui_frames_per_buf);
          for (u32 i = 0; i < s_ui_frames_per_buf * 2; i++)
            mix[i] *= boot_gain * 0.78f;
        }
        else
        {
          std::fill(mix.begin(), mix.end(), 0.0f);
        }
        const u64 next = cur + s_ui_frames_per_buf;
        if (next >= DSP::BOOT_DURATION_FRAMES)
          s_boot_audio_active.store(false, std::memory_order_relaxed);
        s_boot_frame_cursor.store(next, std::memory_order_relaxed);
        s_bgm_fade = 0.0f;
      }
      else if (music_target > 0.001f || s_bgm_fade > 0.001f)
      {
        DSP::SynthesizeBgmFrames(s_bgm_frame_cursor, mix.data(), s_ui_frames_per_buf);
        s_bgm_frame_cursor = (s_bgm_frame_cursor + s_ui_frames_per_buf) % DSP::LOOP_FRAMES;
        for (u32 i = 0; i < s_ui_frames_per_buf; i++)
        {
          s_bgm_fade += (music_target - s_bgm_fade) * 0.00018f;
          mix[i * 2 + 0] *= s_bgm_fade * 0.58f;
          mix[i * 2 + 1] *= s_bgm_fade * 0.58f;
        }
      }
      else
      {
        std::fill(mix.begin(), mix.end(), 0.0f);
      }

      MixVoicesInternal(mix.data(), s_ui_frames_per_buf, DSP::SAMPLE_RATE, sfx_gain * 0.42f, ach_gain * 0.50f);

      s16* out = reinterpret_cast<s16*>(s_ui_mem_pool) + refill->start_sample_offset * 2;
      for (u32 i = 0; i < s_ui_frames_per_buf * 2; i++)
      {
        // Gentle soft-limiter guarantees zero harsh clipping.
        const float clamped = std::tanh(mix[i]);
        out[i] = static_cast<s16>(std::clamp(clamped * 32767.0f, -32767.0f, 32767.0f));
      }

      armDCacheFlush(out, refill->size);
      audrvVoiceAddWaveBuf(&s_ui_driver, 0, refill);
      audrvVoiceStart(&s_ui_driver, 0);
    }

    audrvUpdate(&s_ui_driver);
    audrenWaitFrame();
  }
}

void StartUIAudrenLocked()
{
  if (s_ui_thread_running.load(std::memory_order_relaxed))
    return;

  static const AudioRendererConfig ar_config = {
    .output_rate = AudioRendererOutputRate_48kHz,
    .num_voices = 2,
    .num_effects = 0,
    .num_sinks = 1,
    .num_mix_objs = 1,
    .num_mix_buffers = 2,
  };
  Result rc = audrenInitialize(&ar_config);
  if (R_FAILED(rc))
  {
    Log_WarningPrintf("SwitchUIAudio: audrenInitialize failed: 0x%08X", rc);
    return;
  }

  rc = audrvCreate(&s_ui_driver, &ar_config, 2);
  if (R_FAILED(rc))
  {
    audrenExit();
    Log_WarningPrintf("SwitchUIAudio: audrvCreate failed: 0x%08X", rc);
    return;
  }

  u32 pool_size = s_ui_frames_per_buf * 2 * sizeof(s16) * 2;
  pool_size = (pool_size + AUDREN_MEMPOOL_ALIGNMENT - 1) & ~(AUDREN_MEMPOOL_ALIGNMENT - 1);
  s_ui_mem_pool = static_cast<u8*>(aligned_alloc(AUDREN_MEMPOOL_ALIGNMENT, pool_size));
  if (!s_ui_mem_pool)
  {
    audrvClose(&s_ui_driver);
    audrenExit();
    return;
  }
  std::memset(s_ui_mem_pool, 0, pool_size);
  const int mpid = audrvMemPoolAdd(&s_ui_driver, s_ui_mem_pool, pool_size);
  audrvMemPoolAttach(&s_ui_driver, mpid);

  static const u8 channel_ids[] = {0, 1};
  audrvDeviceSinkAdd(&s_ui_driver, AUDREN_DEFAULT_DEVICE_NAME, 2, channel_ids);
  audrvUpdate(&s_ui_driver);
  audrenStartAudioRenderer();

  audrvVoiceInit(&s_ui_driver, 0, 2, PcmFormat_Int16, DSP::SAMPLE_RATE);
  audrvVoiceSetDestinationMix(&s_ui_driver, 0, AUDREN_FINAL_MIX_ID);
  audrvVoiceSetMixFactor(&s_ui_driver, 0, 1.0f, 0, 0);
  audrvVoiceSetMixFactor(&s_ui_driver, 0, 1.0f, 1, 1);
  audrvVoiceStart(&s_ui_driver, 0);

  s_ui_thread_stop.store(false, std::memory_order_relaxed);
  if (R_SUCCEEDED(threadCreate(&s_ui_thread, UIAudioThread, nullptr, nullptr, 1024 * 64, 0x2C, 0)))
  {
    s_ui_thread_running.store(true, std::memory_order_relaxed);
    threadStart(&s_ui_thread);
  }
  else
  {
    audrvClose(&s_ui_driver);
    audrenExit();
    std::free(s_ui_mem_pool);
    s_ui_mem_pool = nullptr;
  }
}

void StopUIAudrenLocked()
{
  if (s_ui_thread_running.load(std::memory_order_relaxed))
  {
    s_ui_thread_stop.store(true, std::memory_order_relaxed);
    threadWaitForExit(&s_ui_thread);
    threadClose(&s_ui_thread);
    s_ui_thread_running.store(false, std::memory_order_relaxed);
  }
  if (s_ui_mem_pool)
  {
    audrvClose(&s_ui_driver);
    audrenExit();
    std::free(s_ui_mem_pool);
    s_ui_mem_pool = nullptr;
  }
}
#endif

} // namespace

namespace DSP {

void SynthesizeBgmFrames(u64 start_frame, float* out_stereo_lr, u32 frames)
{
  constexpr float bar_sec = static_cast<float>(LOOP_SECONDS) / static_cast<float>(kProgression.size());
  constexpr float inv_sr = 1.0f / static_cast<float>(SAMPLE_RATE);
  constexpr float fade_sec = 2.4f;

  for (u32 i = 0; i < frames; i++)
  {
    const u64 f = (start_frame + i) % LOOP_FRAMES;
    const float t = static_cast<float>(f) * inv_sr;
    const float loop_phase = t / static_cast<float>(LOOP_SECONDS);
    const int bar_idx = static_cast<int>(t / bar_sec) % static_cast<int>(kProgression.size());
    const int prev_idx = (bar_idx + static_cast<int>(kProgression.size()) - 1) % static_cast<int>(kProgression.size());
    const float bar_t = std::fmod(t, bar_sec);
    const float blend = SmoothStep(bar_t / fade_sec);

    // Slow stereo breathing LFO synchronized to full 32s loop for seamless wrap.
    const float lfo_l = 0.86f + 0.14f * std::sin(TWO_PI * (loop_phase * 2.0f));
    const float lfo_r = 0.86f + 0.14f * std::sin(TWO_PI * (loop_phase * 2.0f) + 1.05f);
    const float shimmer_env = 0.55f + 0.45f * std::sin(TWO_PI * (loop_phase * 4.0f) - 0.6f);

    float l_cur = 0.0f, r_cur = 0.0f;
    float l_prv = 0.0f, r_prv = 0.0f;

    const auto& cur = kProgression[bar_idx];
    const auto& prv = kProgression[prev_idx];

    for (size_t n = 0; n < cur.hz.size(); n++)
    {
      const float fc = QuantizeCycleHz(cur.hz[n], static_cast<float>(LOOP_SECONDS));
      const float fp = QuantizeCycleHz(prv.hz[n], static_cast<float>(LOOP_SECONDS));
      const float weight = (n == 0) ? 0.28f : (n == 1 ? 0.20f : 0.15f);
      const float pan = static_cast<float>(n) / static_cast<float>(cur.hz.size() - 1);
      const float w_l = weight * (1.05f - 0.35f * pan);
      const float w_r = weight * (0.70f + 0.35f * pan);

      const float s_c = std::sin(TWO_PI * fc * t) + 0.14f * std::sin(TWO_PI * (fc * 2.0f) * t);
      const float s_p = std::sin(TWO_PI * fp * t) + 0.14f * std::sin(TWO_PI * (fp * 2.0f) * t);
      l_cur += s_c * w_l;
      r_cur += s_c * w_r;
      l_prv += s_p * w_l;
      r_prv += s_p * w_r;
    }

    // Subtle glassy harmonic chime pad inspired by late-90s menu ambiance.
    const float sh_c = QuantizeCycleHz(cur.shimmer_hz, static_cast<float>(LOOP_SECONDS));
    const float sh_p = QuantizeCycleHz(prv.shimmer_hz, static_cast<float>(LOOP_SECONDS));
    const float sh_amp = 0.055f * shimmer_env;
    l_cur += std::sin(TWO_PI * sh_c * t + 0.3f) * sh_amp;
    r_cur += std::sin(TWO_PI * sh_c * t + 1.1f) * sh_amp;
    l_prv += std::sin(TWO_PI * sh_p * t + 0.3f) * sh_amp;
    r_prv += std::sin(TWO_PI * sh_p * t + 1.1f) * sh_amp;

    // Gentle airy sub-pulse across the loop so ambient pad stays alive.
    const float breath = 0.88f + 0.12f * std::sin(TWO_PI * loop_phase);
    out_stereo_lr[i * 2 + 0] = (l_prv * (1.0f - blend) + l_cur * blend) * lfo_l * breath * 0.58f;
    out_stereo_lr[i * 2 + 1] = (r_prv * (1.0f - blend) + r_cur * blend) * lfo_r * breath * 0.58f;
  }
}

u32 SfxDurationFrames(Sfx sfx, u32 sample_rate)
{
  float ms = 80.0f;
  switch (sfx)
  {
    case Sfx::Move: ms = 24.0f; break;
    case Sfx::Confirm: ms = 95.0f; break;
    case Sfx::Back: ms = 85.0f; break;
    case Sfx::Open: ms = 145.0f; break;
    case Sfx::Close: ms = 115.0f; break;
    case Sfx::ToggleOn: ms = 72.0f; break;
    case Sfx::ToggleOff: ms = 72.0f; break;
    case Sfx::Invalid: ms = 110.0f; break;
    case Sfx::Success: ms = 240.0f; break;
    case Sfx::Trophy: ms = 280.0f; break;
    case Sfx::Platinum: ms = 520.0f; break;
    default: ms = 0.0f; break;
  }
  return static_cast<u32>(sample_rate * (ms / 1000.0f));
}

float SampleSfx(Sfx sfx, u32 sample_idx, u32 sample_rate, bool* out_done)
{
  const u32 total = SfxDurationFrames(sfx, sample_rate);
  if (total == 0 || sample_idx >= total)
  {
    if (out_done)
      *out_done = true;
    return 0.0f;
  }
  if (out_done)
    *out_done = (sample_idx + 1 >= total);

  const float t = static_cast<float>(sample_idx) / static_cast<float>(sample_rate);
  const float u = static_cast<float>(sample_idx) / static_cast<float>(total);
  const float attack = std::min(1.0f, u / 0.08f);
  const float decay = (1.0f - u) * (1.0f - u);
  const float env = attack * decay;

  auto arp = [t, u](std::initializer_list<float> notes, float harmonic_mix) {
    const size_t count = notes.size();
    const float scaled = u * static_cast<float>(count);
    const size_t idx = std::min(count - 1, static_cast<size_t>(scaled));
    const float local_u = scaled - static_cast<float>(idx);
    const float hz = *(notes.begin() + idx);
    const float n_env = std::min(1.0f, local_u / 0.09f) * (1.0f - local_u) * (1.0f - local_u * 0.4f);
    return (std::sin(TWO_PI * hz * t) + harmonic_mix * std::sin(TWO_PI * hz * 2.0f * t)) * n_env;
  };

  switch (sfx)
  {
    case Sfx::Move:
      return std::sin(TWO_PI * (760.0f + 160.0f * u) * t) * env * 0.34f;
    case Sfx::Confirm:
      return (std::sin(TWO_PI * 523.25f * t) * 0.65f + std::sin(TWO_PI * 1046.50f * t) * 0.35f) * env * 0.56f;
    case Sfx::Back:
      return std::sin(TWO_PI * (440.0f - 110.0f * u) * t) * env * 0.46f;
    case Sfx::Open:
      return arp({392.00f, 493.88f, 587.33f}, 0.22f) * 0.50f;
    case Sfx::Close:
      return arp({523.25f, 392.00f, 311.13f}, 0.14f) * 0.44f;
    case Sfx::ToggleOn:
      return arp({587.33f, 880.00f}, 0.20f) * 0.48f;
    case Sfx::ToggleOff:
      return arp({659.25f, 440.00f}, 0.16f) * 0.44f;
    case Sfx::Invalid:
    {
      const float pulse = (u < 0.42f || u > 0.56f) ? 1.0f : 0.2f;
      return (std::sin(TWO_PI * 185.0f * t) + 0.25f * std::sin(TWO_PI * 246.0f * t)) * env * pulse * 0.48f;
    }
    case Sfx::Success:
      return arp({523.25f, 659.25f, 783.99f, 1046.50f}, 0.22f) * 0.54f;
    case Sfx::Trophy:
      return arp({659.25f, 987.77f}, 0.26f) * 0.66f;
    case Sfx::Platinum:
      return arp({659.25f, 830.61f, 987.77f, 1318.51f}, 0.30f) * 0.72f;
    default:
      return 0.0f;
  }
}

} // namespace DSP

void Initialize(const Config& config)
{
  UpdateConfig(config);
  s_initialized.store(true, std::memory_order_relaxed);
#ifdef __SWITCH__
  std::lock_guard<std::mutex> lock(s_lifecycle_mutex);
  if (!s_suspended_for_game.load(std::memory_order_relaxed))
    StartUIAudrenLocked();
#endif
}

void Shutdown()
{
  s_initialized.store(false, std::memory_order_relaxed);
#ifdef __SWITCH__
  std::lock_guard<std::mutex> lock(s_lifecycle_mutex);
  StopUIAudrenLocked();
#endif
}

void UpdateConfig(const Config& config)
{
  s_music_enabled.store(config.music_enabled, std::memory_order_relaxed);
  s_music_volume.store(std::clamp(static_cast<float>(config.music_volume) / 100.0f, 0.0f, 1.0f),
                       std::memory_order_relaxed);
  s_sfx_enabled.store(config.sfx_enabled, std::memory_order_relaxed);
  s_sfx_volume.store(std::clamp(static_cast<float>(config.sfx_volume) / 100.0f, 0.0f, 1.0f),
                     std::memory_order_relaxed);
  s_ach_sfx_enabled.store(config.achievement_sfx_enabled, std::memory_order_relaxed);
}

Config GetConfig()
{
  Config cfg;
  cfg.music_enabled = s_music_enabled.load(std::memory_order_relaxed);
  cfg.music_volume = static_cast<u32>(std::round(s_music_volume.load(std::memory_order_relaxed) * 100.0f));
  cfg.sfx_enabled = s_sfx_enabled.load(std::memory_order_relaxed);
  cfg.sfx_volume = static_cast<u32>(std::round(s_sfx_volume.load(std::memory_order_relaxed) * 100.0f));
  cfg.achievement_sfx_enabled = s_ach_sfx_enabled.load(std::memory_order_relaxed);
  return cfg;
}

void SuspendForGame()
{
  s_suspended_for_game.store(true, std::memory_order_relaxed);
#ifdef __SWITCH__
  std::lock_guard<std::mutex> lock(s_lifecycle_mutex);
  StopUIAudrenLocked();
#endif
}

void ResumeAfterGame()
{
  s_suspended_for_game.store(false, std::memory_order_relaxed);
#ifdef __SWITCH__
  std::lock_guard<std::mutex> lock(s_lifecycle_mutex);
  if (s_initialized.load(std::memory_order_relaxed))
    StartUIAudrenLocked();
#endif
}

bool IsSuspendedForGame()
{
  return s_suspended_for_game.load(std::memory_order_relaxed);
}

namespace DSP {
void SynthesizeBootFrames(u64 start_frame, float* out_stereo_lr, u32 frames)
{
  constexpr float inv_sr = 1.0f / static_cast<float>(SAMPLE_RATE);
  constexpr float dur_sec = static_cast<float>(BOOT_DURATION_FRAMES) * inv_sr;

  struct PopEvent
  {
    float t0;
    float freq;
    float gain;
    float dur;
    bool tri;
  };
  static constexpr std::array<PopEvent, 10> kPops = {{
    {0.30f, 130.81f, 0.22f, 0.14f, false},
    {0.54f, 329.63f, 0.10f, 0.08f, true},
    {0.64f, 392.00f, 0.10f, 0.08f, true},
    {0.84f, 261.63f, 0.15f, 0.12f, true},
    {0.87f, 329.63f, 0.10f, 0.10f, false},
    {1.06f, 440.00f, 0.11f, 0.09f, true},
    {1.22f, 523.25f, 0.09f, 0.07f, false},
    {1.30f, 659.25f, 0.09f, 0.07f, false},
    {1.44f, 783.99f, 0.08f, 0.09f, false},
    {2.35f, 980.00f, 0.03f, 0.04f, false},
  }};
  static constexpr std::array<float, 5> kChord1 = {73.42f, 110.0f, 164.81f, 185.0f, 220.0f};
  static constexpr std::array<float, 6> kChime2 = {293.66f, 440.0f, 554.37f, 659.25f, 739.99f, 880.0f};

  auto tri_wave = [](float ph) {
    const float f = ph - std::floor(ph);
    return (f < 0.5f) ? (4.0f * f - 1.0f) : (3.0f - 4.0f * f);
  };

  for (u32 i = 0; i < frames; i++)
  {
    const u64 f = start_frame + i;
    if (f >= BOOT_DURATION_FRAMES)
    {
      out_stereo_lr[i * 2 + 0] = 0.0f;
      out_stereo_lr[i * 2 + 1] = 0.0f;
      continue;
    }

    const float t = static_cast<float>(f) * inv_sr;
    float l = 0.0f;
    float r = 0.0f;

    // Power switch relay click + low thump (0.00-0.08s)
    if (t < 0.08f)
    {
      const float env_n = std::exp(-t * 260.0f);
      const float h = std::sin(static_cast<float>(f) * 12.9898f) * 43758.5453f;
      const float noise = (h - std::floor(h)) * 2.0f - 1.0f;
      const float click = noise * env_n * 0.14f;
      const float th_ph = 115.0f * t - 36.5f * t * t * 8.0f;
      const float thump = std::sin(TWO_PI * th_ph) * std::exp(-t * 48.0f) * 0.22f;
      l += click + thump;
      r += click + thump;
    }

    // Phase 1 analog power chord (0.22-3.54s)
    if (t >= 0.22f && t < 3.55f)
    {
      const float ct = t - 0.22f;
      const float cdur = 3.33f;
      const float env = SmoothStep(ct / 0.35f) * SmoothStep((cdur - ct) / 0.18f);
      const float warmth = 0.25f + 0.75f * std::sin(3.14159265f * std::clamp(ct / cdur, 0.0f, 1.0f));
      float sum_l = 0.0f;
      float sum_r = 0.0f;
      for (size_t k = 0; k < kChord1.size(); k++)
      {
        const float hz = kChord1[k];
        const float pk = (k < 2) ? 0.085f : 0.036f;
        const float wl = std::sin(TWO_PI * hz * 0.996f * ct) +
                         (k >= 2 ? 0.28f * warmth * std::sin(TWO_PI * hz * 1.992f * ct) : 0.0f);
        const float wr = std::sin(TWO_PI * hz * 1.004f * ct) +
                         (k >= 2 ? 0.28f * warmth * std::sin(TWO_PI * hz * 2.008f * ct) : 0.0f);
        sum_l += wl * pk;
        sum_r += wr * pk;
      }
      l += sum_l * env;
      r += sum_r * env;
    }

    // Tactile voxel pop foley tones
    for (const auto& p : kPops)
    {
      if (t >= p.t0 && t < p.t0 + p.dur)
      {
        const float u = (t - p.t0) / p.dur;
        const float env = SmoothStep(u / 0.06f) * std::exp(-u * 4.5f);
        const float ph = p.freq * (t - p.t0) * (1.0f - 0.14f * u);
        const float s = (p.tri ? tri_wave(ph) : std::sin(TWO_PI * ph)) * env * p.gain * 0.78f;
        l += s;
        r += s;
      }
    }

    // Phase 2 cut punch + sub + crystalline 2:1 FM glass chime chord (3.72s+)
    if (t >= 3.72f)
    {
      const float pt = t - 3.72f;
      if (pt < 0.42f)
      {
        const float pu = pt / 0.42f;
        const float p_env = std::exp(-pt * 12.0f) * 0.30f;
        const float punch = std::sin(TWO_PI * (140.0f * pt - 120.0f * pt * pt * pu)) * p_env;
        l += punch;
        r += punch;
      }
      if (pt >= 0.05f && pt < 2.45f)
      {
        const float st = pt - 0.05f;
        const float s_env = SmoothStep(st / 0.15f) * std::exp(-st * 1.45f) * 0.22f;
        const float sub = std::sin(TWO_PI * 73.42f * st) * s_env;
        l += sub;
        r += sub;
      }
      for (size_t k = 0; k < kChime2.size(); k++)
      {
        const float delay = 0.03f + static_cast<float>(k) * 0.055f;
        if (pt < delay)
          continue;
        const float nt = pt - delay;
        if (nt > 2.45f)
          continue;
        const float hz = kChime2[k];
        const float mod_idx = 1.6f * std::exp(-nt * 2.2f);
        const float mod = std::sin(TWO_PI * hz * 2.0f * nt) * mod_idx;
        const float peak = 0.095f / (1.0f + static_cast<float>(k) * 0.08f);
        const float env = SmoothStep(nt / 0.015f) * std::exp(-nt * 1.65f);
        const float s = std::sin(TWO_PI * hz * nt + mod) * peak * env;
        const float pan = static_cast<float>(k) / static_cast<float>(kChime2.size() - 1);
        l += s * (1.05f - 0.35f * pan);
        r += s * (0.70f + 0.35f * pan);
      }
    }

    // Subtle READY confirm ping (5.10s)
    if (t >= 5.10f && t < 5.38f)
    {
      const float rt = t - 5.10f;
      const float env = SmoothStep(rt / 0.008f) * std::exp(-rt * 16.0f) * 0.055f;
      const float ping = std::sin(TWO_PI * 1174.66f * rt) * env;
      l += ping;
      r += ping;
    }

    // Gentle tail fade (5.80-6.20s)
    const float tail_fade = (t > dur_sec - 0.40f) ? SmoothStep((dur_sec - t) / 0.40f) : 1.0f;
    out_stereo_lr[i * 2 + 0] = std::clamp(l * tail_fade, -0.96f, 0.96f);
    out_stereo_lr[i * 2 + 1] = std::clamp(r * tail_fade, -0.96f, 0.96f);
  }
}
} // namespace DSP

void StartBootAudio()
{
  s_boot_frame_cursor.store(0, std::memory_order_relaxed);
  s_boot_audio_active.store(true, std::memory_order_relaxed);
}

void StopBootAudio()
{
  s_boot_audio_active.store(false, std::memory_order_relaxed);
}

bool IsBootAudioActive()
{
  return s_boot_audio_active.load(std::memory_order_relaxed);
}

void PlaySfx(Sfx sfx)
{
  if (sfx >= Sfx::Count)
    return;
  if (IsAchievementSfx(sfx))
  {
    if (!s_ach_sfx_enabled.load(std::memory_order_relaxed))
      return;
  }
  else
  {
    if (!s_sfx_enabled.load(std::memory_order_relaxed))
      return;
  }

  const u64 stamp = s_voice_counter.fetch_add(1, std::memory_order_relaxed);
  if (sfx == Sfx::Move)
  {
    // 25ms cooldown prevents double-clicks when both custom nav and ImGui focus tracking fire.
    const s64 now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count();
    const s64 prev_ns = s_last_move_ns.load(std::memory_order_relaxed);
    if (prev_ns != 0 && (now_ns - prev_ns) < 25'000'000LL)
      return;
    s_last_move_ns.store(now_ns, std::memory_order_relaxed);

    // Keep rapid D-pad scrolling crisp without stacking buzz.
    const u64 prev = s_last_move_stamp.exchange(stamp, std::memory_order_relaxed);
    if (prev != 0)
    {
      for (auto& v : s_voices)
      {
        if (v.active.load(std::memory_order_relaxed) == 1u + static_cast<u32>(Sfx::Move))
        {
          v.sample_pos.store(0, std::memory_order_relaxed);
          v.stamp.store(stamp, std::memory_order_relaxed);
          s_active_hint.store(1, std::memory_order_relaxed);
          return;
        }
      }
    }
  }

  SfxVoice* chosen = &s_voices[0];
  u64 oldest = chosen->stamp.load(std::memory_order_relaxed);
  for (auto& v : s_voices)
  {
    if (v.active.load(std::memory_order_relaxed) == 0)
    {
      chosen = &v;
      break;
    }
    const u64 st = v.stamp.load(std::memory_order_relaxed);
    if (st < oldest)
    {
      oldest = st;
      chosen = &v;
    }
  }

  chosen->sample_pos.store(0, std::memory_order_relaxed);
  chosen->stamp.store(stamp, std::memory_order_relaxed);
  chosen->active.store(1u + static_cast<u32>(sfx), std::memory_order_relaxed);
  s_active_hint.store(1, std::memory_order_relaxed);
}

void MixOneShotSfx(s16* pcm_interleaved, u32 frames, u32 sample_rate, u32 channels)
{
  if (s_active_hint.load(std::memory_order_relaxed) == 0 || !pcm_interleaved || frames == 0 || channels == 0)
    return;

  const float sfx_gain = s_sfx_enabled.load(std::memory_order_relaxed) ?
                           s_sfx_volume.load(std::memory_order_relaxed) * 0.40f :
                           0.0f;
  const float ach_gain = s_ach_sfx_enabled.load(std::memory_order_relaxed) ?
                           std::max(0.55f, s_sfx_volume.load(std::memory_order_relaxed)) * 0.50f :
                           0.0f;

  std::array<float, 256 * 2> scratch{};
  u32 offset = 0;
  while (offset < frames)
  {
    const u32 chunk = std::min<u32>(256u, frames - offset);
    std::memset(scratch.data(), 0, chunk * 2 * sizeof(float));
    MixVoicesInternal(scratch.data(), chunk, sample_rate, sfx_gain, ach_gain);
    for (u32 i = 0; i < chunk; i++)
    {
      const float l = scratch[i * 2 + 0];
      const float r = scratch[i * 2 + 1];
      s16* dst = pcm_interleaved + (offset + i) * channels;
      for (u32 c = 0; c < channels; c++)
      {
        const float add = (c == 0) ? l : r;
        const int mixed = static_cast<int>(dst[c]) + static_cast<int>(add * 32767.0f);
        dst[c] = static_cast<s16>(std::clamp(mixed, -32768, 32767));
      }
    }
    offset += chunk;
  }
}

} // namespace SwitchUIAudio
