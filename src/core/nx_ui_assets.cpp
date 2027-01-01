// SPDX-License-Identifier: GPL-3.0-or-later
#include "nx_ui_assets.h"
#include "nx_controller_indicators.h"

#include "util/gpu_device.h"
#include "util/imgui_fullscreen.h"
#include "util/switch_input_policy.h"
#include "util/switch_input_source.h"

#include "fmt/format.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace NXUIAssets {
namespace {

constexpr std::array<const char*, static_cast<size_t>(PromptIcon::Count)> kPromptFilled = {
  "nx/prompts/switch_button_a.png",
  "nx/prompts/switch_button_b.png",
  "nx/prompts/switch_button_x.png",
  "nx/prompts/switch_button_y.png",
  "nx/prompts/switch_button_plus.png",
  "nx/prompts/switch_button_minus.png",
  "nx/prompts/switch_button_l.png",
  "nx/prompts/switch_button_r.png",
  "nx/prompts/switch_button_zl.png",
  "nx/prompts/switch_button_zr.png",
  "nx/prompts/switch_dpad.png",
  "nx/prompts/switch_stick_l.png",
  "nx/prompts/switch_stick_r.png",
  "nx/prompts/switch_stick_l_press.png",
  "nx/prompts/switch_stick_r_press.png",
};

constexpr std::array<const char*, static_cast<size_t>(PromptIcon::Count)> kPromptOutline = {
  "nx/prompts/switch_button_a_outline.png",
  "nx/prompts/switch_button_b_outline.png",
  "nx/prompts/switch_button_x_outline.png",
  "nx/prompts/switch_button_y_outline.png",
  "nx/prompts/switch_button_plus_outline.png",
  "nx/prompts/switch_button_minus_outline.png",
  "nx/prompts/switch_button_l_outline.png",
  "nx/prompts/switch_button_r_outline.png",
  "nx/prompts/switch_button_zl.png",
  "nx/prompts/switch_button_zr.png",
  "nx/prompts/switch_dpad_none.png",
  "nx/prompts/switch_stick_l.png",
  "nx/prompts/switch_stick_r.png",
  "nx/prompts/switch_stick_l_press.png",
  "nx/prompts/switch_stick_r_press.png",
};

constexpr std::array<const char*, static_cast<size_t>(ControllerLayer::Count)> kControllerLayerFiles = {
  "nx/controllers/pro_body.png",
  "nx/controllers/pro_lines.png",
  "nx/controllers/pair_left_body.png",
  "nx/controllers/pair_left_lines.png",
  "nx/controllers/pair_right_body.png",
  "nx/controllers/pair_right_lines.png",
  "nx/controllers/horiz_left_body.png",
  "nx/controllers/horiz_left_lines.png",
  "nx/controllers/horiz_right_body.png",
  "nx/controllers/horiz_right_lines.png",
  "nx/controllers/handheld_tablet_body.png",
  "nx/controllers/handheld_tablet_lines.png",
  "nx/controllers/handheld_left_body.png",
  "nx/controllers/handheld_left_lines.png",
  "nx/controllers/handheld_right_body.png",
  "nx/controllers/handheld_right_lines.png",
};

constexpr std::array<const char*, static_cast<size_t>(TrophyIcon::Count)> kTrophyFiles = {
  "nx/trophies/trophy_complete.png",
  "nx/trophies/trophy_platinum.png",
  "nx/trophies/trophy_gold.png",
  "nx/trophies/trophy_silver.png",
  "nx/trophies/trophy_bronze.png",
};

std::array<std::shared_ptr<GPUTexture>, static_cast<size_t>(PromptIcon::Count)> s_prompts_filled;
std::array<std::shared_ptr<GPUTexture>, static_cast<size_t>(PromptIcon::Count)> s_prompts_outline;
std::array<std::shared_ptr<GPUTexture>, static_cast<size_t>(ControllerLayer::Count)> s_controllers;
std::array<std::shared_ptr<GPUTexture>, static_cast<size_t>(TrophyIcon::Count)> s_trophies;
bool s_initialized = false;

std::shared_ptr<GPUTexture> LoadOptional(const char* rel_path)
{
  return ImGuiFullscreen::LoadTexture(rel_path);
}

} // namespace

