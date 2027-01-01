// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nx_controller_indicators.h"
#include "core/nx_dashboard_navigation.h"
#include "core/nx_lava_background.h"
#include "core/nx_startup_screen.h"
#include "core/nx_ui_assets.h"
#include "util/nx_slider.h"
#include "util/switch_touch_gesture.h"
#include "util/switch_input_policy.h"
#include <array>
#include <cmath>
#include <cstdio>

static int TestTouchGestures()
{
  SwitchTouchGesture g;
  int checks = 0;

  // 1) Clean Tap: down -> short wait -> lift => MouseDown frame T, MouseUp frame T+1, hold frame T+2, park frame T+3
  {
    auto o0 = g.Update(true, 1, 200.0f, 300.0f, 1.0f, 1.0f, 1.00, 1.0f / 60.0f);
    if (o0.emit_mouse_down || o0.emit_mouse_up || o0.long_press_triggered) return 101; // NO down on press!
    auto o1 = g.Update(true, 1, 204.0f, 303.0f, 1.0f, 1.0f, 1.12, 1.0f / 60.0f);
    if (o1.emit_mouse_down || o1.is_dragging) return 102;
    auto o2 = g.Update(false, 1, 204.0f, 303.0f, 1.0f, 1.0f, 1.14, 1.0f / 60.0f);
    if (!o2.emit_mouse_down || o2.emit_mouse_up || !o2.tap_stepped) return 103;
    auto o3 = g.Update(false, 1, 204.0f, 303.0f, 1.0f, 1.0f, 1.16, 1.0f / 60.0f);
    if (!o3.emit_mouse_up || !o3.tap_stepped) return 104;
    auto o4 = g.Update(false, 1, 204.0f, 303.0f, 1.0f, 1.0f, 1.18, 1.0f / 60.0f);
    if (!o4.set_mouse_pos || o4.park_mouse || !o4.tap_stepped) return 105;
    auto o5 = g.Update(false, 1, 204.0f, 303.0f, 1.0f, 1.0f, 1.20, 1.0f / 60.0f);
    if (!o5.park_mouse || !o5.tap_stepped) return 120;
    checks += 6;
  }

  // 2) Drag / Swipe: moving >= 14px cancels tap & long-press, emits scroll + momentum, ZERO clicks!
  {
    g.Reset();
    auto o0 = g.Update(true, 2, 400.0f, 500.0f, 1.0f, 1.0f, 2.00, 1.0f / 60.0f);
    if (o0.emit_mouse_down) return 106;
    auto o1 = g.Update(true, 2, 400.0f, 470.0f, 1.0f, 1.0f, 2.05, 0.05f); // 30px drag
    if (!o1.is_dragging || o1.emit_mouse_down || o1.emit_mouse_up || std::abs(o1.wheel_y) < 0.5f) return 107;
    // Holding past long-press threshold while dragging must NEVER trigger long-press
    auto o2 = g.Update(true, 2, 400.0f, 420.0f, 1.0f, 1.0f, 2.75, 0.05f);
    if (o2.long_press_triggered || !o2.is_dragging || o2.emit_mouse_down || o2.emit_mouse_up) return 108;
    // Releasing after drag must NEVER emit a click, and preserves drag origin while momentum decays
    auto o3 = g.Update(false, 2, 400.0f, 420.0f, 1.0f, 1.0f, 2.80, 0.016f);
    if (o3.emit_mouse_down || o3.emit_mouse_up || o3.park_mouse || o3.drag_start_x != 400.0f || o3.drag_start_y != 500.0f) return 109;
    auto o4 = g.Update(false, 2, 400.0f, 420.0f, 1.0f, 1.0f, 2.82, 0.016f);
    if (std::abs(o4.wheel_y) < 0.01f || o4.emit_mouse_down || o4.emit_mouse_up || o4.drag_start_x != 400.0f || o4.drag_start_y != 500.0f) return 110;
    // Decay until momentum settles and confirm it parks cleanly once done
    bool parked = false;
    for (int step = 0; step < 200; step++)
    {
      auto om = g.Update(false, 2, 400.0f, 420.0f, 1.0f, 1.0f, 2.84 + step * 0.016, 0.016f);
      if (om.emit_mouse_down || om.emit_mouse_up) return 121;
      if (om.park_mouse) { parked = true; break; }
    }
    if (!parked) return 122;
    checks += 6;
  }

  // 3) Long press: holding < 14px for >= 0.48s triggers ONCE, suppresses click on release
  {
    g.Reset();
    (void)g.Update(true, 3, 250.0f, 250.0f, 1.0f, 1.0f, 5.00, 0.016f);
    auto mid = g.Update(true, 3, 253.0f, 252.0f, 1.0f, 1.0f, 5.30, 0.016f);
    if (mid.long_press_triggered || mid.emit_mouse_down) return 111;
    auto lp = g.Update(true, 3, 254.0f, 253.0f, 1.0f, 1.0f, 5.52, 0.016f);
    if (!lp.long_press_triggered || lp.emit_mouse_down) return 112;
    auto lp2 = g.Update(true, 3, 254.0f, 253.0f, 1.0f, 1.0f, 5.90, 0.016f);
    if (lp2.long_press_triggered) return 113; // must fire only once
    auto up = g.Update(false, 3, 254.0f, 253.0f, 1.0f, 1.0f, 6.00, 0.016f);
    if (up.emit_mouse_down || up.emit_mouse_up) return 114;
    checks += 5;
  }

  // 4) Frame-gated tap advance: polling twice in the same rendered frame MUST NOT skip MouseDown/Up/Hold/Park
  {
    g.Reset();
    (void)g.Update(true, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.00, 0.016f, true);
    auto lift = g.Update(false, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.08, 0.016f, false);
    if (!lift.tap_just_completed || lift.emit_mouse_down || lift.park_mouse) return 115;
    auto same_frame = g.Update(false, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.085, 0.005f, false);
    if (same_frame.emit_mouse_down || same_frame.park_mouse) return 116;
    auto next_down = g.Update(false, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.10, 0.016f, true);
    if (!next_down.emit_mouse_down || next_down.emit_mouse_up || !next_down.tap_stepped) return 117;
    auto next_up = g.Update(false, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.116, 0.016f, true);
    if (!next_up.emit_mouse_up || next_up.park_mouse || !next_up.tap_stepped) return 118;
    auto next_hold = g.Update(false, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.132, 0.016f, true);
    if (!next_hold.set_mouse_pos || next_hold.park_mouse || !next_hold.tap_stepped) return 119;
    auto next_park = g.Update(false, 7, 530.0f, 36.0f, 1.0f, 1.0f, 10.148, 0.016f, true);
    if (!next_park.park_mouse || !next_park.tap_stepped) return 123;
    checks += 6;
  }

  return checks;
}

