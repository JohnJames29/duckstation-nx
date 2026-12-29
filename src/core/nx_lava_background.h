// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Continuous, dynamic lava-lamp PlayStation symbol particle engine.
// Maintains a balanced pool of 26 independent particles across 8 horizontal sectors.
// Every particle has randomized shape, size, upward speed, horizontal drift, sway,
// rotation rate, peak opacity, and lifetime. Expired particles fade seamlessly to
// alpha 0 and respawn in the least-populated sector — zero popping or teleportation.
class NXLavaBackground
{
public:
  static constexpr int kParticleCount = 26;
  static constexpr int kSectors = 8;
  static constexpr float kWidth = 1280.0f;
  static constexpr float kHeight = 720.0f;

  struct Particle
  {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = -38.0f;
    float sway_amp = 20.0f;
    float sway_freq = 0.7f;
    float sway_phase = 0.0f;
    float radius = 22.0f;
    float angle = 0.0f;
    float rot_speed = 0.25f;
    float age = 0.0f;
    float lifetime = 12.0f;
    float peak_alpha = 0.12f;
    int shape = 0; // 0=triangle, 1=circle, 2=cross, 3=square
    int sector = 0;
  };

  void Init(std::uint32_t seed)
  {
    m_rng = seed ? seed : 0x9E3779B9u;
    m_initialized = true;
    for (int i = 0; i < kParticleCount; i++)
    {
      const int sec = i % kSectors;
      Spawn(m_particles[i], sec, true);
    }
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

      if (p.age >= p.lifetime || p.y < -58.0f)
      {
        const int sec = LeastPopulatedSector();
        Spawn(p, sec, false);
      }
    }
  }

  static float Smoothstep(float t)
  {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
  }

  static float ComputeAlpha(const Particle& p, float theme_mult = 1.0f)
  {
    if (p.lifetime <= 0.0f)
      return 0.0f;
    const float u = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
    // Smooth fade-in (first 18%) and gentle fade-out (last 26%) -> zero popping!
    const float fade_in = Smoothstep(u / 0.18f);
    const float fade_out = Smoothstep((1.0f - u) / 0.26f);
    return std::clamp(p.peak_alpha * theme_mult * fade_in * fade_out, 0.0f, 1.0f);
  }

  static float DrawX(const Particle& p)
  {
    return p.x + std::sin(p.sway_phase * 6.2831853f) * p.sway_amp;
  }

  static float DrawRadius(const Particle& p)
  {
    const float u = (p.lifetime > 0.0f) ? (p.age / p.lifetime) : 0.0f;
    return p.radius * (0.90f + 0.12f * std::sin(u * 6.2831853f + p.sway_phase));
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
    {
      if (p.sector >= 0 && p.sector < kSectors)
        counts[p.sector]++;
    }
    int best_count = counts[0];
    for (int s = 1; s < kSectors; s++)
      best_count = std::min(best_count, counts[s]);
    // Randomly pick among tied least-populated sectors to prevent patterns
    std::array<int, kSectors> tied{};
    int n_tied = 0;
    for (int s = 0; s < kSectors; s++)
    {
      if (counts[s] == best_count)
        tied[n_tied++] = s;
    }
    return tied[NextU32() % static_cast<std::uint32_t>(n_tied)];
  }

  void Spawn(Particle& p, int sector, bool pre_warm)
  {
    const float sec_w = kWidth / static_cast<float>(kSectors);
    p.sector = std::clamp(sector, 0, kSectors - 1);
    p.x = (static_cast<float>(p.sector) + RandRange(0.12f, 0.88f)) * sec_w;
    p.y = pre_warm ? RandRange(45.0f, 710.0f) : RandRange(460.0f, 755.0f);
    p.vx = RandRange(-10.0f, 10.0f);
    p.vy = RandRange(-62.0f, -26.0f);
    p.sway_amp = RandRange(12.0f, 34.0f);
    p.sway_freq = RandRange(0.14f, 0.34f);
    p.sway_phase = RandRange(0.0f, 6.2831853f);
    p.radius = RandRange(16.0f, 31.0f);
    p.angle = RandRange(0.0f, 6.2831853f);
    const float spin_dir = (NextU32() & 1u) ? 1.0f : -1.0f;
    p.rot_speed = spin_dir * RandRange(0.18f, 0.56f);
    p.lifetime = RandRange(9.0f, 17.5f);
    p.age = pre_warm ? RandRange(0.05f, 0.90f) * p.lifetime : 0.0f;
    p.peak_alpha = RandRange(0.098f, 0.162f);
    p.shape = static_cast<int>(NextU32() & 3u);
  }

  std::array<Particle, kParticleCount> m_particles{};
  std::uint32_t m_rng = 0x9E3779B9u;
  bool m_initialized = false;
};