void Initialize()
{
  if (s_initialized || !g_gpu_device)
    return;
  for (size_t i = 0; i < kPromptFilled.size(); i++)
    s_prompts_filled[i] = LoadOptional(kPromptFilled[i]);
  for (size_t i = 0; i < kPromptOutline.size(); i++)
    s_prompts_outline[i] = LoadOptional(kPromptOutline[i]);
  for (size_t i = 0; i < kControllerLayerFiles.size(); i++)
    s_controllers[i] = LoadOptional(kControllerLayerFiles[i]);
  for (size_t i = 0; i < kTrophyFiles.size(); i++)
    s_trophies[i] = LoadOptional(kTrophyFiles[i]);
  s_initialized = true;
}

void Shutdown()
{
  for (auto& t : s_prompts_filled) t.reset();
  for (auto& t : s_prompts_outline) t.reset();
  for (auto& t : s_controllers) t.reset();
  for (auto& t : s_trophies) t.reset();
  s_initialized = false;
}

GPUTexture* GetPromptTexture(PromptIcon icon, bool outline)
{
  if (!s_initialized)
    Initialize();
  const size_t idx = static_cast<size_t>(icon);
  if (idx >= static_cast<size_t>(PromptIcon::Count))
    return nullptr;
  if (outline && s_prompts_outline[idx])
    return s_prompts_outline[idx].get();
  return s_prompts_filled[idx].get();
}

GPUTexture* GetControllerLayerTexture(ControllerLayer layer)
{
  if (!s_initialized)
    Initialize();
  const size_t idx = static_cast<size_t>(layer);
  return idx < s_controllers.size() ? s_controllers[idx].get() : nullptr;
}

GPUTexture* GetTrophyTexture(TrophyIcon icon)
{
  if (!s_initialized)
    Initialize();
  const size_t idx = static_cast<size_t>(icon);
  return idx < s_trophies.size() ? s_trophies[idx].get() : nullptr;
}

float MeasurePromptItem(PromptIcon icon, const char* label, float font_size, float icon_size)
{
  (void)icon;
  ImFont* f = ImGuiFullscreen::g_medium_font ? ImGuiFullscreen::g_medium_font : ImGui::GetFont();
  const float fs = ImGuiFullscreen::LayoutScale(font_size);
  const float is = ImGuiFullscreen::LayoutScale(icon_size);
  const float gap = ImGuiFullscreen::LayoutScale(7.5f);
  const float tw = label && *label ? f->CalcTextSizeA(fs, FLT_MAX, 0.0f, label).x : 0.0f;
  return is + (tw > 0.0f ? gap + tw : 0.0f);
}

void DrawPromptItem(ImDrawList* dl, PromptIcon icon, const char* label, ImVec2 pos, float font_size, float icon_size,
                    bool outline, ImU32 text_col, ImU32 tint_col)
{
  const float fs = ImGuiFullscreen::LayoutScale(font_size);
  const float is = ImGuiFullscreen::LayoutScale(icon_size);
  const float gap = ImGuiFullscreen::LayoutScale(7.5f);
  ImFont* f = ImGuiFullscreen::g_medium_font ? ImGuiFullscreen::g_medium_font : ImGui::GetFont();

  const float iy = std::floor(pos.y - is * 0.5f + 0.5f);
  if (GPUTexture* tex = GetPromptTexture(icon, outline))
  {
    dl->AddImage(tex, ImVec2(std::floor(pos.x + 0.5f), iy),
                 ImVec2(std::floor(pos.x + is + 0.5f), iy + is), ImVec2(0, 0), ImVec2(1, 1), tint_col);
  }
  else
  {
    const float r = is * 0.44f;
    dl->AddCircleFilled(ImVec2(pos.x + is * 0.5f, pos.y), r, text_col, 24);
  }

  if (label && *label)
  {
    const float ty = std::floor(pos.y - fs * 0.52f + 0.5f);
    dl->AddText(f, fs, ImVec2(std::floor(pos.x + is + gap + 0.5f), ty), text_col, label);
  }
}