static int TestPromptFade()
{
  using NXDashboardNavigation::PromptFadeState;
  PromptFadeState pf;
  int c = 0;
  if (pf.Update(100ULL, 0.016f, false)) return -1;
  auto r0 = pf.GetRenderState();
  if (r0.show_prev || r0.alpha != 1.0f || r0.y_offset != 0.0f) return -2;
  c += 2;

  // Trigger transition -> must capture prev and dip outgoing first
  if (!pf.Update(200ULL, 0.016f, false)) return -3;
  auto r1 = pf.GetRenderState();
  if (!r1.show_prev || r1.alpha != 1.0f) return -4;
  pf.Update(200ULL, 0.04f, false);
  auto r2 = pf.GetRenderState();
  if (!r2.show_prev || r2.alpha >= 1.0f || r2.alpha < 0.0f) return -5;
  // Cross midpoint -> fade in new items
  pf.Update(200ULL, 0.05f, false);
  auto r3 = pf.GetRenderState();
  if (r3.show_prev || r3.alpha < 0.0f || r3.alpha > 1.0f) return -6;
  // Complete
  pf.Update(200ULL, 0.05f, false);
  pf.Update(200ULL, 0.05f, false);
  auto r4 = pf.GetRenderState();
  if (r4.show_prev || r4.alpha != 1.0f || r4.y_offset != 0.0f) return -7;
  c += 5;

  // Reduce animations snaps instantly
  pf.Update(300ULL, 0.016f, true);
  auto r5 = pf.GetRenderState();
  if (r5.show_prev || r5.alpha != 1.0f || r5.y_offset != 0.0f) return -8;
  c += 1;
  return c;
}

static int TestLavaBackground()
{
  NXLavaBackground bg;
  bg.Init(0x12345678u);
  if (!bg.IsInitialized() || bg.Particles().size() != NXLavaBackground::kParticleCount)
    return -1;

  // Verify balanced 2D 4x3 grid coverage (12 cells, >=1 per cell)
  std::array<int, NXLavaBackground::kSectors> sec_counts{};
  bool has_vy_pos = false, has_vy_neg = false, has_vx_pos = false, has_vx_neg = false;
  float min_peak = 1.0f, max_peak = 0.0f;
  for (const auto& p : bg.Particles())
  {
    sec_counts[NXLavaBackground::CellForPos(p.x, p.y)]++;
    if (p.vy > 0.0f) has_vy_pos = true;
    if (p.vy < 0.0f) has_vy_neg = true;
    if (p.vx > 0.0f) has_vx_pos = true;
    if (p.vx < 0.0f) has_vx_neg = true;
    const float spd = std::hypot(p.vx, p.vy);
    if (spd < 2.5f || spd > 8.0f) return -2;
    if (std::abs(p.rot_speed) > 0.06f) return -3;
    if (p.peak_alpha < 0.030f || p.peak_alpha > 0.080f) return -4;
    min_peak = std::min(min_peak, p.peak_alpha);
    max_peak = std::max(max_peak, p.peak_alpha);
  }
  for (int s = 0; s < NXLavaBackground::kSectors; s++)
    if (sec_counts[s] < 1) return -5;
  if (!has_vy_pos || !has_vy_neg || !has_vx_pos || !has_vx_neg)
    return -6;
  if ((max_peak - min_peak) < 0.02f)
    return -7;

  // Verify slow continuous drift and minimal rotation over simulated frames
  const float p0_x = bg.Particles()[0].x;
  const float p0_y = bg.Particles()[0].y;
  const float p0_ang = bg.Particles()[0].angle;
  bg.Update(0.05f);
  bg.Update(0.05f);
  const float moved = std::hypot(bg.Particles()[0].x - p0_x, bg.Particles()[0].y - p0_y);
  if (moved < 0.1f || moved > 2.0f || std::abs(bg.Particles()[0].angle - p0_ang) < 0.0005f)
    return -8;

  // Verify smooth respawns and bounded alpha over 45s
  int respawns_observed = 0;
  std::array<float, NXLavaBackground::kParticleCount> prev_ages{};
  for (size_t i = 0; i < prev_ages.size(); i++)
    prev_ages[i] = bg.Particles()[i].age;
  for (int step = 0; step < 900; step++)
  {
    bg.Update(0.05f);
    for (size_t i = 0; i < bg.Particles().size(); i++)
    {
      const auto& p = bg.Particles()[i];
      if (p.age < prev_ages[i])
        respawns_observed++;
      prev_ages[i] = p.age;
      const float a = NXLavaBackground::ComputeAlpha(p, 1.0f);
      if (a < 0.0f || a > 0.10f)
        return -9;
    }
  }
  if (respawns_observed < 1)
    return -10;

  // Verify fade-in starts at exact zero opacity (zero popping on spawn)
  NXLavaBackground::Particle fresh{};
  fresh.x = 640.0f;
  fresh.y = 360.0f;
  fresh.age = 0.0f;
  fresh.lifetime = 26.0f;
  fresh.fade_in_frac = 0.28f;
  fresh.fade_out_frac = 0.32f;
  fresh.peak_alpha = 0.06f;
  if (NXLavaBackground::ComputeAlpha(fresh, 1.0f) != 0.0f)
    return -11;
  fresh.age = 13.0f;
  if (NXLavaBackground::ComputeAlpha(fresh, 1.0f) < 0.055f)
    return -12;

  return 12;
}

