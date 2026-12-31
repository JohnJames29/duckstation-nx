// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

// Native C++/ImGui port of the DuckStation Console Boot Sequence (clean, no CRT effects):
//   0.00-0.22s : Clean fade-in from black
//   0.00-3.55s : Phase 1 — Cool light-grey BIOS firmware + 3D isometric voxel duck assembly
//   3.55-3.72s : Crisp white sync flash transition
//   3.72-5.80s : Phase 2 — Stark pitch-black OLED lockup, iso shockwaves, gloss sweep, footer
//   5.80-6.20s : Smooth fade into Home dashboard
// Authentic PS1 BIOS startup when launching games is untouched.
namespace NXStartupScreen {

inline constexpr float kWakeEnd = 0.22f;
inline constexpr float kCutStart = 3.55f;
inline constexpr float kPhase2Start = 3.72f;
inline constexpr float kPrewarmStart = 4.20f;
inline constexpr float kFadeStart = 5.40f;
inline constexpr float kTotalDuration = 6.35f;
inline constexpr float kReducedDuration = 1.65f;

inline constexpr float kIsoX = 0.86602540378f;
inline constexpr float kIsoY = 0.5f;
inline constexpr float kIsoScale = 15.8f;
inline constexpr float kOriginX = 211.0f;
inline constexpr float kOriginY = 332.0f;

enum class Phase
{
  Wake,
  Bios,
  HardCut,
  Oled,
  FadeOut,
  Done
};

struct PhaseState
{
  Phase phase = Phase::Wake;
  float bg_alpha = 1.0f;
  float dashboard_reveal = 0.0f;
};

struct Vec3
{
  float x, y, z;
};

inline float Clamp01(float v)
{
  return std::clamp(v, 0.0f, 1.0f);
}

inline float Smoothstep(float t)
{
  t = Clamp01(t);
  return t * t * (3.0f - 2.0f * t);
}

inline float EaseCrisp(float t)
{
  t = Clamp01(t);
  const float inv = 1.0f - t;
  return 1.0f - inv * inv * inv;
}

inline float EaseOutFast(float t)
{
  t = Clamp01(t);
  const float inv = 1.0f - t;
  return 1.0f - inv * inv * inv * inv;
}

// Smooth overshoot approximating cubic-bezier(0.18, 1.32, 0.36, 1)
inline float EaseSnap(float t)
{
  t = Clamp01(t);
  const float c1 = 1.85f;
  const float c3 = c1 + 1.0f;
  const float u = t - 1.0f;
  return 1.0f + c3 * u * u * u + c1 * u * u;
}

inline ImVec2 ProjectIso(float x, float y, float z)
{
  return ImVec2(kOriginX + (x - z) * kIsoX * kIsoScale,
                kOriginY + (x + z) * kIsoY * kIsoScale - y * kIsoScale);
}

inline PhaseState GetPhaseState(float elapsed, bool reduce_animations)
{
  if (reduce_animations)
  {
    if (elapsed >= kReducedDuration)
      return {Phase::Done, 0.0f, 1.0f};
    if (elapsed < 0.25f)
      return {Phase::Oled, Smoothstep(elapsed / 0.25f), 0.0f};
    if (elapsed >= kReducedDuration - 0.50f)
    {
      const float r = Smoothstep((elapsed - (kReducedDuration - 0.50f)) / 0.50f);
      return {Phase::FadeOut, 1.0f - r, r};
    }
    return {Phase::Oled, 1.0f, 0.0f};
  }

  if (elapsed >= kTotalDuration)
    return {Phase::Done, 0.0f, 1.0f};
  if (elapsed >= kFadeStart)
  {
    const float r = Smoothstep((elapsed - kFadeStart) / (kTotalDuration - kFadeStart));
    return {Phase::FadeOut, 1.0f - r, r};
  }
  if (elapsed >= kPhase2Start)
    return {Phase::Oled, 1.0f, 0.0f};
  if (elapsed >= kCutStart)
    return {Phase::HardCut, 1.0f, 0.0f};
  if (elapsed >= kWakeEnd)
    return {Phase::Bios, 1.0f, 0.0f};
  return {Phase::Wake, 1.0f, 0.0f};
}

inline ImU32 Rgba(int r, int g, int b, float a)
{
  return IM_COL32(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255),
                  std::clamp(static_cast<int>(std::lround(a * 255.0f)), 0, 255));
}