int DrawPromptBar(std::span<const PromptItem> items, float right_x, float center_y, float font_size, float icon_size,
                  bool outline, ImU32 text_col, ImU32 icon_tint)
{
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float gap = ImGuiFullscreen::LayoutScale(24.0f);
  const float hit_pad_x = ImGuiFullscreen::LayoutScale(8.0f);
  const float hit_h = ImGuiFullscreen::LayoutScale(icon_size + 14.0f);
  float total_w = 0.0f;
  for (size_t i = 0; i < items.size(); i++)
  {
    if (i > 0) total_w += gap;
    total_w += MeasurePromptItem(items[i].icon, items[i].label, font_size, icon_size);
  }

  float x = right_x - total_w;
  int clicked_idx = -1;
  for (size_t i = 0; i < items.size(); i++)
  {
    const float w = MeasurePromptItem(items[i].icon, items[i].label, font_size, icon_size);
    ImGui::PushID(static_cast<int>(i) + 9200);
    ImGui::SetCursorScreenPos(ImVec2(x - hit_pad_x, center_y - hit_h * 0.5f));
    const bool hit = ImGui::InvisibleButton("##prompt", ImVec2(w + hit_pad_x * 2.0f, hit_h));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    if (hovered)
    {
      dl->AddRectFilled(ImVec2(x - hit_pad_x, center_y - hit_h * 0.5f),
                        ImVec2(x + w + hit_pad_x, center_y + hit_h * 0.5f),
                        IM_COL32(128, 150, 190, 32), ImGuiFullscreen::LayoutScale(8.0f));
    }
    DrawPromptItem(dl, items[i].icon, items[i].label, ImVec2(x, center_y), font_size, icon_size, outline, text_col,
                   icon_tint);
    if (hit)
    {
      clicked_idx = static_cast<int>(i);
      if (items[i].on_click)
        items[i].on_click(items[i].user_data);
    }
    x += w + gap;
  }
  return clicked_idx;
}

