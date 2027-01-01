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

struct ResolvedStyleColors
{
  ImU32 body;
  ImU32 detail;
  ImU32 outline;
};

inline ResolvedStyleColors ResolvePartColors(uint32_t raw_body, uint32_t raw_btn, bool dark_theme,
                                             float alpha_scale = 1.0f)
{
  const float a = std::clamp(alpha_scale, 0.0f, 1.0f);
  const auto byte_a = [a](uint8_t base) {
    return static_cast<uint8_t>(std::clamp(std::lround(base * a), 0L, 255L));
  };

  Rgba body = UnpackSwitchRgba(raw_body);
  if (body.IsValid())
  {
    // Lift charcoal/matte-black shells gently while preserving vibrant & white Joy-Con hues 100%.
    if (dark_theme && Luminance(body) < 0.25f)
    {
      body.r = static_cast<uint8_t>(body.r + (0x56 - body.r) * 0.34f);
      body.g = static_cast<uint8_t>(body.g + (0x61 - body.g) * 0.34f);
      body.b = static_cast<uint8_t>(body.b + (0x73 - body.b) * 0.34f);
    }
    else if (!dark_theme && Luminance(body) < 0.30f)
    {
      body.r = static_cast<uint8_t>(body.r + (0x92 - body.r) * 0.42f);
      body.g = static_cast<uint8_t>(body.g + (0x9B - body.g) * 0.42f);
      body.b = static_cast<uint8_t>(body.b + (0xAA - body.b) * 0.42f);
    }
  }
  else
  {
    body = dark_theme ? Rgba{72, 79, 92, 255} : Rgba{110, 118, 130, 255};
  }

  const float body_lum = Luminance(body);

  Rgba outline{};
  if (dark_theme)
  {
    if (body_lum < 0.42f)
      outline = {224, 234, 248, byte_a(255)};
    else
      outline = {22, 27, 36, byte_a(255)};
  }
  else
  {
    outline = {24, 34, 52, byte_a(255)};
  }

  Rgba btn = UnpackSwitchRgba(raw_btn);
  Rgba detail{};
  if (dark_theme)
  {
    if (btn.IsValid() && std::fabs(Luminance(btn) - body_lum) >= 0.25f)
      detail = btn;
    else if (body_lum >= 0.42f)
      detail = {22, 27, 36, 255};
    else
      detail = {224, 234, 248, 255};
  }
  else
  {
    if (body_lum >= 0.32f)
      detail = {24, 34, 52, 255};
    else
      detail = {236, 242, 250, 255};
  }

  return {
    IM_COL32(body.r, body.g, body.b, byte_a(255)),
    IM_COL32(detail.r, detail.g, detail.b, byte_a(255)),
    IM_COL32(outline.r, outline.g, outline.b, outline.a),
  };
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
inline constexpr float kIconHeight = 27.0f;
inline constexpr float kLedStripHeight = 4.5f;
inline constexpr float kLedToIconGap = 3.5f;

inline float IconLogicalWidth(ControllerKind kind)
{
  switch (kind)
  {
    case ControllerKind::Handheld:              return 60.5f; // 576 / 256 * 27
    case ControllerKind::JoyConPair:            return 31.0f; // 296 / 256 * 27
    case ControllerKind::JoyConLeftHorizontal:
    case ControllerKind::JoyConRightHorizontal: return 44.0f; // 384 / 144 * 16.5
    case ControllerKind::ProController:
    case ControllerKind::None:
    default:                                    return 37.0f; // 352 / 256 * 27
  }
}

} // namespace NXControllerIndicators