static int TestControllerIndicators()
{
  using namespace NXControllerIndicators;
  int c = 0;

  if (ClassifyStyle(0) != ControllerKind::None) return -1;
  if (ClassifyStyle(kStyleHandheld) != ControllerKind::Handheld) return -2;
  if (ClassifyStyle(kStyleJoyDual) != ControllerKind::JoyConPair) return -3;
  if (ClassifyStyle(kStyleJoyLeft) != ControllerKind::JoyConLeftHorizontal) return -4;
  if (ClassifyStyle(kStyleJoyRight) != ControllerKind::JoyConRightHorizontal) return -5;
  if (ClassifyStyle(kStyleFullKey) != ControllerKind::ProController) return -6;
  if (ClassifyStyle(kStyleGc) != ControllerKind::ProController) return -7;
  c += 7;

  // Unpack libnx RGBA8 layout (R=byte0, G=byte1, B=byte2, A=byte3)
  const Rgba nb = UnpackSwitchRgba(0xFFE6B90Au);
  if (nb.r != 0x0A || nb.g != 0xB9 || nb.b != 0xE6 || nb.a != 0xFF) return -8;
  const Rgba nr = UnpackSwitchRgba(0xFF283CFFu);
  if (nr.r != 0xFF || nr.g != 0x3C || nr.b != 0x28 || nr.a != 0xFF) return -9;
  const Rgba wh = UnpackSwitchRgba(0xFFE6E6E6u);
  if (wh.r != 0xE6 || wh.g != 0xE6 || wh.b != 0xE6) return -10;
  if (UnpackSwitchRgba(0).IsValid()) return -11;
  c += 4;

  // Player 1..8 LED masks match Switch conventions
  const uint8_t expected_leds[8] = {0b0001, 0b0011, 0b0111, 0b1111, 0b1001, 0b0101, 0b1101, 0b0110};
  for (uint32_t p = 0; p < 8; p++)
  {
    if (PlayerLedMask(p) != expected_leds[p]) return -12;
    c++;
  }

  // Hollow outline color rules:
  // - Neutral black/charcoal/white shells -> light outline on Dark, dark outline on Light/Anniversary
  // - Chromatic Joy-Con shells preserve exact hue (Neon Blue, Neon Red), Neon Yellow darkens on Light
  const auto lum_of = [](ImU32 col) {
    return Luminance({static_cast<uint8_t>(col & 0xFFu),
                      static_cast<uint8_t>((col >> 8) & 0xFFu),
                      static_cast<uint8_t>((col >> 16) & 0xFFu), 255});
  };
  const ImU32 blk_dark = ResolveOutlineColor(0xFF141414u, true);
  const ImU32 char_dark = ResolveOutlineColor(0xFF3C3C3Cu, true);
  const ImU32 wht_dark = ResolveOutlineColor(0xFFE6E6E6u, true);
  if (lum_of(blk_dark) < 0.85f || lum_of(char_dark) < 0.85f || lum_of(wht_dark) < 0.85f) return -13;

  const ImU32 blk_light = ResolveOutlineColor(0xFF141414u, false);
  const ImU32 char_light = ResolveOutlineColor(0xFF3C3C3Cu, false);
  const ImU32 wht_light = ResolveOutlineColor(0xFFE6E6E6u, false);
  if (lum_of(blk_light) > 0.20f || lum_of(char_light) > 0.20f || lum_of(wht_light) > 0.20f) return -14;
  c += 2;

  const ImU32 blue_dark = ResolveOutlineColor(0xFFE6B90Au, true);
  const ImU32 blue_light = ResolveOutlineColor(0xFFE6B90Au, false);
  if ((blue_dark & 0xFFu) != 0x0A || ((blue_dark >> 16) & 0xFFu) != 0xE6 || blue_dark != blue_light) return -15;
  const ImU32 red_dark = ResolveOutlineColor(0xFF283CFFu, true);
  const ImU32 red_light = ResolveOutlineColor(0xFF283CFFu, false);
  if ((red_dark & 0xFFu) != 0xFF || ((red_dark >> 16) & 0xFFu) != 0x28 || red_dark != red_light) return -16;
  const ImU32 yel_dark = ResolveOutlineColor(0xFF00FFE6u, true);
  const ImU32 yel_light = ResolveOutlineColor(0xFF00FFE6u, false);
  if (lum_of(yel_dark) < 0.70f || lum_of(yel_light) > 0.52f) return -17;
  c += 3;

  // Verify exact 1:1 720p & 1080p integer pixel dimensions and 4-player LED-only width budget (< 300px)
  const auto p720 = IconPixelDims(ControllerKind::ProController, false);
  const auto p1080 = IconPixelDims(ControllerKind::ProController, true);
  const auto j720 = IconPixelDims(ControllerKind::JoyConPair, false);
  const auto j1080 = IconPixelDims(ControllerKind::JoyConPair, true);
  const auto h720 = IconPixelDims(ControllerKind::JoyConRightHorizontal, false);
  const auto h1080 = IconPixelDims(ControllerKind::JoyConRightHorizontal, true);
  const auto hh720 = IconPixelDims(ControllerKind::Handheld, false);
  const auto hh1080 = IconPixelDims(ControllerKind::Handheld, true);
  if (p720.w != 48 || p720.h != 34 || p1080.w != 72 || p1080.h != 51) return -19;
  if (j720.w != 29 || j720.h != 34 || j1080.w != 43 || j1080.h != 51) return -20;
  if (h720.w != 47 || h720.h != 18 || h1080.w != 70 || h1080.h != 26) return -21;
  if (hh720.w != 77 || hh720.h != 34 || hh1080.w != 116 || hh1080.h != 51) return -22;
  const float four_w = 4.0f * p720.w + 3.0f * kUnitSpacing;
  if (four_w >= 300.0f) return -18;
  c += 5;

  return c;
}

