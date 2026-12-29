// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Calm, understated multidirectional PlayStation symbol ambient background.
// Maintains a balanced pool of 24 independent particles across a 4x3 grid of 12 cells.
// Each symbol drifts extremely slowly in a randomized 360-degree heading with minimal
// rotation, individual peak opacity (3.2%-7.8%), and gradual randomized fade-in/out.
class NXLavaBackground
{
public:
  static constexpr int kParticleCount = 24;
  static constexpr int kCols = 4;
  static constexpr int kRows = 3;
  static constexpr int kSectors = kCols * kRows;
  static constexpr float kWidth = 1280.0f;
  static constexpr float kHeight = 720.0f;

  struct Particle
  {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float perp_x = 0.0f;
    float perp_y = 0.0f;
    float sway_amp = 6.0f;
    float sway_freq = 0.04f;
    float sway_phase = 0.0f;
    float radius = 22.0f;
    float angle = 0.0f;
    float rot_speed = 0.03f;
    float age = 0.0f;
    float lifetime = 26.0f;
    float fade_in_frac = 0.28f;
    float fade_out_frac = 0.32f;
    float peak_alpha = 0.052f;
    int shape = 0; // 0=triangle, 1=circle, 2=cross, 3=square
    int sector = 0;
  };

  static int CellForPos(float x, float y)
  {
    const float cell_w = kWidth / static_cast<float>(kCols);
    const float cell_h = kHeight / static_cast<float>(kRows);
    const int col = std::clamp(static_cast<int>(x / cell_w), 0, kCols - 1);
    const int row = std::clamp(static_cast<int>(y / cell_h), 0, kRows - 1);
    return row * kCols + col;
  }

  void Init(std::uint32_t seed)
  {
    m_rng = seed ? seed : 0x9E3779B9u;
    m_initialized = true;
    for (int i = 0; i < kParticleCount; i++)
      Spawn(m_particles[i], i % kSectors, true);
  }

  void Update(float dt_sec)
  {
    if (!m_initialized)
      Init(0x51C01994u);
    const float dt = std::clamp(dt_sec, 0.0f, 0.05f);
    if (dt <= 0.0f)
      return;

    for (auto& p : m_particles)
    {
      p.age += dt;
      p.x += p.vx * dt;
      p.y += p.vy * dt;
      p.angle += p.rot_speed * dt;
      p.sway_phase += p.sway_freq * dt;
      p.sector = CellForPos(p.x, p.y);

      if (p.age >= p.lifetime || p.x < -48.0f || p.x > kWidth + 48.0f || p.y < -48.0f || p.y > kHeight + 48.0f)
        Spawn(p, LeastPopulatedSector(), false);
    }
  }

  static float Smoothstep(float t)
  {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
  }

  static float DrawX(const Particle& p)
  {
    return p.x + p.perp_x * std::sin(p.sway_phase * 6.2831853f) * p.sway_amp;
  }

  static float DrawY(const Particle& p)
  {
    return p.y + p.perp_y * std::sin(p.sway_phase * 6.2831853f) * p.sway_amp;
  }

  static float DrawRadius(const Particle& p)
  {
    return p.radius;
  }

  static float ComputeAlpha(const Particle& p, float theme_mult = 1.0f)
  {
    if (p.lifetime <= 0.0f)
      return 0.0f;
    const float u = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
    const float fade_in = Smoothstep(u / std::max(0.05f, p.fade_in_frac));
    const float fade_out = Smoothstep((1.0f - u) / std::max(0.05f, p.fade_out_frac));
    const float px = DrawX(p);
    const float py = DrawY(p);
    const float edge_dist = std::min(std::min(px, kWidth - px), std::min(py, kHeight - py));
    const float edge_fade = Smoothstep((edge_dist + 12.0f) / 48.0f);
    return std::clamp(p.peak_alpha * theme_mult * fade_in * fade_out * edge_fade, 0.0f, 1.0f);
  }

  const std::array<Particle, kParticleCount>& Particles() const { return m_particles; }
  bool IsInitialized() const { return m_initialized; }

private:
  std::uint32_t NextU32()
  {
    // xorshift32 (fast, deterministic, zero allocations)
    std::uint32_t x = m_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_rng = x;
    return x;
  }

  float Rand01()
  {
    return static_cast<float>(NextU32() & 0x00FFFFFFu) * (1.0f / 16777216.0f);
  }

  float RandRange(float lo, float hi)
  {
    return lo + (hi - lo) * Rand01();
  }

  int LeastPopulatedSector()
  {
    std::array<int, kSectors> counts{};
    for (const auto& p : m_particles)
      counts[CellForPos(p.x, p.y)]++;
    int best_count = counts[0];
    for (int s = 1; s < kSectors; s++)
      best_count = std::min(best_count, counts[s]);
    std::array<int, kSectors> tied{};
    int n_tied = 0;
    for (int s = 0; s < kSectors; s++)
    {
      if (counts[s] == best_count)
        tied[n_tied++] = s;
    }
    return tied[NextU32() % static_cast<std::uint32_t>(n_tied)];
  }

  void Spawn(Particle& p, int cell, bool pre_warm)
  {
    const float cell_w = kWidth / static_cast<float>(kCols);
    const float cell_h = kHeight / static_cast<float>(kRows);
    const int c = std::clamp(cell, 0, kSectors - 1);
    const int col = c % kCols;
    const int row = c / kCols;
    p.sector = c;
    p.x = std::clamp((static_cast<float>(col) + RandRange(0.12f, 0.88f)) * cell_w, 24.0f, kWidth - 24.0f);
    p.y = std::clamp((static_cast<float>(row) + RandRange(0.12f, 0.88f)) * cell_h, 24.0f, kHeight - 24.0f);

    const float dir_angle = RandRange(0.0f, 6.2831853f);
    const float speed = RandRange(2.8f, 7.2f);
    const float dx = std::cos(dir_angle);
    const float dy = std::sin(dir_angle);
    p.vx = dx * speed;
    p.vy = dy * speed;
    p.perp_x = -dy;
    p.perp_y = dx;

    p.sway_amp = RandRange(4.0f, 10.0f);
    p.sway_freq = RandRange(0.025f, 0.065f);
    p.sway_phase = RandRange(0.0f, 6.2831853f);
    p.radius = RandRange(16.0f, 30.0f);
    p.angle = RandRange(0.0f, 6.2831853f);
    const float spin_dir = (NextU32() & 1u) ? 1.0f : -1.0f;
    p.rot_speed = spin_dir * RandRange(0.015f, 0.055f);

    p.lifetime = RandRange(18.0f, 36.0f);
    p.fade_in_frac = RandRange(0.24f, 0.36f);
    p.fade_out_frac = RandRange(0.26f, 0.40f);
    p.age = pre_warm ? RandRange(0.04f, 0.94f) * p.lifetime : 0.0f;
    p.peak_alpha = RandRange(0.032f, 0.078f);
    p.shape = static_cast<int>(NextU32() & 3u);
  }

  std::array<Particle, kParticleCount> m_particles{};
  std::uint32_t m_rng = 0x9E3779B9u;
  bool m_initialized = false;
};
