// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "common/types.h"
#include "imgui.h"
#include "util/switch_input_policy.h"
#include <span>
#include <utility>

class GPUTexture;

namespace NXUIAssets {

enum class PromptIcon : u8
{
  A,
  B,
  X,
  Y,
  Plus,
  Minus,
  L,
  R,
  SL,
  SR,
  ZL,
  ZR,
  DPad,
  LStick,
  RStick,
  LStickPress,
  RStickPress,
  Count
};

enum class ControllerLayer : u8
{
  Pro,
  PairLeft,
  PairRight,
  HorizLeft,
  HorizRight,
  HandheldTablet,
  HandheldLeft,
  HandheldRight,
  Count
};

enum class TrophyIcon : u8
{
  Complete100,
  Platinum,
  Gold,
  Silver,
  Bronze,
  Count
};

struct PromptItem
{
  PromptIcon icon;
  const char* label;
  void (*on_click)(void*) = nullptr;
  void* user_data = nullptr;
};

void Initialize();
void Shutdown();

constexpr PromptIcon ResolvePromptIcon(PromptIcon icon, bool single_joycon)
{
  if (!single_joycon)
    return icon;
  if (icon == PromptIcon::L)
    return PromptIcon::SL;
  if (icon == PromptIcon::R)
    return PromptIcon::SR;
  return icon;
}

constexpr std::pair<PromptIcon, PromptIcon> QuickMenuShortcutIcons(SwitchInputPolicy::QuickMenuShortcutKind kind)
{
  switch (kind)
  {
    case SwitchInputPolicy::QuickMenuShortcutKind::SingleLeftMinusL3:
      return {PromptIcon::Minus, PromptIcon::LStickPress};
    case SwitchInputPolicy::QuickMenuShortcutKind::SingleRightPlusR3:
      return {PromptIcon::Plus, PromptIcon::RStickPress};
    default:
      return {PromptIcon::LStickPress, PromptIcon::RStickPress};
  }
}

constexpr const char* QuickMenuShortcutLabel(SwitchInputPolicy::QuickMenuShortcutKind kind)
{
  switch (kind)
  {
    case SwitchInputPolicy::QuickMenuShortcutKind::SingleLeftMinusL3:
      return "Minus + L3";
    case SwitchInputPolicy::QuickMenuShortcutKind::SingleRightPlusR3:
      return "Plus + R3";
    default:
      return "L3 + R3";
  }
}

bool IsSingleJoyConPromptsActive();
SwitchInputPolicy::QuickMenuShortcutKind GetActiveQuickMenuShortcut();
GPUTexture* GetPromptTexture(PromptIcon icon, bool outline = false);
GPUTexture* GetControllerLayerTexture(ControllerLayer layer, bool hi_dpi = false);
GPUTexture* GetTrophyTexture(TrophyIcon icon);

float MeasurePromptItem(PromptIcon icon, const char* label, float font_size, float icon_size);
void DrawPromptItem(ImDrawList* dl, PromptIcon icon, const char* label, ImVec2 pos, float font_size, float icon_size,
                    bool outline, ImU32 text_col, ImU32 tint_col = IM_COL32_WHITE);
// Right-aligned contextual Kenney prompt bar. Returns index of clicked item (or -1) for touchscreen support.
int DrawPromptBar(std::span<const PromptItem> items, float right_x, float center_y, float font_size, float icon_size,
                  bool outline, ImU32 text_col, ImU32 icon_tint = IM_COL32_WHITE);

// Bottom-left realistic Nintendo Switch hardware controller indicators + player numbers (1..4).
void DrawRealisticControllersBar(ImDrawList* dl, float left_x, float center_y, ImU32 text_col, ImU32 muted_col,
                                 bool dark_theme);

// Bespoke sculpted PlayStation-inspired trophy PNG (with subtle glow & dimmed fallback).
void DrawTrophyIcon(ImDrawList* dl, TrophyIcon icon, ImVec2 center, float size, bool dimmed = false);

// Hardware-accelerated 48-segment textured annulus PS1 disc with real transparent center spindle hole,
// subtle specular sheen, silver inner clamping ring, and crisp selection halo.
void DrawTexturedDisc(ImDrawList* dl, GPUTexture* art_tex, ImVec2 center, float radius, float angle_rad,
                      ImU32 art_tint, bool is_selected, bool dark_theme, ImU32 glow_color, bool is_favorite = false);

// Smoothly rotating PlayStation geometric symbol (0=triangle, 1=circle, 2=cross, 3=square).
void DrawRotatedSymbol(ImDrawList* dl, int shape, ImVec2 center, float radius, float angle_rad, ImU32 color,
                       float thickness);

} // namespace NXUIAssets