static int TestHomeShowcaseAndPerfOverlay()
{
  using namespace NXDashboardNavigation;
  int c = 0;

  HomeShowcaseState hs;
  // Initial assignment snaps cleanly with zero flash.
  if (!hs.Update("/games/crash.chd", 0.016f, false)) return -1;
  if (hs.active_path != "/games/crash.chd" || !hs.prev_path.empty() || hs.BlendAlpha() != 1.0f) return -2;
  if (hs.ReadyForAsyncBackdrop()) return -3;
  c += 3;

  // Debounces async save-state screenshot read until focus settles >= kAsyncLoadDelay.
  hs.Update("/games/crash.chd", 0.05f, false);
  if (hs.ReadyForAsyncBackdrop()) return -4;
  hs.Update("/games/crash.chd", 0.05f, false);
  if (hs.ReadyForAsyncBackdrop()) return -5;
  hs.Update("/games/crash.chd", 0.05f, false);
  if (!hs.ReadyForAsyncBackdrop()) return -6;
  c += 3;

  // Switching discs starts smooth cross-fade and resets async settle timer.
  if (!hs.Update("/games/pink.chd", 0.016f, false)) return -7;
  if (hs.prev_path != "/games/crash.chd" || hs.active_path != "/games/pink.chd") return -8;
  if (hs.BlendAlpha() != 0.0f || hs.ReadyForAsyncBackdrop()) return -9;
  for (int i = 0; i < 6; i++)
    hs.Update("/games/pink.chd", 0.04f, false);
  if (hs.BlendAlpha() < 0.99f || !hs.ReadyForAsyncBackdrop()) return -10;
  c += 4;

  // Reduced animations snaps immediately.
  if (!hs.Update("/games/donald.chd", 0.016f, true)) return -11;
  if (!hs.prev_path.empty() || hs.BlendAlpha() != 1.0f || !hs.ReadyForAsyncBackdrop()) return -12;
  hs.Reset();
  if (!hs.active_path.empty() || hs.ReadyForAsyncBackdrop()) return -13;
  c += 3;

  // Perf overlay preset classification matches Display/Show* combinations cleanly.
  if (ClassifyPerfOverlay(false, false, false, false, false) != PerfOverlayPreset::Off) return -14;
  if (ClassifyPerfOverlay(true, false, false, false, false) != PerfOverlayPreset::FpsOnly) return -15;
  if (ClassifyPerfOverlay(true, true, false, false, false) != PerfOverlayPreset::FpsAndSpeed) return -16;
  if (ClassifyPerfOverlay(true, true, true, true, true) != PerfOverlayPreset::FullStats) return -17;
  if (ClassifyPerfOverlay(false, true, false, false, false) != PerfOverlayPreset::Custom) return -18;
  c += 5;

  return c;
}

static int TestSingleJoyConNavAndPrompts()
{
  using namespace SwitchInputPolicy;
  using NXUIAssets::PromptIcon;
  using NXUIAssets::ResolvePromptIcon;
  using NXDashboardNavigation::StepTopTabLR;
  int c = 0;

  // Dynamic Kenney prompt icon resolution: only L/R remap when Player 1 is a single horizontal Joy-Con.
  if (ResolvePromptIcon(PromptIcon::L, true) != PromptIcon::SL) return -1;
  if (ResolvePromptIcon(PromptIcon::R, true) != PromptIcon::SR) return -2;
  if (ResolvePromptIcon(PromptIcon::L, false) != PromptIcon::L) return -3;
  if (ResolvePromptIcon(PromptIcon::R, false) != PromptIcon::R) return -4;
  c += 4;

  const PromptIcon unchanged[] = {PromptIcon::A, PromptIcon::B, PromptIcon::X, PromptIcon::Y,
                                  PromptIcon::Plus, PromptIcon::Minus, PromptIcon::ZL, PromptIcon::ZR,
                                  PromptIcon::DPad, PromptIcon::LStick, PromptIcon::RStick,
                                  PromptIcon::LStickPress, PromptIcon::RStickPress, PromptIcon::SL, PromptIcon::SR};
  for (PromptIcon ic : unchanged)
  {
    if (ResolvePromptIcon(ic, true) != ic || ResolvePromptIcon(ic, false) != ic)
      return -5;
    c++;
  }

  // Simulated Left, Right, and single-half JoyDual SL/SR driving StepTopTabLR (Dashboard & Settings)
  // plus strict modal exclusivity.
  const struct { Layout layout; bool single; uint64_t sl; uint64_t sr; } modes[] = {
    {Layout::Left, true, LSL, LSR},
    {Layout::Right, true, RSL, RSR},
    {Layout::Full, true, LSL, LSR},
    {Layout::Full, true, RSL, RSR},
  };
  for (const auto& m : modes)
  {
    const uint64_t prev_btn = UiShoulders(m.layout, m.single, m.sl, Normalize(m.layout, m.sl, {}).buttons);
    const uint64_t next_btn = UiShoulders(m.layout, m.single, m.sr, Normalize(m.layout, m.sr, {}).buttons);
    if (prev_btn != L || next_btn != R) return -6;
    // Wrap 0 -> 4 on SL, 4 -> 0 on SR across 5 Dashboard tabs.
    if (StepTopTabLR(0, 5, (prev_btn & L) != 0, (prev_btn & R) != 0, false) != 4) return -7;
    if (StepTopTabLR(4, 5, (next_btn & L) != 0, (next_btn & R) != 0, false) != 0) return -8;
    // Settings categories (11 categories).
    if (StepTopTabLR(2, 11, (next_btn & L) != 0, (next_btn & R) != 0, false) != 3) return -9;
    if (StepTopTabLR(2, 11, (prev_btn & L) != 0, (prev_btn & R) != 0, false) != 1) return -10;
    // Blocked while modal/dialog is active.
    if (StepTopTabLR(2, 5, (prev_btn & L) != 0, (prev_btn & R) != 0, true) != 2) return -11;
    if (StepTopTabLR(2, 5, (next_btn & L) != 0, (next_btn & R) != 0, true) != 2) return -12;
    c += 7;
  }

  // Controller-specific Quick Menu shortcut icons & labels (L3+R3 / Minus+L3 / Plus+R3).
  using NXUIAssets::QuickMenuShortcutIcons;
  using NXUIAssets::QuickMenuShortcutLabel;
  if (QuickMenuShortcutIcons(QuickMenuShortcutKind::FullL3R3) !=
      std::pair<PromptIcon, PromptIcon>{PromptIcon::LStickPress, PromptIcon::RStickPress}) return -13;
  if (QuickMenuShortcutIcons(QuickMenuShortcutKind::SingleLeftMinusL3) !=
      std::pair<PromptIcon, PromptIcon>{PromptIcon::Minus, PromptIcon::LStickPress}) return -14;
  if (QuickMenuShortcutIcons(QuickMenuShortcutKind::SingleRightPlusR3) !=
      std::pair<PromptIcon, PromptIcon>{PromptIcon::Plus, PromptIcon::RStickPress}) return -15;
  if (std::string_view(QuickMenuShortcutLabel(QuickMenuShortcutKind::FullL3R3)) != "L3 + R3") return -16;
  if (std::string_view(QuickMenuShortcutLabel(QuickMenuShortcutKind::SingleLeftMinusL3)) != "Minus + L3") return -17;
  if (std::string_view(QuickMenuShortcutLabel(QuickMenuShortcutKind::SingleRightPlusR3)) != "Plus + R3") return -18;
  c += 6;

  return c;
}