void DrawRealisticControllersBar(ImDrawList* dl, float left_x, float center_y, ImU32 text_col, ImU32 muted_col,
                                 bool dark_theme)
{
#ifdef __SWITCH__
  using namespace NXControllerIndicators;
  ImFont* f = ImGuiFullscreen::g_medium_font ? ImGuiFullscreen::g_medium_font : ImGui::GetFont();
  const auto S = [](float v) { return ImGuiFullscreen::LayoutScale(v); };
  const auto snap = [](float v) { return std::floor(v + 0.5f); };

  const float unit_gap = S(kUnitSpacing);
  const float icon_to_num = S(6.5f);
  const float num_px = S(15.5f);
  const float led_sz = S(4.0f);
  const float led_gap = S(2.8f);
  const float led_row_w = led_sz * 4.0f + led_gap * 3.0f;
  const float icon_h = S(kIconHeight);
  const float total_inner_h = S(kLedStripHeight + kLedToIconGap + kIconHeight);
  const ImU32 led_off = dark_theme ? IM_COL32(255, 255, 255, 42) : IM_COL32(20, 30, 48, 48);
  const ImU32 led_on = dark_theme ? IM_COL32(92, 230, 118, 255) : IM_COL32(22, 163, 74, 255);
  const ImU32 led_on_inactive = dark_theme ? IM_COL32(245, 180, 74, 205) : IM_COL32(180, 118, 24, 210);

  const auto draw_layer = [&](ControllerLayer layer, ImVec2 a, ImVec2 b, ImU32 tint) {
    if (GPUTexture* tex = GetControllerLayerTexture(layer))
      dl->AddImage(tex, a, b, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), tint);
  };

  const auto draw_leds = [&](float icon_cx, float strip_top, u32 player_idx, bool active, bool dim_all) {
    const u8 mask = dim_all ? 0u : PlayerLedMask(player_idx);
    const float lx0 = snap(icon_cx - led_row_w * 0.5f);
    const float ly0 = snap(strip_top + (S(kLedStripHeight) - led_sz) * 0.5f);
    for (int b = 0; b < 4; b++)
    {
      const bool lit = ((mask >> b) & 1u) != 0;
      const ImVec2 la(lx0 + b * (led_sz + led_gap), ly0);
      const ImVec2 lb(la.x + led_sz, la.y + led_sz);
      if (lit && active && dark_theme)
        dl->AddCircleFilled(ImVec2((la.x + lb.x) * 0.5f, (la.y + lb.y) * 0.5f), led_sz * 0.90f,
                            IM_COL32(92, 230, 118, 56), 12);
      dl->AddRectFilled(la, lb, lit ? (active ? led_on : led_on_inactive) : led_off, S(1.0f));
    }
  };

  const auto with_alpha = [](ImU32 col, float scale) -> ImU32 {
    const ImU32 a = static_cast<ImU32>(std::clamp(std::lround(((col >> IM_COL32_A_SHIFT) & 0xFFu) * scale), 0L, 255L));
    return (col & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
  };

  float x = left_x;
  int drawn = 0;

  for (u32 p = 0; p < SwitchInputSource::NUM_CONTROLLERS && drawn < 4; p++)
  {
    const auto ind = SwitchInputSource::GetControllerIndicator(p);
    if (!ind.physical || ind.style == 0)
      continue;

    const ControllerKind kind = ClassifyStyle(ind.style);
    if (kind == ControllerKind::None)
      continue;

    const float alpha = ind.connected ? 1.0f : 0.48f;
    const float icon_w = S(IconLogicalWidth(kind));
    const std::string num = fmt::format("{}", p + 1);
    const ImVec2 num_sz = f->CalcTextSizeA(num_px, FLT_MAX, 0.0f, num.c_str());

    const float inner_top = center_y - total_inner_h * 0.5f;
    const float icon_x = snap(x);
    const float icon_y = snap(inner_top + S(kLedStripHeight + kLedToIconGap));
    const float icon_cx = icon_x + icon_w * 0.5f;

    draw_leds(icon_cx, inner_top, p, ind.connected, false);

    if (kind == ControllerKind::Handheld)
    {
      const ImVec2 a(icon_x, icon_y);
      const ImVec2 b(icon_x + icon_w, icon_y + icon_h);
      const ImU32 tab_body = dark_theme ? IM_COL32(24, 30, 42, static_cast<int>(255 * alpha))
                                        : IM_COL32(78, 88, 104, static_cast<int>(255 * alpha));
      const ImU32 tab_line = dark_theme ? IM_COL32(220, 230, 245, static_cast<int>(255 * alpha))
                                        : IM_COL32(24, 34, 52, static_cast<int>(255 * alpha));
      draw_layer(ControllerLayer::HandheldTabletBody, a, b, tab_body);
      draw_layer(ControllerLayer::HandheldTabletLines, a, b, tab_line);

      const auto lc = ResolvePartColors(ind.left_body_rgba, ind.left_btn_rgba, dark_theme, alpha);
      const auto rc = ResolvePartColors(ind.right_body_rgba, ind.right_btn_rgba, dark_theme, alpha);
      if (ind.halves_mask & 0x1)
      {
        draw_layer(ControllerLayer::HandheldLeftBody, a, b, lc.body);
        draw_layer(ControllerLayer::HandheldLeftLines, a, b, lc.detail);
      }
      else
      {
        draw_layer(ControllerLayer::HandheldLeftLines, a, b, with_alpha(lc.outline, 0.42f));
      }
      if (ind.halves_mask & 0x2)
      {
        draw_layer(ControllerLayer::HandheldRightBody, a, b, rc.body);
        draw_layer(ControllerLayer::HandheldRightLines, a, b, rc.detail);
      }
      else
      {
        draw_layer(ControllerLayer::HandheldRightLines, a, b, with_alpha(rc.outline, 0.42f));
      }
    }
    else if (kind == ControllerKind::JoyConPair)
    {
      const ImVec2 a(icon_x, icon_y);
      const ImVec2 b(icon_x + icon_w, icon_y + icon_h);
      const auto lc = ResolvePartColors(ind.left_body_rgba, ind.left_btn_rgba, dark_theme, alpha);
      const auto rc = ResolvePartColors(ind.right_body_rgba, ind.right_btn_rgba, dark_theme, alpha);
      if (ind.halves_mask & 0x1)
      {
        draw_layer(ControllerLayer::PairLeftBody, a, b, lc.body);
        draw_layer(ControllerLayer::PairLeftLines, a, b, lc.detail);
      }
      else
      {
        draw_layer(ControllerLayer::PairLeftLines, a, b, with_alpha(lc.outline, 0.42f));
      }
      if (ind.halves_mask & 0x2)
      {
        draw_layer(ControllerLayer::PairRightBody, a, b, rc.body);
        draw_layer(ControllerLayer::PairRightLines, a, b, rc.detail);
      }
      else
      {
        draw_layer(ControllerLayer::PairRightLines, a, b, with_alpha(rc.outline, 0.42f));
      }
    }
    else if (kind == ControllerKind::JoyConLeftHorizontal || kind == ControllerKind::JoyConRightHorizontal)
    {
      const bool is_left = (kind == ControllerKind::JoyConLeftHorizontal);
      const u32 body_raw = is_left ? (ind.left_body_rgba ? ind.left_body_rgba : ind.single_body_rgba)
                                   : (ind.right_body_rgba ? ind.right_body_rgba : ind.single_body_rgba);
      const u32 btn_raw = is_left ? (ind.left_btn_rgba ? ind.left_btn_rgba : ind.single_btn_rgba)
                                  : (ind.right_btn_rgba ? ind.right_btn_rgba : ind.single_btn_rgba);
      const auto jc = ResolvePartColors(body_raw, btn_raw, dark_theme, alpha);
      const float h_jc = S(16.5f);
      const float hy0 = snap(icon_y + (icon_h - h_jc) * 0.5f);
      const ImVec2 a(icon_x, hy0);
      const ImVec2 b(icon_x + icon_w, hy0 + h_jc);
      draw_layer(is_left ? ControllerLayer::HorizLeftBody : ControllerLayer::HorizRightBody, a, b, jc.body);
      draw_layer(is_left ? ControllerLayer::HorizLeftLines : ControllerLayer::HorizRightLines, a, b, jc.detail);
    }
    else
    {
      const auto pc = ResolvePartColors(ind.single_body_rgba, ind.single_btn_rgba, dark_theme, alpha);
      const ImVec2 a(icon_x, icon_y);
      const ImVec2 b(icon_x + icon_w, icon_y + icon_h);
      draw_layer(ControllerLayer::ProBody, a, b, pc.body);
      draw_layer(ControllerLayer::ProLines, a, b, pc.detail);
    }

    const float nx = snap(icon_x + icon_w + icon_to_num);
    const float ny = snap(icon_y + (icon_h - num_sz.y) * 0.50f);
    dl->AddText(f, num_px, ImVec2(nx, ny), ind.connected ? text_col : muted_col, num.c_str());

    x = nx + num_sz.x + unit_gap;
    drawn++;
  }

  if (drawn == 0)
  {
    const float icon_w = S(IconLogicalWidth(ControllerKind::ProController));
    const char* label = "No Controller";
    const float lpx = S(14.5f);
    const ImVec2 lsz = f->CalcTextSizeA(lpx, FLT_MAX, 0.0f, label);
    const float inner_top = center_y - total_inner_h * 0.5f;
    const float icon_x = snap(left_x);
    const float icon_y = snap(inner_top + S(kLedStripHeight + kLedToIconGap));
    draw_leds(icon_x + icon_w * 0.5f, inner_top, 0, false, true);
    const auto mc = ResolvePartColors(0, 0, dark_theme, 0.52f);
    draw_layer(ControllerLayer::ProLines, ImVec2(icon_x, icon_y), ImVec2(icon_x + icon_w, icon_y + icon_h),
               mc.outline);
    dl->AddText(f, lpx, ImVec2(snap(icon_x + icon_w + icon_to_num), snap(icon_y + (icon_h - lsz.y) * 0.50f)),
                muted_col, label);
  }
#else
  (void)dl; (void)left_x; (void)center_y; (void)text_col; (void)muted_col; (void)dark_theme;
#endif
}