inline ImU32 HexCol(unsigned int hex, float a)
{
  return Rgba((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, a);
}

inline ImU32 BrightenHex(unsigned int hex, float white_mix, float a)
{
  const float r = static_cast<float>((hex >> 16) & 0xFF);
  const float g = static_cast<float>((hex >> 8) & 0xFF);
  const float b = static_cast<float>(hex & 0xFF);
  const float m = Clamp01(white_mix);
  return Rgba(static_cast<int>(r + (255.0f - r) * m),
              static_cast<int>(g + (255.0f - g) * m),
              static_cast<int>(b + (255.0f - b) * m), a);
}

inline float MeasureTracked(ImFont* font, float px, const char* text, float tracking_px)
{
  if (!font || !text || !*text)
    return 0.0f;
  float w = 0.0f;
  const char* p = text;
  while (*p)
  {
    const char* next = p + 1;
    // Handle UTF-8 multi-byte codepoints (e.g. bullet U+2022)
    if ((static_cast<unsigned char>(*p) & 0xE0) == 0xC0 && p[1]) next = p + 2;
    else if ((static_cast<unsigned char>(*p) & 0xF0) == 0xE0 && p[1] && p[2]) next = p + 3;
    else if ((static_cast<unsigned char>(*p) & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) next = p + 4;
    w += font->CalcTextSizeA(px, FLT_MAX, 0.0f, p, next).x;
    if (*next)
      w += tracking_px;
    p = next;
  }
  return w;
}

inline void DrawTracked(ImDrawList* dl, ImFont* font, float px, ImVec2 pos, ImU32 col, const char* text,
                        float tracking_px, float faux_bold = 0.0f)
{
  if (!font || !text || !*text)
    return;
  float x = std::floor(pos.x + 0.5f);
  const float y = std::floor(pos.y + 0.5f);
  const char* p = text;
  while (*p)
  {
    const char* next = p + 1;
    if ((static_cast<unsigned char>(*p) & 0xE0) == 0xC0 && p[1]) next = p + 2;
    else if ((static_cast<unsigned char>(*p) & 0xF0) == 0xE0 && p[1] && p[2]) next = p + 3;
    else if ((static_cast<unsigned char>(*p) & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) next = p + 4;
    dl->AddText(font, px, ImVec2(x, y), col, p, next);
    if (faux_bold > 0.01f)
      dl->AddText(font, px, ImVec2(x + faux_bold, y), col, p, next);
    x += font->CalcTextSizeA(px, FLT_MAX, 0.0f, p, next).x + tracking_px;
    p = next;
  }
}

inline float MeasureTrackedBulletLine(ImFont* font, float px, const char* left_text, const char* right_text,
                                      float tracking_px)
{
  const float r = std::max(1.5f, px * 0.17f);
  const float gap = px * 0.65f;
  return MeasureTracked(font, px, left_text, tracking_px) + gap + r * 2.0f + gap +
         MeasureTracked(font, px, right_text, tracking_px);
}

inline void DrawTrackedBulletLine(ImDrawList* dl, ImFont* font, float px, ImVec2 pos, ImU32 col,
                                  const char* left_text, const char* right_text, float tracking_px)
{
  const float lw = MeasureTracked(font, px, left_text, tracking_px);
  const float r = std::max(1.5f, px * 0.17f);
  const float gap = px * 0.65f;
  DrawTracked(dl, font, px, pos, col, left_text, tracking_px);
  dl->AddCircleFilled(ImVec2(pos.x + lw + gap + r, pos.y + px * 0.52f), r, col, 16);
  DrawTracked(dl, font, px, ImVec2(pos.x + lw + gap + r * 2.0f + gap, pos.y), col, right_text, tracking_px);
}

struct PartTransform
{
  float dx = 0.0f;
  float dy = 0.0f;
  float sx = 1.0f;
  float sy = 1.0f;
  float alpha = 1.0f;
  bool visible = true;
};

struct DuckDrawCtx
{
  ImDrawList* dl;
  ImVec2 stage_min;
  float svg_to_px;
  ImVec2 hero_center;
  float hero_sx;
  float hero_sy;
  float duck_scale;
  float white_mix;
  float master_alpha;

  ImVec2 MapSvg(float sx_pos, float sy_pos, const PartTransform& pt, ImVec2 pivot) const
  {
    const float lx = pivot.x + (sx_pos - pivot.x) * pt.sx + pt.dx;
    const float ly = pivot.y + (sy_pos - pivot.y) * pt.sy + pt.dy;
    const float base_x = stage_min.x + lx * svg_to_px;
    const float base_y = stage_min.y + ly * svg_to_px;
    // Apply duck impact punch around duck stage center
    const float dcx = stage_min.x + 256.0f * svg_to_px;
    const float dcy = stage_min.y + 256.0f * svg_to_px;
    const float px = dcx + (base_x - dcx) * duck_scale;
    const float py = dcy + (base_y - dcy) * duck_scale;
    // Apply hard-cut raster squeeze around hero center
    return ImVec2(hero_center.x + (px - hero_center.x) * hero_sx,
                  hero_center.y + (py - hero_center.y) * hero_sy);
  }

  void Quad(const std::array<Vec3, 4>& c, unsigned int hex, float alpha, const PartTransform& pt, ImVec2 pivot,
            bool stroke_seam = true) const
  {
    if (!pt.visible || pt.alpha <= 0.004f || alpha <= 0.004f)
      return;
    ImVec2 q[4];
    for (int i = 0; i < 4; i++)
    {
      const ImVec2 p = ProjectIso(c[i].x, c[i].y, c[i].z);
      q[i] = MapSvg(p.x, p.y, pt, pivot);
    }
    const ImU32 col = BrightenHex(hex, white_mix, alpha * pt.alpha * master_alpha);
    dl->AddQuadFilled(q[0], q[1], q[2], q[3], col);
    if (stroke_seam)
      dl->AddPolyline(q, 4, col, ImDrawFlags_Closed, std::max(0.6f, svg_to_px * 0.85f));
  }

  void FlatShadow(const std::array<Vec3, 4>& c, const PartTransform& pt) const
  {
    if (!pt.visible || pt.alpha <= 0.004f)
      return;
    ImVec2 q[4];
    for (int i = 0; i < 4; i++)
    {
      const ImVec2 p = ProjectIso(c[i].x, c[i].y, c[i].z);
      q[i] = MapSvg(p.x, p.y + 9.5f, pt, ImVec2(256.0f, 256.0f));
    }
    dl->AddQuadFilled(q[0], q[1], q[2], q[3], HexCol(0xCECECE, 0.62f * pt.alpha * master_alpha));
  }

  void Outline(const std::array<Vec3, 4>& c, unsigned int hex, float stroke_svg, const PartTransform& pt,
               ImVec2 pivot) const
  {
    if (!pt.visible || pt.alpha <= 0.004f)
      return;
    ImVec2 q[4];
    for (int i = 0; i < 4; i++)
    {
      const ImVec2 p = ProjectIso(c[i].x, c[i].y, c[i].z);
      q[i] = MapSvg(p.x, p.y, pt, pivot);
    }
    const ImU32 col = BrightenHex(hex, white_mix, pt.alpha * master_alpha);
    dl->AddPolyline(q, 4, col, ImDrawFlags_Closed, std::max(0.9f, stroke_svg * svg_to_px * duck_scale));
  }

  void BoxFaces(float x0, float x1, float y0, float y1, float z0, float z1, unsigned int c_top, unsigned int c_left,
                unsigned int c_right, const PartTransform& pt, ImVec2 pivot) const
  {
    Quad({{{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}}}, c_top, 1.0f, pt, pivot);
    Quad({{{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}}, c_left, 1.0f, pt, pivot);
    Quad({{{x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}}}, c_right, 1.0f, pt, pivot);
  }
};

inline PartTransform SnapDrop(float elapsed, float start, float dur, float start_dy, float start_sy)
{
  if (elapsed < start)
    return {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, false};
  const float u = Clamp01((elapsed - start) / dur);
  const float e = EaseSnap(u);
  return {0.0f, start_dy * (1.0f - e), 1.0f, start_sy + (1.0f - start_sy) * e, Clamp01(u / 0.35f), true};
}

inline PartTransform SnapSlide(float elapsed, float start, float dur, float dx0, float dy0)
{
  if (elapsed < start)
    return {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, false};
  const float u = Clamp01((elapsed - start) / dur);
  const float e = EaseSnap(u);
  return {dx0 * (1.0f - e), dy0 * (1.0f - e), 1.0f, 1.0f, Clamp01(u / 0.35f), true};
}

inline PartTransform SnapPop(float elapsed, float start, float dur, float s0, float dy0 = 0.0f)
{
  if (elapsed < start)
    return {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, false};
  const float u = Clamp01((elapsed - start) / dur);
  const float e = EaseSnap(u);
  const float s = s0 + (1.0f - s0) * e;
  return {0.0f, dy0 * (1.0f - e), s, s, Clamp01(u / 0.35f), true};
}

inline void DrawLeg(const DuckDrawCtx& ctx, float z0, float z1, const PartTransform& pt)
{
  const ImVec2 piv(266.0f, 345.0f);
  ctx.BoxFaces(5.3f, 9.5f, 0.0f, 1.8f, z0, z1, 0xFF7800, 0xC23200, 0xFF4C00, pt, piv);
  // Shaft sides only (top hidden under body)
  ctx.Quad({{{5.3f, 1.8f, z1}, {7.3f, 1.8f, z1}, {7.3f, 5.0f, z1}, {5.3f, 5.0f, z1}}}, 0xC23200, 1.0f, pt, piv);
  ctx.Quad({{{7.3f, 1.8f, z0}, {7.3f, 1.8f, z1}, {7.3f, 5.0f, z1}, {7.3f, 5.0f, z0}}}, 0xFF4C00, 1.0f, pt, piv);
  // Under-body contact shadow bands
  ctx.Quad({{{5.3f, 4.04f, z1}, {7.3f, 4.04f, z1}, {7.3f, 5.0f, z1}, {5.3f, 5.0f, z1}}}, 0x000000, 0.16f, pt, piv,
           false);
  ctx.Quad({{{7.3f, 4.04f, z0}, {7.3f, 4.04f, z1}, {7.3f, 5.0f, z1}, {7.3f, 5.0f, z0}}}, 0x000000, 0.16f, pt, piv,
           false);
}

inline void DrawRadialGlow(ImDrawList* dl, ImVec2 center, float rx, float ry, int r, int g, int b, float max_alpha,
                           int rings = 8)
{
  for (int i = rings; i >= 1; i--)
  {
    const float t = static_cast<float>(i) / static_cast<float>(rings);
    const float a = max_alpha * (1.0f - t) * (1.0f - t) * 0.65f;
    if (a < 0.002f)
      continue;
    dl->AddEllipseFilled(center, rx * t, ry * t, Rgba(r, g, b, a), 0.0f, 36);
  }
}

inline void Draw(ImDrawList* dl, ImVec2 display, float elapsed, bool reduce_animations, ImFont* large_font,
                 ImFont* medium_font, ImFont* fixed_font)
{
  const PhaseState ps = GetPhaseState(elapsed, reduce_animations);
  if (ps.phase == Phase::Done || ps.bg_alpha <= 0.001f)
    return;

  ImFont* const disp_font = large_font ? large_font : medium_font;
  ImFont* const mono_font = fixed_font ? fixed_font : (medium_font ? medium_font : disp_font);
  const float ui_scale = std::min(display.x / 1280.0f, display.y / 720.0f);
  const auto S = [ui_scale](float v) { return v * ui_scale; };
  const auto Pt = [display, ui_scale](float x, float y) {
    return ImVec2((display.x - 1280.0f * ui_scale) * 0.5f + x * ui_scale,
                  (display.y - 720.0f * ui_scale) * 0.5f + y * ui_scale);
  };

  const float r = (ps.phase == Phase::FadeOut) ? ps.dashboard_reveal : 0.0f;
  // Choreographed merge dissolve into pre-warmed Home:
  //   text/footer fade & drift out first (r 0.00..0.52),
  //   duck gently lifts/scales & fades (r 0.08..0.65),
  //   pitch-black OLED canvas dissolves seamlessly last (r 0.14..1.00).
  const float a = (ps.phase == Phase::FadeOut) ? (1.0f - Smoothstep((r - 0.14f) / 0.86f)) : ps.bg_alpha;
  const float duck_alpha = (ps.phase == Phase::FadeOut) ? (1.0f - Smoothstep((r - 0.08f) / 0.57f)) : ps.bg_alpha;
  const float text_alpha = (ps.phase == Phase::FadeOut) ? (1.0f - Smoothstep(r / 0.52f)) : ps.bg_alpha;
  const float exit_duck_scale = (ps.phase == Phase::FadeOut) ? (1.0f - 0.06f * Smoothstep(r)) : 1.0f;
  const float exit_duck_dy = (ps.phase == Phase::FadeOut) ? (-S(10.0f) * Smoothstep(r)) : 0.0f;
  const float exit_text_dy = (ps.phase == Phase::FadeOut) ? (-S(12.0f) * Smoothstep(r / 0.65f)) : 0.0f;
  const bool is_oled_visual = reduce_animations || (elapsed >= kPhase2Start);
  const bool in_hard_cut = !reduce_animations && (elapsed >= kCutStart && elapsed < kPhase2Start);

  // 1. Backdrops (smooth 4-quadrant GPU gradient for BIOS — zero banding)
  if (!is_oled_visual)
  {
    const float cx = display.x * 0.5f;
    const float cy = display.y * 0.48f;
    const ImU32 c_mid = HexCol(0xF7F7F9, a);
    const ImU32 c_edge = HexCol(0xF0F1F5, a);
    const ImU32 c_cor = HexCol(0xE6E7EC, a);
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(cx, cy), c_cor, c_edge, c_mid, c_edge);
    dl->AddRectFilledMultiColor(ImVec2(cx, 0.0f), ImVec2(display.x, cy), c_edge, c_cor, c_edge, c_mid);
    dl->AddRectFilledMultiColor(ImVec2(0.0f, cy), ImVec2(cx, display.y), c_edge, c_mid, c_edge, c_cor);
    dl->AddRectFilledMultiColor(ImVec2(cx, cy), display, c_mid, c_edge, c_cor, c_edge);
  }
  else
  {
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), display, HexCol(0x000000, a));
  }

  // 2. Phase 1 corner brackets & DS-BIOS tag (vector dot fixes missing bullet glyph in RobotoMono)
  if (!is_oled_visual)
  {
    const float inset = S(24.0f);
    const float arm = S(24.0f);
    const float bt = std::max(1.5f, S(2.0f));
    const ImU32 bc = Rgba(20, 22, 27, 0.18f * a);
    // TL
    dl->AddRectFilled(ImVec2(inset, inset), ImVec2(inset + arm, inset + bt), bc);
    dl->AddRectFilled(ImVec2(inset, inset), ImVec2(inset + bt, inset + arm), bc);
    // TR
    dl->AddRectFilled(ImVec2(display.x - inset - arm, inset), ImVec2(display.x - inset, inset + bt), bc);
    dl->AddRectFilled(ImVec2(display.x - inset - bt, inset), ImVec2(display.x - inset, inset + arm), bc);
    // BL
    dl->AddRectFilled(ImVec2(inset, display.y - inset - bt), ImVec2(inset + arm, display.y - inset), bc);
    dl->AddRectFilled(ImVec2(inset, display.y - inset - arm), ImVec2(inset + bt, display.y - inset), bc);
    // BR
    dl->AddRectFilled(ImVec2(display.x - inset - arm, display.y - inset - bt),
                      ImVec2(display.x - inset, display.y - inset), bc);
    dl->AddRectFilled(ImVec2(display.x - inset - bt, display.y - inset - arm),
                      ImVec2(display.x - inset, display.y - inset), bc);

    const float tag_px = S(11.5f);
    DrawTrackedBulletLine(dl, mono_font, tag_px, ImVec2(S(60.0f), S(28.0f)), Rgba(20, 22, 27, 0.52f * a),
                          "DS-BIOS", "REV 1.0", tag_px * 0.16f);
  }

  // Hero transform (no CRT raster squeeze)
  const ImVec2 hero_center(display.x * 0.5f, display.y * 0.5f);
  const float hero_sx = 1.0f;
  const float hero_sy = 1.0f;

  // 3. Isometric Diamond Shockwaves (Phase 2 OLED Impact)
  if (is_oled_visual && !reduce_animations)
  {
    const float dt2 = elapsed - kPhase2Start;
    const ImVec2 sw_center = Pt(640.0f, 304.0f);
    const auto draw_ring = [&](float delay, float dur, float s0, float s1, unsigned int hex, float a0, float w0,
                               float w1) {
      const float u = (dt2 - delay) / dur;
      if (u < 0.0f || u > 1.0f)
        return;
      const float e = EaseCrisp(u);
      const float sc = s0 + (s1 - s0) * e;
      const float ra = a0 * (1.0f - e) * a;
      const float rw = std::max(0.6f, S(w0 + (w1 - w0) * e));
      const float rx = S(190.0f) * sc;
      const float ry = S(105.5f) * sc;
      ImVec2 pts[4] = {
        {sw_center.x, sw_center.y - ry},
        {sw_center.x + rx, sw_center.y},
        {sw_center.x, sw_center.y + ry},
        {sw_center.x - rx, sw_center.y},
      };
      dl->AddPolyline(pts, 4, HexCol(hex, ra), ImDrawFlags_Closed, rw);
    };
    draw_ring(0.0f, 0.85f, 0.35f, 2.15f, 0xFFB800, 0.95f, 4.0f, 0.5f);
    draw_ring(0.08f, 1.05f, 0.28f, 2.65f, 0xFF6B00, 0.85f, 3.0f, 0.3f);
  }

  // 4. Shared Voxel Duck Stage (256x256 logical centered around 640, 276)
  const float stage_sz = S(268.0f);
  const ImVec2 stage_min(display.x * 0.5f - stage_sz * 0.5f, Pt(640.0f, 276.0f).y - stage_sz * 0.5f + exit_duck_dy);

  // Subtle OLED floor shadow directly under duck feet
  if (is_oled_visual && duck_alpha > 0.002f)
  {
    const ImVec2 sh_c(display.x * 0.5f, stage_min.y + stage_sz * 0.875f);
    DrawRadialGlow(dl, sh_c, stage_sz * 0.28f, stage_sz * 0.068f, 160, 175, 200, 0.22f * duck_alpha, 6);
    DrawRadialGlow(dl, sh_c, stage_sz * 0.19f, stage_sz * 0.045f, 255, 140, 0, 0.12f * duck_alpha, 5);
  }

  // Duck impact punch (Phase 2)
  float duck_scale = exit_duck_scale;
  float white_mix = 0.0f;
  if (in_hard_cut)
  {
    const float u = Clamp01((elapsed - kCutStart) / (kPhase2Start - kCutStart));
    white_mix = (u < 0.45f) ? (0.45f * (u / 0.45f)) : (0.45f * (1.0f - (u - 0.45f) / 0.55f));
  }
  else if (is_oled_visual && !reduce_animations)
  {
    const float u = Clamp01((elapsed - kPhase2Start) / 0.55f);
    if (u < 0.22f)
    {
      const float k = EaseCrisp(u / 0.22f);
      duck_scale = 0.84f + (1.03f - 0.84f) * k;
      white_mix = 0.52f * (1.0f - k) + 0.14f * k;
    }
    else
    {
      const float k = EaseCrisp((u - 0.22f) / 0.78f);
      duck_scale = 1.03f - 0.03f * k;
      white_mix = 0.14f * (1.0f - k);
    }
  }

  // Build per-part animation transforms
  PartTransform t_sh, t_lb, t_lf, t_tail, t_body, t_head, t_el, t_er, t_beak;
  if (!is_oled_visual)
  {
    t_body = SnapDrop(elapsed, 0.30f, 0.34f, -44.0f, 1.08f);
    t_sh = SnapPop(elapsed, 0.30f, 0.22f, 0.2f);
    t_lb = SnapDrop(elapsed, 0.54f, 0.24f, -20.0f, 1.0f);
    t_lf = SnapDrop(elapsed, 0.64f, 0.24f, -20.0f, 1.0f);
    t_head = SnapDrop(elapsed, 0.84f, 0.32f, -46.0f, 1.06f);
    t_beak = SnapSlide(elapsed, 1.06f, 0.24f, -26.0f, -15.0f);
    t_el = SnapPop(elapsed, 1.22f, 0.16f, 0.2f);
    t_er = SnapPop(elapsed, 1.30f, 0.16f, 0.2f);
    t_tail = SnapPop(elapsed, 1.44f, 0.24f, 0.5f, 18.0f);
    // Crisp eye blink at 2.35s
    if (elapsed >= 2.35f && elapsed < 2.49f)
    {
      const float bu = (elapsed - 2.35f) / 0.14f;
      const float blink_sy = (bu < 0.45f) ? (1.0f - 0.88f * (bu / 0.45f)) : (0.12f + 0.88f * ((bu - 0.45f) / 0.55f));
      t_el.sy *= blink_sy;
      t_er.sy *= blink_sy;
    }
  }
  else
  {
    t_sh.visible = false;
  }

  DuckDrawCtx dctx{dl, stage_min, stage_sz / 512.0f, hero_center, hero_sx, hero_sy, duck_scale, white_mix, duck_alpha};

  // Exact painter's order from buildVoxelDuck()
  if (t_sh.visible)
  {
    dctx.FlatShadow({{{-3.0f, 14.2f, 3.0f}, {0.0f, 14.2f, 3.0f}, {0.0f, 14.2f, 6.0f}, {-3.0f, 14.2f, 6.0f}}}, t_sh);
    dctx.FlatShadow({{{14.0f, 14.6f, 2.5f}, {18.0f, 14.6f, 2.5f}, {18.0f, 14.6f, 6.5f}, {14.0f, 14.6f, 6.5f}}}, t_sh);
    dctx.FlatShadow({{{0.0f, 5.0f, 0.0f}, {9.0f, 5.0f, 0.0f}, {9.0f, 5.0f, 9.0f}, {0.0f, 5.0f, 9.0f}}}, t_sh);
    dctx.FlatShadow({{{5.3f, 0.0f, 1.2f}, {9.5f, 0.0f, 1.2f}, {9.5f, 0.0f, 3.2f}, {5.3f, 0.0f, 3.2f}}}, t_sh);
    dctx.FlatShadow({{{5.3f, 0.0f, 5.8f}, {9.5f, 0.0f, 5.8f}, {9.5f, 0.0f, 7.8f}, {5.3f, 0.0f, 7.8f}}}, t_sh);
  }
  DrawLeg(dctx, 1.2f, 3.2f, t_lb);
  DrawLeg(dctx, 5.8f, 7.8f, t_lf);
  {
    const ImVec2 tp(186.0f, 195.0f);
    dctx.BoxFaces(-3.0f, 0.0f, 14.2f, 17.2f, 3.0f, 6.0f, 0xFFC800, 0xFF6D00, 0xFF9E00, t_tail, tp);
    dctx.Outline({{{-2.78f, 17.2f, 3.22f}, {-0.22f, 17.2f, 3.22f}, {-0.22f, 17.2f, 5.78f}, {-2.78f, 17.2f, 5.78f}}},
                 0xFFDF45, 2.6f, t_tail, tp);
  }
  {
    const ImVec2 bp(246.0f, 278.0f);
    dctx.BoxFaces(0.0f, 9.0f, 5.0f, 14.0f, 0.0f, 9.0f, 0xFFC800, 0xFF6B00, 0xFFD200, t_body, bp);
    dctx.Quad({{{5.85f, 14.0f, 0.45f}, {9.0f, 14.0f, 0.45f}, {9.0f, 14.0f, 8.6f}, {5.85f, 14.0f, 8.6f}}},
              0xB43C00, 0.16f, t_body, bp, false);
    dctx.Quad({{{5.85f, 13.45f, 9.0f}, {9.0f, 13.45f, 9.0f}, {9.0f, 14.0f, 9.0f}, {5.85f, 14.0f, 9.0f}}},
              0x8C2800, 0.20f, t_body, bp, false);
  }
  {
    const ImVec2 hp(266.0f, 175.0f);
    dctx.BoxFaces(6.0f, 14.0f, 14.0f, 22.0f, 0.5f, 8.5f, 0xFFC900, 0xFF6E00, 0xFFA000, t_head, hp);
    dctx.Outline({{{6.22f, 22.0f, 0.72f}, {13.78f, 22.0f, 0.72f}, {13.78f, 22.0f, 8.28f}, {6.22f, 22.0f, 8.28f}}},
                 0xFFDF45, 3.0f, t_head, hp);
  }
  {
    const ImVec2 ep_l = ProjectIso(14.0f, 18.5f, 6.5f);
    dctx.Quad({{{14.0f, 17.4f, 5.7f}, {14.0f, 17.4f, 7.3f}, {14.0f, 19.6f, 7.3f}, {14.0f, 19.6f, 5.7f}}},
              0x3B3B3B, 1.0f, t_el, ep_l, false);
    const ImVec2 ep_r = ProjectIso(14.0f, 18.5f, 2.5f);
    dctx.Quad({{{14.0f, 17.4f, 1.7f}, {14.0f, 17.4f, 3.3f}, {14.0f, 19.6f, 3.3f}, {14.0f, 19.6f, 1.7f}}},
              0x3B3B3B, 1.0f, t_er, ep_r, false);
  }
  {
    const ImVec2 bkp(325.0f, 210.0f);
    dctx.Quad({{{14.0f, 14.0f, 2.5f}, {14.0f, 14.0f, 6.5f}, {14.0f, 14.6f, 6.5f}, {14.0f, 14.6f, 2.5f}}},
              0x8C1E00, 0.18f, t_beak, bkp, false);
    dctx.BoxFaces(14.0f, 18.0f, 14.6f, 15.85f, 2.5f, 6.5f, 0xFF4E00, 0xD93800, 0xFF7A00, t_beak, bkp);
  }

  // 5. Wordmark Lockups
  if (!is_oled_visual && elapsed >= 1.05f)
  {
    const float wu = Clamp01((elapsed - 1.05f) / 0.42f);
    const float we = EaseCrisp(wu);
    const float w_px = S(52.0f);
    const float w_track = w_px * 0.14f;
    const char* word = "DUCKSTATION";
    const float ww = MeasureTracked(disp_font, w_px, word, w_track);
    const float wx = display.x * 0.5f - ww * 0.5f;
    const float wy = Pt(640.0f, 434.0f).y;
    const float clip_r = wx + ww * we + S(12.0f);
    dl->PushClipRect(ImVec2(wx - S(8.0f), wy - S(8.0f)), ImVec2(clip_r, wy + S(130.0f)), true);
    DrawTracked(dl, disp_font, w_px, ImVec2(wx, wy), HexCol(0x14161B, a * we), word, w_track, S(1.0f));
    dl->PopClipRect();

    // Faded center horizontal rule
    const float rule_hw = S(142.0f) * we;
    const float ry = wy + w_px + S(10.0f);
    const ImU32 rm = Rgba(20, 22, 27, 0.38f * a * we);
    const ImU32 rz = Rgba(20, 22, 27, 0.0f);
    dl->AddRectFilledMultiColor(ImVec2(display.x * 0.5f - rule_hw, ry),
                                ImVec2(display.x * 0.5f, ry + std::max(1.0f, S(1.5f))), rz, rm, rm, rz);
    dl->AddRectFilledMultiColor(ImVec2(display.x * 0.5f, ry),
                                ImVec2(display.x * 0.5f + rule_hw, ry + std::max(1.0f, S(1.5f))), rm, rz, rz, rm);

    // Orange pip + BIOS monospace subtitle
    const float sub_px = S(13.0f);
    const float sub_tr = sub_px * 0.20f;
    const char* sub = "PS1 EMULATION SYSTEM // BIOS 1.0";
    const float sw = MeasureTracked(mono_font, sub_px, sub, sub_tr);
    const float pip = S(7.0f);
    const float gap = S(9.0f);
    const float sx0 = display.x * 0.5f - (pip + gap + sw) * 0.5f;
    const float sy0 = ry + S(11.0f);
    dl->AddRectFilled(ImVec2(sx0, sy0 + (sub_px - pip) * 0.5f), ImVec2(sx0 + pip, sy0 + (sub_px + pip) * 0.5f),
                      HexCol(0xFF6B00, a * we));
    DrawTracked(dl, mono_font, sub_px, ImVec2(sx0 + pip + gap, sy0), HexCol(0x525866, a * we), sub, sub_tr);
  }
  else if (is_oled_visual && text_alpha > 0.002f && (reduce_animations || elapsed >= kPhase2Start + 0.33f))
  {
    const float wu = reduce_animations ? 1.0f : Clamp01((elapsed - (kPhase2Start + 0.33f)) / 0.36f);
    const float we = EaseCrisp(wu);
    const float dy_off = S(10.0f) * (1.0f - we) + exit_text_dy;
    const float w_px = S(54.0f);
    const float w_track = -w_px * 0.015f;
    const char* word = "DuckStation";
    const float ww = MeasureTracked(disp_font, w_px, word, w_track);
    const float wx = display.x * 0.5f - ww * 0.5f;
    const float wy = Pt(640.0f, 434.0f).y + dy_off;
    // Crisp pure white lockup (no CRT phosphor halo)
    DrawTracked(dl, disp_font, w_px, ImVec2(wx, wy), Rgba(255, 255, 255, text_alpha * we), word, w_track, S(0.5f));

    const float sub_px = S(13.5f);
    const float sub_tr = sub_px * 0.28f;
    const char* sub = "PS1 EMULATION ENGINE";
    const float sw = MeasureTracked(mono_font, sub_px, sub, sub_tr);
    DrawTracked(dl, mono_font, sub_px, ImVec2(display.x * 0.5f - sw * 0.5f, wy + w_px + S(9.0f)),
                HexCol(0x9BA3B4, text_alpha * we), sub, sub_tr);
  }

  // 6. Phase 2 Bottom Micro-Footer + Blinking Amber READY Square (crisp vector dots)
  if (is_oled_visual && text_alpha > 0.002f && (reduce_animations || elapsed >= kPhase2Start + 1.15f))
  {
    const float fu = reduce_animations ? 1.0f : Clamp01((elapsed - (kPhase2Start + 1.15f)) / 0.28f);
    const float fa = fu * text_alpha;
    const float f_px = S(11.0f);
    const float f_tr = f_px * 0.20f;
    const char* l1_a = "DUCKSTATION";
    const char* l1_b = "32-BIT EMULATION SYSTEM";
    const char* l2_a = "OPEN SOURCE SOFTWARE";
    const char* l2_b = "READY";
    const float w1 = MeasureTrackedBulletLine(mono_font, f_px, l1_a, l1_b, f_tr);
    const float w2 = MeasureTrackedBulletLine(mono_font, f_px, l2_a, l2_b, f_tr);
    const float fy = display.y - S(58.0f) + exit_text_dy * 0.5f;
    DrawTrackedBulletLine(dl, mono_font, f_px, ImVec2(display.x * 0.5f - w1 * 0.5f, fy), HexCol(0x8A909E, fa),
                          l1_a, l1_b, f_tr);
    const float sq = S(6.0f);
    const float gap = S(8.0f);
    const float x2 = display.x * 0.5f - (w2 + gap + sq) * 0.5f;
    const float y2 = fy + f_px + S(7.0f);
    DrawTrackedBulletLine(dl, mono_font, f_px, ImVec2(x2, y2), Rgba(255, 255, 255, 0.66f * fa), l2_a, l2_b, f_tr);
    const bool blink_on = reduce_animations || (std::fmod(std::max(0.0f, elapsed - kPhase2Start), 0.90f) < 0.45f);
    const float ba = (blink_on ? 1.0f : 0.22f) * fa;
    const ImVec2 sq_min(x2 + w2 + gap, y2 + (f_px - sq) * 0.5f);
    if (blink_on)
      dl->AddCircleFilled(ImVec2(sq_min.x + sq * 0.5f, sq_min.y + sq * 0.5f), S(7.0f),
                          Rgba(255, 184, 0, 0.22f * fa), 16);
    dl->AddRectFilled(sq_min, ImVec2(sq_min.x + sq, sq_min.y + sq), HexCol(0xFFB800, ba));
  }

  // 7. Crisp White Sync Flash Transition (3.55s - 3.72s)
  if (in_hard_cut)
  {
    const float u = Clamp01((elapsed - kCutStart) / (kPhase2Start - kCutStart));
    const float fa = (u < 0.35f) ? (0.80f * (u / 0.35f)) : (0.80f * (1.0f - (u - 0.35f) / 0.65f));
    dl->AddRectFilled(ImVec2(0, 0), display, Rgba(255, 255, 255, fa * a));
  }

  // 8. Clean Fade-In from Black (0.00s - 0.22s)
  if (!reduce_animations && elapsed < kWakeEnd)
  {
    const float fade_a = 1.0f - Smoothstep(elapsed / kWakeEnd);
    dl->AddRectFilled(ImVec2(0, 0), display, Rgba(0, 0, 0, fade_a * a));
  }
}

} // namespace NXStartupScreen