static int TestStartupScreen()
{
  using namespace NXStartupScreen;
  if (GetPhaseState(0.05f, false).phase != Phase::Wake) return -1;
  if (GetPhaseState(1.20f, false).phase != Phase::Bios) return -2;
  if (GetPhaseState(3.60f, false).phase != Phase::HardCut) return -3;
  if (GetPhaseState(4.50f, false).phase != Phase::Oled) return -4;
  const auto fo = GetPhaseState(5.90f, false);
  if (fo.phase != Phase::FadeOut || fo.bg_alpha <= 0.0f || fo.bg_alpha >= 1.0f || fo.dashboard_reveal <= 0.0f)
    return -5;
  if (kPrewarmStart >= kFadeStart) return -9;
  if (GetPhaseState(6.40f, false).phase != Phase::Done) return -6;
  if (GetPhaseState(1.70f, true).phase != Phase::Done) return -7;
  const auto rfo = GetPhaseState(1.40f, true);
  if (rfo.phase != Phase::FadeOut || rfo.dashboard_reveal <= 0.0f) return -10;
  // Isometric duck body & head bounds stay inside 512x512 virtual SVG box
  const ImVec2 head_top = ProjectIso(10.0f, 22.0f, 4.5f);
  const ImVec2 foot_bot = ProjectIso(9.5f, 0.0f, 7.8f);
  if (head_top.y < 10.0f || head_top.y > 160.0f || foot_bot.y < 320.0f || foot_bot.y > 500.0f)
    return -8;
  return 10;
}

static int TestStickNav()
{
  using namespace SwitchInputPolicy;
  int c = 0;
  StickNav nav;
  // Resting noise and below-engage drift never trigger navigation.
  if (nav.Update(0.0f, 0.0f) != 0) return -1;
  if (nav.Update(0.18f, -0.18f) != 0) return -2;
  if (nav.Update(0.49f, 0.25f) != 0) return -3;
  c += 3;

  // Engage cardinal Right, hold through hysteresis zone above kRelease.
  if (nav.Update(0.65f, 0.15f) != Right) return -4;
  if (nav.Update(0.35f, 0.10f) != Right) return -5;
  // Slight vertical wobble while holding Right does not pivot.
  if (nav.Update(0.60f, 0.65f) != Right) return -6;
  // Clear dominant vertical tilt pivots smoothly to Down.
  if (nav.Update(0.50f, 0.85f) != Down) return -7;
  // Release below kRelease clears to neutral.
  if (nav.Update(0.20f, 0.30f) != 0) return -8;
  c += 5;

  // Diagonal from neutral picks the dominant axis cleanly.
  if (nav.Update(-0.85f, -0.25f) != Left) return -9;
  nav.Reset();
  if (nav.active != 0) return -10;
  if (nav.Update(0.25f, -0.85f) != Up) return -11;
  if (nav.Update(0.0f, -0.35f) != Up) return -12;
  if (nav.Update(0.0f, -0.31f) != 0) return -13;
  c += 5;
  return c;
}

