// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

// Pure, host-testable math, repeat acceleration, and touch-capture registry
// shared by all DuckStation-NX slider controls (Settings, Quick Menu, Adjust Image,
// Per-Game overrides, Shader options, Crop, Macro frequency).
namespace NXSlider
{
inline float ValueToNorm(double val, double min_v, double max_v)
{
  if (max_v <= min_v)
    return 0.0f;
  return static_cast<float>(std::clamp((val - min_v) / (max_v - min_v), 0.0, 1.0));
}

inline float PosToNorm(float x, float track_min_x, float track_max_x)
{
  const float w = track_max_x - track_min_x;
  if (w <= 1e-4f)
    return 0.0f;
  return std::clamp((x - track_min_x) / w, 0.0f, 1.0f);
}

inline double ComputeStep(double min_v, double max_v, double requested_step, bool is_int)
{
  if (requested_step > 0.0)
    return requested_step;
  const double span = std::max(0.0, max_v - min_v);
  if (is_int)
  {
    if (span <= 25.0)
      return 1.0;
    if (span <= 600.0)
      return 5.0;
    return std::max(1.0, std::floor(span / 100.0));
  }
  if (span <= 2.0)
    return 0.05;
  if (span <= 25.0)
    return 0.5;
  if (span <= 600.0)
    return 5.0;
  return span / 100.0;
}

inline int NormToInt(float t, int min_v, int max_v, int step)
{
  if (max_v <= min_v)
    return min_v;
  const double clamped = std::clamp(static_cast<double>(t), 0.0, 1.0);
  double v = static_cast<double>(min_v) + clamped * static_cast<double>(max_v - min_v);
  if (step > 0)
    v = static_cast<double>(min_v) + std::round((v - static_cast<double>(min_v)) / static_cast<double>(step)) * static_cast<double>(step);
  return std::clamp(static_cast<int>(std::lround(v)), min_v, max_v);
}

inline float NormToFloat(float t, float min_v, float max_v, float step)
{
  if (max_v <= min_v)
    return min_v;
  const double clamped = std::clamp(static_cast<double>(t), 0.0, 1.0);
  double v = static_cast<double>(min_v) + clamped * static_cast<double>(max_v - min_v);
  if (step > 0.0f)
    v = static_cast<double>(min_v) + std::round((v - static_cast<double>(min_v)) / static_cast<double>(step)) * static_cast<double>(step);
  return std::clamp(static_cast<float>(v), min_v, max_v);
}

struct RepeatController
{
  static constexpr float kInitialDelay = 0.28f;
  static constexpr float kPeriodSlow = 0.085f;
  static constexpr float kPeriodFast = 0.040f;
  static constexpr float kFastAfter = 0.90f;

  std::uint32_t active_id = 0;
  int dir = 0;
  float hold_sec = 0.0f;
  float accum_sec = 0.0f;

  void Reset()
  {
    active_id = 0;
    dir = 0;
    hold_sec = 0.0f;
    accum_sec = 0.0f;
  }

  int Step(std::uint32_t id, int cur_dir, bool just_pressed, float dt, double total_steps)
  {
    if (cur_dir == 0)
    {
      if (active_id == id)
        Reset();
      return 0;
    }

    if (just_pressed || active_id != id || dir != cur_dir)
    {
      active_id = id;
      dir = cur_dir;
      hold_sec = 0.0f;
      accum_sec = 0.0f;
      return cur_dir;
    }

    const float clamped_dt = std::clamp(dt, 0.0f, 0.05f);
    hold_sec += clamped_dt;
    if (hold_sec < kInitialDelay)
      return 0;

    const float period = (hold_sec >= kFastAfter) ? kPeriodFast : kPeriodSlow;
    accum_sec += clamped_dt;
    int ticks = 0;
    while (accum_sec >= period && ticks < 4)
    {
      accum_sec -= period;
      ticks++;
    }
    if (ticks <= 0)
      return 0;

    int mult = 1;
    if (hold_sec >= 1.8f && total_steps >= 200.0)
      mult = 5;
    else if (hold_sec >= 1.1f && total_steps >= 40.0)
      mult = 2;

    return cur_dir * mult * ticks;
  }
};

struct HitRect
{
  std::uint32_t id = 0;
  float x0 = 0.0f;
  float y0 = 0.0f;
  float x1 = 0.0f;
  float y1 = 0.0f;
};

class TouchCaptureRegistry
{
public:
  void BeginFrame()
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_read.swap(m_write);
    m_write.clear();
  }

  void Clear()
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_read.clear();
    m_write.clear();
  }

  void RegisterRect(std::uint32_t id, float x0, float y0, float x1, float y1)
  {
    if (id == 0 || x1 <= x0 || y1 <= y0)
      return;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_write.push_back(HitRect{id, x0, y0, x1, y1});
  }

  std::uint32_t HitTest(float x, float y) const
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto it = m_read.rbegin(); it != m_read.rend(); ++it)
    {
      if (x >= it->x0 && x <= it->x1 && y >= it->y0 && y <= it->y1)
        return it->id;
    }
    return 0;
  }

private:
  mutable std::mutex m_mutex;
  std::vector<HitRect> m_read;
  std::vector<HitRect> m_write;
};
} // namespace NXSlider
