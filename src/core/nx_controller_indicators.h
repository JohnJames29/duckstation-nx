// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

// Pure, host-testable Nintendo Switch-native connected controller indicator logic.
// Zero libnx dependency so host regression tests compile it directly.
namespace NXControllerIndicators {

// Matches exact libnx HidNpadStyleTag bit positions.
inline constexpr uint32_t kStyleFullKey  = 1u << 0;
inline constexpr uint32_t kStyleHandheld = 1u << 1;
inline constexpr uint32_t kStyleJoyDual  = 1u << 2;
inline constexpr uint32_t kStyleJoyLeft  = 1u << 3;
inline constexpr uint32_t kStyleJoyRight = 1u << 4;
inline constexpr uint32_t kStyleGc       = 1u << 5;

enum class ControllerKind : uint8_t
{
  None = 0,
  Handheld,
  JoyConPair,
  JoyConLeftHorizontal,
  JoyConRightHorizontal,
  ProController,
};

inline ControllerKind ClassifyStyle(uint32_t style_bits)
{
  if (style_bits == 0)
    return ControllerKind::None;
  if (style_bits & kStyleHandheld)
    return ControllerKind::Handheld;
  if (style_bits & kStyleJoyDual)
    return ControllerKind::JoyConPair;
  if (style_bits & kStyleJoyLeft)
    return ControllerKind::JoyConLeftHorizontal;
  if (style_bits & kStyleJoyRight)
    return ControllerKind::JoyConRightHorizontal;
  return ControllerKind::ProController;
}

struct Rgba
{
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
  uint8_t a = 0;

  bool IsValid() const { return (r | g | b) != 0 || a != 0; }
};

// libnx RGBA8 layout (see framebuffer.h: RGBA8(r,g,b,a) = r | g<<8 | b<<16 | a<<24).
inline Rgba UnpackSwitchRgba(uint32_t raw)
{
  if (raw == 0)
    return {};
  const uint8_t r = static_cast<uint8_t>(raw & 0xFFu);
  const uint8_t g = static_cast<uint8_t>((raw >> 8) & 0xFFu);
  const uint8_t b = static_cast<uint8_t>((raw >> 16) & 0xFFu);
  const uint8_t a = static_cast<uint8_t>((raw >> 24) & 0xFFu);
  if ((r | g | b) == 0 && a == 0)
    return {};
  return {r, g, b, a ? a : static_cast<uint8_t>(0xFFu)};
}

inline float Luminance(Rgba c)
{
  return (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f;
}

inline ImU32 ResolveOutlineColor(uint32_t raw_body, bool dark_theme, float alpha_scale = 1.0f)
{
  const float a = std::clamp(alpha_scale, 0.0f, 1.0f);
  const auto byte_a = [a](uint8_t base) {
    return static_cast<uint8_t>(std::clamp(std::lround(base * a), 0L, 255L));
  };

  const ImU32 neutral =
    dark_theme ? IM_COL32(232, 240, 252, byte_a(255)) : IM_COL32(26, 36, 54, byte_a(255));

  const Rgba body = UnpackSwitchRgba(raw_body);
  if (!body.IsValid())
    return neutral;

  const uint8_t cmax = std::max({body.r, body.g, body.b});
  const uint8_t cmin = std::min({body.r, body.g, body.b});
  const int chroma = static_cast<int>(cmax) - static_cast<int>(cmin);
  if (chroma < 38)
    return neutral; // Neutral black/grey/white shells use crisp theme outline

  float r = body.r;
  float g = body.g;
  float b = body.b;
  const float lum = Luminance(body);

  if (dark_theme && lum < 0.36f)
  {
    const float lift = (0.42f - lum) / std::max(0.01f, 1.0f - lum);
    r += (255.0f - r) * lift;
    g += (255.0f - g) * lift;
    b += (255.0f - b) * lift;
  }
  else if (!dark_theme && lum > 0.56f)
  {
    const float scale = 0.48f / lum;
    r *= scale;
    g *= scale;
    b *= scale;
  }

  return IM_COL32(static_cast<uint8_t>(std::clamp(std::lround(r), 0L, 255L)),
                  static_cast<uint8_t>(std::clamp(std::lround(g), 0L, 255L)),
                  static_cast<uint8_t>(std::clamp(std::lround(b), 0L, 255L)), byte_a(255));
}

struct ResolvedStyleColors
{
  ImU32 body;
  ImU32 detail;
  ImU32 outline;
};

inline ResolvedStyleColors ResolvePartColors(uint32_t raw_body, uint32_t raw_btn, bool dark_theme,
                                             float alpha_scale = 1.0f)
{
  (void)raw_btn;
  const ImU32 out = ResolveOutlineColor(raw_body, dark_theme, alpha_scale);
  return {out, out, out};
}

// Nintendo Switch 4-LED player assignment pattern (0-based player index 0..7).
inline uint8_t PlayerLedMask(uint32_t player_index)
{
  switch (player_index)
  {
    case 0:  return 0b0001u;
    case 1:  return 0b0011u;
    case 2:  return 0b0111u;
    case 3:  return 0b1111u;
    case 4:  return 0b1001u;
    case 5:  return 0b0101u;
    case 6:  return 0b1101u;
    case 7:  return 0b0110u;
    default: return 0u;
  }
}

inline constexpr float kUnitSpacing = 22.0f;
inline constexpr float kChipSpacing = kUnitSpacing;
inline constexpr float kIconHeight = 34.0f;
inline constexpr float kHorizIconHeight = 17.5f;
inline constexpr float kLedStripHeight = 4.5f;
inline constexpr float kLedToIconGap = 4.0f;

struct IconTexDims
{
  int w;
  int h;
};

// Exact 1:1 pixel-matched texture dimensions for 720p handheld (scale=1.0) and 1080p docked (scale=1.5).
inline IconTexDims IconPixelDims(ControllerKind kind, bool hi_dpi)
{
  if (hi_dpi)
  {
    switch (kind)
    {
      case ControllerKind::Handheld:              return {116, 51};
      case ControllerKind::JoyConPair:            return {43, 51};
      case ControllerKind::JoyConLeftHorizontal:
      case ControllerKind::JoyConRightHorizontal: return {70, 26};
      case ControllerKind::ProController:
      case ControllerKind::None:
      default:                                    return {72, 51};
    }
  }
  switch (kind)
  {
    case ControllerKind::Handheld:              return {77, 34};
    case ControllerKind::JoyConPair:            return {29, 34};
    case ControllerKind::JoyConLeftHorizontal:
    case ControllerKind::JoyConRightHorizontal: return {47, 18};
    case ControllerKind::ProController:
    case ControllerKind::None:
    default:                                    return {48, 34};
  }
}

inline float IconLogicalWidth(ControllerKind kind)
{
  switch (kind)
  {
    case ControllerKind::Handheld:              return 77.3f; // 764 / 336 * 34.0
    case ControllerKind::JoyConPair:            return 28.7f; // 284 / 337 * 34.0
    case ControllerKind::JoyConLeftHorizontal:
    case ControllerKind::JoyConRightHorizontal: return 46.7f; // 336 / 126 * 17.5
    case ControllerKind::ProController:
    case ControllerKind::None:
    default:                                    return 48.2f; // 764 / 539 * 34.0
  }
}

} // namespace NXControllerIndicators