static int TestModernSliderAndTouchCapture()
{
  using namespace NXSlider;
  int c = 0;

  // Math & snapping
  if (std::abs(ValueToNorm(50, 0, 100) - 0.5f) > 1e-4f) return -1;
  if (ValueToNorm(-10, 0, 100) != 0.0f || ValueToNorm(200, 0, 100) != 1.0f) return -2;
  if (ValueToNorm(5, 5, 5) != 0.0f) return -3;
  if (std::abs(PosToNorm(150.0f, 100.0f, 300.0f) - 0.25f) > 1e-4f) return -4;
  if (PosToNorm(50.0f, 100.0f, 300.0f) != 0.0f || PosToNorm(400.0f, 100.0f, 300.0f) != 1.0f) return -5;
  if (NormToInt(0.47f, 0, 100, 5) != 45 || NormToInt(0.48f, 0, 100, 5) != 50) return -6;
  if (std::abs(NormToFloat(0.51f, -1.0f, 1.0f, 0.05f) - 0.0f) > 1e-4f) return -7;
  if (ComputeStep(0, 10, 0, true) != 1.0 || ComputeStep(0, 100, 0, true) != 5.0 || ComputeStep(0, 1000, 0, true) != 10.0)
    return -8;
  c += 8;

  // Repeat controller: tap, initial delay, slow repeat, fast acceleration, direction flip
  RepeatController rc;
  if (rc.Step(42, 1, true, 0.016f, 20.0) != 1) return -9;
  if (rc.Step(42, 1, false, 0.05f, 20.0) != 0) return -10; // still in initial delay
  if (rc.Step(42, 1, false, 0.05f, 20.0) != 0) return -11;
  int slow_ticks = 0;
  for (int i = 0; i < 12; ++i)
    slow_ticks += rc.Step(42, 1, false, 0.04f, 20.0);
  if (slow_ticks < 2) return -12;
  // Flip direction resets immediately and returns -1
  if (rc.Step(42, -1, false, 0.016f, 20.0) != -1) return -13;
  // Wide range accelerates after 1.8s
  rc.Reset();
  rc.Step(99, 1, true, 0.016f, 500.0);
  int max_step = 0;
  for (int i = 0; i < 55; ++i)
    max_step = std::max(max_step, rc.Step(99, 1, false, 0.04f, 500.0));
  if (max_step < 5) return -14;
  c += 6;

  // TouchCaptureRegistry double-buffer swap & topmost priority
  TouchCaptureRegistry reg;
  reg.RegisterRect(10, 0, 0, 100, 50);
  reg.RegisterRect(20, 50, 0, 100, 50);
  if (reg.HitTest(75, 25) != 0) return -15; // not visible until BeginFrame()
  reg.BeginFrame();
  if (reg.HitTest(25, 25) != 10) return -16;
  if (reg.HitTest(75, 25) != 20) return -17; // topmost wins
  if (reg.HitTest(120, 25) != 0) return -18;
  reg.BeginFrame();
  if (reg.HitTest(25, 25) != 0) return -19; // cleared after next swap
  c += 5;

  // SwitchTouchGesture::State::Captured: zero scroll during X/Y drag, zero tap click on lift
  SwitchTouchGesture g;
  auto s0 = g.Update(true, 7, 200.0f, 300.0f, 1.0f, 1.0f, 1.00, 1.0f / 60.0f, true, true);
  if (!s0.is_captured || !s0.capture_just_started || s0.emit_mouse_down || s0.wheel_y != 0.0f) return -20;
  auto s1 = g.Update(true, 7, 360.0f, 450.0f, 1.0f, 1.0f, 1.20, 1.0f / 60.0f, true, false);
  if (!s1.is_captured || s1.is_dragging || s1.wheel_x != 0.0f || s1.wheel_y != 0.0f || s1.emit_mouse_down) return -21;
  auto s2 = g.Update(false, 7, 360.0f, 450.0f, 1.0f, 1.0f, 1.25, 1.0f / 60.0f, true, false);
  if (!s2.capture_just_ended || s2.is_captured || s2.emit_mouse_down || s2.emit_mouse_up || s2.tap_just_completed)
    return -22;
  c += 3;

  return c;
}