void DrawTrophyIcon(ImDrawList* dl, TrophyIcon icon, ImVec2 center, float size, bool dimmed)
{
  const float s = ImGuiFullscreen::LayoutScale(size);
  const float a = dimmed ? 0.30f : 1.0f;

  // Soft tier aura behind earned/summary trophies
  if (!dimmed)
  {
    ImU32 aura = 0;
    if (icon == TrophyIcon::Complete100) aura = IM_COL32(59, 130, 246, 42);
    else if (icon == TrophyIcon::Platinum) aura = IM_COL32(130, 205, 255, 38);
    else if (icon == TrophyIcon::Gold) aura = IM_COL32(245, 194, 58, 32);
    else if (icon == TrophyIcon::Silver) aura = IM_COL32(210, 222, 238, 22);
    else if (icon == TrophyIcon::Bronze) aura = IM_COL32(216, 132, 74, 24);
    if (aura)
      dl->AddCircleFilled(ImVec2(center.x, center.y - s * 0.04f), s * 0.56f, aura, 28);
  }

  GPUTexture* tex = GetTrophyTexture(icon);
  if (tex && tex->GetWidth() > 0 && tex->GetHeight() > 0)
  {
    const float aspect = static_cast<float>(tex->GetWidth()) / static_cast<float>(tex->GetHeight());
    float w = s;
    float h = s;
    if (aspect > 1.0f) h = s / aspect;
    else w = s * aspect;
    const ImVec2 p0(std::floor(center.x - w * 0.5f + 0.5f), std::floor(center.y - h * 0.5f + 0.5f));
    const ImVec2 p1(p0.x + w, p0.y + h);
    dl->AddImage(tex, p0, p1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, static_cast<int>(255 * a)));
    return;
  }

  // Fallback silhouette if texture failed to load
  const ImU32 col = IM_COL32(180, 195, 220, static_cast<int>(220 * a));
  dl->AddCircleFilled(center, s * 0.32f, col, 20);
}