int main()
{
  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
  io.DisplaySize = ImVec2(1280, 720);
  unsigned char* pixels;
  int width, height;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

  std::array<ImGuiID, 14> tiles{};
  ImGuiID sidebar = 0;
  bool focus_sidebar = true;
  int force = -1;
  auto frame = [&] {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::SetCursorScreenPos(ImVec2(11, 244));
    ImGui::Button("Settings", ImVec2(180, 42));
    sidebar = ImGui::GetItemID();
    if (focus_sidebar) { NXDashboardNavigation::FocusItem(); focus_sidebar = false; }
    const int target = NXDashboardNavigation::SettingsTarget(tiles, focus_sidebar);
    for (int i = 0; i < static_cast<int>(tiles.size()); ++i)
    {
      ImGui::PushID(i);
      ImGui::SetCursorScreenPos(ImVec2(229.0f + (i % 2) * 500, 144.0f + (i / 2) * 65));
      ImGui::Button("##action", ImVec2(479, 48));
      tiles[i] = ImGui::GetItemID();
      if (force == i || target == i) NXDashboardNavigation::FocusItem();
      ImGui::PopID();
    }
    force = -1;
    ImGui::End();
    ImGui::Render();
  };
  frame();
  frame();
  int checks = 0;
  for (int i = 0; i < 14; ++i)
  {
    const std::array keys{ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft,
                          ImGuiKey_GamepadDpadRight, ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow,
                          ImGuiKey_RightArrow};
    for (size_t k = 0; k < keys.size(); ++k)
    {
      force = i;
      frame();
      frame();
      io.AddKeyEvent(keys[k], true);
      frame();
      io.AddKeyEvent(keys[k], false);
      frame();
      frame();
      const int expected[] = {i >= 2 ? i - 2 : i, i < 12 ? i + 2 : i, i % 2 ? i - 1 : -1, i | 1};
      const int result = expected[k % 4];
      if (ImGui::GetCurrentContext()->NavId != (result < 0 ? sidebar : tiles[result]))
      {
        std::fprintf(stderr, "Unexpected focus from tile %d, key %s, expected %d\n", i, ImGui::GetKeyName(keys[k]),
                     result);
        return 1;
      }
      ++checks;
    }
  }

  // ModalGuard exclusivity + 1-frame close guard
  {
    NXDashboardNavigation::ModalGuard guard;
    bool just_closed = false;
    if (guard.Update(false, 10, just_closed) || just_closed) return 2;
    if (!guard.Update(true, 11, just_closed) || just_closed) return 3;
    if (!guard.Update(false, 12, just_closed) || !just_closed) return 4;
    if (guard.Update(false, 13, just_closed) || just_closed) return 5;
    checks += 4;
  }

  // Centralized ModalStack nested priority
  {
    using namespace NXDashboardNavigation;
    ModalState ms{};
    if (TopLayer(ms) != ModalLayer::Base) return 6;
    ms.disc_context = true;
    if (!LayerHasInput(ModalLayer::DiscContext, ms) || LayerHasInput(ModalLayer::Base, ms)) return 7;
    ms.artwork_or_fwd = true;
    if (!LayerHasInput(ModalLayer::ArtworkOrForwarder, ms) || LayerHasInput(ModalLayer::DiscContext, ms)) return 8;
    ms.system_dialog = true;
    if (!LayerHasInput(ModalLayer::SystemDialog, ms) || LayerHasInput(ModalLayer::ArtworkOrForwarder, ms)) return 9;
    checks += 4;
  }

  // Real Dear ImGui BeginChild isolation test: when topmost DiscContext window holds focus
  // and library-discs BeginChild has NoNav|NoInputs|NoScrollWithMouse, D-pad NEVER changes disc focus!
  {
    ImGuiID disc0 = 0, disc1 = 0;
    auto lib_frame = [&](bool ctx_open) {
      ImGui::NewFrame();
      ImGui::SetNextWindowPos(ImVec2(0, 0));
      ImGui::SetNextWindowSize(io.DisplaySize);
      const ImGuiWindowFlags df = ImGuiWindowFlags_NoDecoration |
                                  (ctx_open ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0);
      ImGui::Begin("nx-dash-test", nullptr, df);
      const ImGuiWindowFlags cf = ctx_open ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0;
      ImGui::BeginChild("library-discs-test", ImVec2(800, 400), 0, cf);
      ImGui::Button("Disc0", ImVec2(120, 120));
      disc0 = ImGui::GetItemID();
      if (!ctx_open && ImGui::GetCurrentContext()->NavId == 0) NXDashboardNavigation::FocusItem();
      ImGui::SameLine();
      ImGui::Button("Disc1", ImVec2(120, 120));
      disc1 = ImGui::GetItemID();
      ImGui::EndChild();
      ImGui::End();
      if (ctx_open)
      {
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("##nx-disc-context-test", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoNav);
        ImGui::FocusWindow(ImGui::GetCurrentWindow());
        ImGui::NavMoveRequestCancel();
        ImGui::End();
      }
      ImGui::Render();
    };
    lib_frame(false);
    lib_frame(false);
    const ImGuiID saved_nav = ImGui::GetCurrentContext()->NavId;
    lib_frame(true);
    io.AddKeyEvent(ImGuiKey_GamepadDpadRight, true);
    lib_frame(true);
    io.AddKeyEvent(ImGuiKey_GamepadDpadRight, false);
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, true);
    lib_frame(true);
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
    lib_frame(true);
    if (ImGui::GetCurrentContext()->NavId == disc1 || (saved_nav == disc0 && ImGui::GetCurrentContext()->NavId != 0))
    {
      // NavId must NOT advance to disc1 while contextual menu is open!
      if (ImGui::GetCurrentContext()->NavId == disc1)
      {
        std::fprintf(stderr, "FAIL: library-discs moved to Disc1 while DiscContext was open!\n");
        return 10;
      }
    }
    checks += 1;
  }

  // Modal popup D-pad regression: NavMoveRequestCancel() MUST NOT run while a modal popup is active
  // (otherwise ChoiceDialog / + Menu / Settings dropdowns freeze on D-pad Down).
  {
    ImGuiID disc0 = 0, disc1 = 0, opt0 = 0, opt1 = 0;
    auto popup_frame = [&](bool popup_open) {
      io.DeltaTime = 1.0f / 60.0f;
      ImGui::NewFrame();
      ImGui::SetNextWindowPos(ImVec2(0, 0));
      ImGui::SetNextWindowSize(io.DisplaySize);
      const ImGuiWindowFlags lock = popup_open ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0;
      ImGui::Begin("nx-dash-popup-test", nullptr, ImGuiWindowFlags_NoDecoration | lock);
      ImGui::BeginChild("library-discs-popup-test", ImVec2(600, 300), false, lock);
      ImGui::Button("Disc0", ImVec2(120, 120));
      disc0 = ImGui::GetItemID();
      ImGui::SameLine();
      ImGui::Button("Disc1", ImVec2(120, 120));
      disc1 = ImGui::GetItemID();
      ImGui::EndChild();
      ImGui::End();
      if (popup_open)
      {
        ImGui::OpenPopup("Menu##choice_test");
        if (ImGui::BeginPopupModal("Menu##choice_test", nullptr, ImGuiWindowFlags_NoResize))
        {
          ImGui::Button("Option0", ImVec2(240, 40));
          opt0 = ImGui::GetItemID();
          ImGui::Button("Option1", ImVec2(240, 40));
          opt1 = ImGui::GetItemID();
          ImGui::EndPopup();
        }
      }
      ImGui::Render();
    };
    popup_frame(false);
    popup_frame(true);
    popup_frame(true);
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, true);
    popup_frame(true);
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
    popup_frame(true);
    // First D-pad Down highlights Option0 or Option1 depending on initial NavInit state;
    // send one more Down to guarantee advancement to Option1.
    const ImGuiID after_first = ImGui::GetCurrentContext()->NavId;
    if (after_first == disc0 || after_first == disc1)
    {
      std::fprintf(stderr, "FAIL: popup D-pad moved background disc!\n");
      return 16;
    }
    if (after_first != opt1)
    {
      io.AddKeyEvent(ImGuiKey_GamepadDpadDown, true);
      popup_frame(true);
      io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
      popup_frame(true);
    }
    if (ImGui::GetCurrentContext()->NavId != opt1)
    {
      std::fprintf(stderr, "FAIL: popup D-pad Down did not advance to Option1 (NavId=%u opt0=%u opt1=%u)!\n",
                   ImGui::GetCurrentContext()->NavId, opt0, opt1);
      return 17;
    }
    checks += 2;
  }

  // L/R-only Top Nav + Contextual placement
  if (NXDashboardNavigation::StepTopTabLR(0, 5, true, false, false) != 4) return 11;
  if (NXDashboardNavigation::StepTopTabLR(2, 5, true, false, true) != 2) return 12;
  for (int col = 0; col < 5; ++col)
  {
    const float cx = 160.0f + col * 240.0f;
    const ImVec2 p = NXDashboardNavigation::PlaceContextualPanel(
      ImVec2(cx, 220.0f), 74.0f, 302.0f, 440.0f, 40.0f, 1240.0f, 126.0f, 644.0f);
    if (p.x < 40.0f || p.x + 302.0f > 1240.0f || p.y < 126.0f || p.y + 440.0f > 644.0f) return 13;
    if (col == 0 && p.x <= cx) return 14;
    if (col == 4 && p.x + 302.0f >= cx) return 15;
    ++checks;
  }

  const int touch_checks = TestTouchGestures();
  if (touch_checks < 0)
  {
    std::fprintf(stderr, "FAIL: SwitchTouchGesture test code %d\n", touch_checks);
    return touch_checks;
  }
  if (touch_checks > 50)
  {
    std::fprintf(stderr, "FAIL: SwitchTouchGesture test code %d\n", touch_checks);
    return touch_checks;
  }
  checks += touch_checks;

  // End-to-end Dear ImGui single-tap click test (mirrors SwitchInputSource::UpdateTouch exact call order)
  {
    SwitchTouchGesture tg;
    int clicks = 0;
    auto run_touch_frame = [&](bool finger_down, float x, float y, double now) {
      const auto o = tg.Update(finger_down, 1, x, y, 1.0f, 1.0f, now, 1.0f / 60.0f, true);
      if (o.set_mouse_pos)
      {
        io.MousePos = ImVec2(o.mouse_x, o.mouse_y);
        io.AddMousePosEvent(o.mouse_x, o.mouse_y);
      }
      if (o.emit_mouse_down)
        io.AddMouseButtonEvent(0, true);
      if (o.emit_mouse_up)
        io.AddMouseButtonEvent(0, false);
      if (o.park_mouse)
      {
        io.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
      }
      io.DeltaTime = 1.0f / 60.0f;
      ImGui::NewFrame();
      ImGui::SetNextWindowPos(ImVec2(100, 100));
      ImGui::SetNextWindowSize(ImVec2(300, 200));
      ImGui::Begin("QuickTouchTest", nullptr, ImGuiWindowFlags_NoDecoration);
      if (ImGui::Button("QuickItem", ImVec2(220, 48)))
        clicks++;
      ImGui::End();
      ImGui::Render();
    };
    run_touch_frame(false, 0.0f, 0.0f, 1.00);
    run_touch_frame(true, 180.0f, 125.0f, 1.02);
    run_touch_frame(false, 180.0f, 125.0f, 1.08); // phase 1 -> MouseDown
    run_touch_frame(false, 180.0f, 125.0f, 1.10); // phase 2 -> MouseUp
    run_touch_frame(false, 180.0f, 125.0f, 1.12); // phase 3 -> hold valid pos
    run_touch_frame(false, 180.0f, 125.0f, 1.14); // phase 4 -> park
    if (clicks != 1)
    {
      std::fprintf(stderr, "FAIL: End-to-end single touch tap registered %d clicks (expected 1)\n", clicks);
      return 22;
    }
    checks += 1;
  }

  const int pf_checks = TestPromptFade();
  if (pf_checks < 0)
  {
    std::fprintf(stderr, "FAIL: TestPromptFade error %d\n", pf_checks);
    return 23;
  }
  checks += pf_checks;

  const int lava_checks = TestLavaBackground();
  if (lava_checks < 0)
  {
    std::fprintf(stderr, "FAIL: NXLavaBackground test code %d\n", lava_checks);
    return -lava_checks + 200;
  }
  checks += lava_checks;

  const int stick_checks = TestStickNav();
  if (stick_checks < 0)
  {
    std::fprintf(stderr, "FAIL: SwitchInputPolicy::StickNav test code %d\n", stick_checks);
    return -stick_checks + 400;
  }
  checks += stick_checks;

  const int ctrl_checks = TestControllerIndicators();
  if (ctrl_checks < 0)
  {
    std::fprintf(stderr, "FAIL: TestControllerIndicators error %d\n", ctrl_checks);
    return 24;
  }
  checks += ctrl_checks;

  const int showcase_checks = TestHomeShowcaseAndPerfOverlay();
  if (showcase_checks < 0)
  {
    std::fprintf(stderr, "FAIL: TestHomeShowcaseAndPerfOverlay error %d\n", showcase_checks);
    return 25;
  }
  checks += showcase_checks;

  const int slider_checks = TestModernSliderAndTouchCapture();
  if (slider_checks < 0)
  {
    std::fprintf(stderr, "FAIL: TestModernSliderAndTouchCapture error %d\n", slider_checks);
    return 26;
  }
  checks += slider_checks;

  const int single_jc_checks = TestSingleJoyConNavAndPrompts();
  if (single_jc_checks < 0)
  {
    std::fprintf(stderr, "FAIL: TestSingleJoyConNavAndPrompts error %d\n", single_jc_checks);
    return 27;
  }
  checks += single_jc_checks;

  const int startup_checks = TestStartupScreen();
  if (startup_checks < 0)
  {
    std::fprintf(stderr, "FAIL: NXStartupScreen test code %d\n", startup_checks);
    return -startup_checks + 300;
  }
  checks += startup_checks;

  ImGui::DestroyContext();
  std::printf("PASS %d checks (Settings tiles, ModalGuard, ModalStack, BeginChild lockout, L/R TopNav, Contextual panel, TouchGestures, LavaBackground, StartupScreen)\n",
              checks);
}