void DrawTexturedDisc(ImDrawList* dl, GPUTexture* art_tex, ImVec2 center, float radius, float angle_rad,
                      ImU32 art_tint, bool is_selected, bool dark_theme, ImU32 glow_color, bool is_favorite)
{
  const int segs = 48;
  const float r_out = radius;
  const float r_hub = radius * 0.28f;
  const float r_hole = radius * 0.145f;

  // Soft grounded ambient shadow
  dl->AddCircleFilled(ImVec2(center.x, center.y + r_out * 0.08f), r_out * 1.01f,
                      IM_COL32(0, 0, 0, dark_theme ? 115 : 46), segs);
  if (is_selected)
  {
    const ImVec4 gv = ImGui::ColorConvertU32ToFloat4(glow_color);
    dl->AddCircleFilled(center, r_out * 1.15f,
                        ImGui::ColorConvertFloat4ToU32(ImVec4(gv.x, gv.y, gv.z, dark_theme ? 0.28f : 0.22f)), segs);
    dl->AddCircle(center, r_out * 1.07f, glow_color, segs, ImGuiFullscreen::LayoutScale(3.2f));
  }

  // Textured annulus (real transparent center hole) via ImDrawList primitives
  const float cos_a = std::cos(angle_rad);
  const float sin_a = std::sin(angle_rad);

  if (art_tex && art_tex->GetWidth() > 0 && art_tex->GetHeight() > 0)
  {
    // Center-square UV crop so rectangular covers never stretch or distort on the circular disc.
    const float tw = static_cast<float>(art_tex->GetWidth());
    const float th = static_cast<float>(art_tex->GetHeight());
    const float uv_rx = (tw > th) ? (0.5f * th / tw) : 0.5f;
    const float uv_ry = (th > tw) ? (0.5f * tw / th) : 0.5f;

    dl->PushTextureID(static_cast<ImTextureID>(art_tex));
    dl->PrimReserve(segs * 6, segs * 2);
    const ImDrawIdx v_base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    const float r_ratio = r_hub / r_out;

    for (int i = 0; i < segs; i++)
    {
      const float theta = static_cast<float>(i) * (6.283185307f / static_cast<float>(segs));
      const float lx = std::cos(theta);
      const float ly = std::sin(theta);

      // Rotate UV around disc center (0.5, 0.5) for authentic spinning launch!
      const float u_dir = lx * cos_a - ly * sin_a;
      const float v_dir = lx * sin_a + ly * cos_a;

      const ImVec2 p_in(center.x + lx * r_hub, center.y + ly * r_hub);
      const ImVec2 p_out(center.x + lx * r_out, center.y + ly * r_out);
      const ImVec2 uv_in(0.5f + u_dir * r_ratio * uv_rx, 0.5f + v_dir * r_ratio * uv_ry);
      const ImVec2 uv_out(0.5f + u_dir * uv_rx, 0.5f + v_dir * uv_ry);

      dl->PrimWriteVtx(p_in, uv_in, art_tint);
      dl->PrimWriteVtx(p_out, uv_out, art_tint);
    }
    for (int i = 0; i < segs; i++)
    {
      const int next = (i + 1) % segs;
      const ImDrawIdx i0 = static_cast<ImDrawIdx>(v_base + i * 2);
      const ImDrawIdx o0 = static_cast<ImDrawIdx>(v_base + i * 2 + 1);
      const ImDrawIdx i1 = static_cast<ImDrawIdx>(v_base + next * 2);
      const ImDrawIdx o1 = static_cast<ImDrawIdx>(v_base + next * 2 + 1);
      dl->PrimWriteIdx(i0);
      dl->PrimWriteIdx(o0);
      dl->PrimWriteIdx(o1);
      dl->PrimWriteIdx(i0);
      dl->PrimWriteIdx(o1);
      dl->PrimWriteIdx(i1);
    }
    dl->PopTextureID();
  }
  else
  {
    // Minimal brushed metallic PS1 blank disc placeholder
    const float mid_r = (r_hub + r_out) * 0.5f;
    dl->AddCircle(center, mid_r, dark_theme ? IM_COL32(34, 42, 60, 255) : IM_COL32(180, 188, 200, 255), segs,
                  r_out - r_hub);
  }

  // Subtle iridescent/diagonal specular sheen across the upper-left and lower-right disc arcs
  const float sheen_r = (r_hub + r_out) * 0.56f;
  const float sheen_w = (r_out - r_hub) * 0.85f;
  dl->PathClear();
  dl->PathArcTo(center, sheen_r, -2.55f + angle_rad * 0.15f, -1.75f + angle_rad * 0.15f, 16);
  dl->PathStroke(IM_COL32(255, 255, 255, dark_theme ? 24 : 34), 0, sheen_w * 0.42f);
  dl->PathClear();
  dl->PathArcTo(center, sheen_r, 0.55f + angle_rad * 0.15f, 1.25f + angle_rad * 0.15f, 16);
  dl->PathStroke(IM_COL32(255, 255, 255, dark_theme ? 16 : 24), 0, sheen_w * 0.32f);

  // Authentic clear polycarbonate inner clamping ring (mirrors real PS1 CD hub)
  const float ring_mid = (r_hole + r_hub) * 0.5f;
  dl->AddCircle(center, ring_mid, dark_theme ? IM_COL32(205, 218, 238, 128) : IM_COL32(235, 240, 248, 185), segs,
                r_hub - r_hole);
  dl->AddCircle(center, r_hub, dark_theme ? IM_COL32(255, 255, 255, 110) : IM_COL32(90, 102, 120, 140), segs, 1.4f);
  dl->AddCircle(center, (r_hole + r_hub) * 0.52f,
                dark_theme ? IM_COL32(18, 24, 38, 110) : IM_COL32(120, 132, 148, 110), segs, 1.1f);
  // Crisp inner spindle rim (hole stays transparent so ambient background shows subtly through!)
  dl->AddCircle(center, r_hole, dark_theme ? IM_COL32(220, 232, 250, 140) : IM_COL32(95, 105, 120, 165), 32, 1.3f);

  // Crisp outer disc edge rim
  dl->AddCircle(center, r_out,
                is_selected ? glow_color
                            : (dark_theme ? IM_COL32(215, 228, 248, 72) : IM_COL32(70, 82, 100, 90)),
                segs, is_selected ? 2.2f : 1.2f);

  // Subtle favorite indicator jewel at upper-right rim
  if (is_favorite)
  {
    const ImVec2 fp(center.x + r_out * 0.72f, center.y - r_out * 0.72f);
    dl->AddCircleFilled(fp, ImGuiFullscreen::LayoutScale(8.5f), IM_COL32(16, 20, 30, 210), 16);
    dl->AddCircle(fp, ImGuiFullscreen::LayoutScale(8.5f), IM_COL32(250, 204, 72, 240), 16, 1.2f);
    dl->AddCircleFilled(fp, ImGuiFullscreen::LayoutScale(3.6f), IM_COL32(252, 212, 82, 255), 10);
  }
}

void DrawRotatedSymbol(ImDrawList* dl, int shape, ImVec2 center, float radius, float angle_rad, ImU32 color,
                       float thickness)
{
  const float r = radius;
  const float c = std::cos(angle_rad);
  const float s = std::sin(angle_rad);
  const auto rot = [&](float x, float y) -> ImVec2 {
    return ImVec2(center.x + x * c - y * s, center.y + x * s + y * c);
  };

  if (shape == 0) // Triangle
  {
    const ImVec2 p0 = rot(0.0f, -r);
    const ImVec2 p1 = rot(r * 0.94f, r * 0.76f);
    const ImVec2 p2 = rot(-r * 0.94f, r * 0.76f);
    dl->AddTriangle(p0, p1, p2, color, thickness);
  }
  else if (shape == 1) // Circle
  {
    dl->AddCircle(center, r * 0.88f, color, 28, thickness);
  }
  else if (shape == 2) // Cross
  {
    const float k = r * 0.74f;
    dl->AddLine(rot(-k, -k), rot(k, k), color, thickness);
    dl->AddLine(rot(k, -k), rot(-k, k), color, thickness);
  }
  else // Square
  {
    const float k = r * 0.76f;
    const ImVec2 pts[4] = {rot(-k, -k), rot(k, -k), rot(k, k), rot(-k, k)};
    dl->AddPolyline(pts, 4, color, ImDrawFlags_Closed, thickness);
  }
}

} // namespace NXUIAssets
