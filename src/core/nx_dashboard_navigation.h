// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "imgui_internal.h"
#include <algorithm>
#include <cstdint>
#include <span>
#include <string>

namespace NXDashboardNavigation {

inline void FocusItem()
{
  auto* window = ImGui::GetCurrentWindow();
  ImGui::FocusWindow(window);
  ImGui::SetFocusID(ImGui::GetItemID(), window);
  ImGui::NavMoveRequestCancel();
}

// Centralized exclusive modal priority stack. Only the topmost active layer receives input.
enum class ModalLayer : std::uint8_t
{
  Base = 0,
  DiscContext,
  CheatManager,
  ArtworkOrForwarder,
  AdjustImage,
  SaveStateOrAbout,
  SystemDialog,
};

struct ModalState
{
  bool system_dialog = false;
  bool save_or_about = false;
  bool adjust_image = false;
  bool artwork_or_fwd = false;
  bool cheat_mgr = false;
  bool disc_context = false;
};

inline ModalLayer TopLayer(const ModalState& s)
{
  if (s.system_dialog) return ModalLayer::SystemDialog;
  if (s.save_or_about) return ModalLayer::SaveStateOrAbout;
  if (s.adjust_image) return ModalLayer::AdjustImage;
  if (s.artwork_or_fwd) return ModalLayer::ArtworkOrForwarder;
  if (s.cheat_mgr) return ModalLayer::CheatManager;
  if (s.disc_context) return ModalLayer::DiscContext;
  return ModalLayer::Base;
}

inline bool LayerHasInput(ModalLayer layer, const ModalState& s)
{
  return TopLayer(s) == layer;
}

// Tracks active modal/popup state and keeps background input locked for 1 extra frame
// after dismissal so closing A/B presses never leak through to the underlying menu.
struct ModalGuard
{
  int last_active_frame = -100;
  bool was_active = false;

  bool Update(bool modal_active, int frame, bool& just_closed)
  {
    just_closed = (was_active && !modal_active);
    if (modal_active)
      last_active_frame = frame;
    was_active = modal_active;
    return modal_active || (frame <= last_active_frame + 1);
  }
};

// Smooth dip-and-rise transition for bottom-right controller prompts so swaps never flicker.
struct PromptFadeState
{
  static constexpr float kDuration = 0.18f;
  static constexpr float kMid = 0.42f;

  struct RenderState
  {
    bool show_prev = false;
    float alpha = 1.0f;
    float y_offset = 0.0f;
  };

  bool initialized = false;
  uint64_t prev_key = 0;
  uint64_t cur_key = 0;
  float progress = 1.0f;

  static float SmoothStep(float t)
  {
    const float c = std::clamp(t, 0.0f, 1.0f);
    return c * c * (3.0f - 2.0f * c);
  }

  // Returns true when the caller should snapshot the outgoing item list into its prev buffer.
  bool Update(uint64_t next_key, float dt, bool reduce_animations)
  {
    bool capture_prev = false;
    if (!initialized)
    {
      initialized = true;
      prev_key = next_key;
      cur_key = next_key;
      progress = 1.0f;
      return false;
    }
    if (next_key != cur_key)
    {
      if (reduce_animations)
      {
        prev_key = next_key;
        cur_key = next_key;
        progress = 1.0f;
      }
      else
      {
        capture_prev = (progress >= kMid);
        prev_key = capture_prev ? cur_key : prev_key;
        cur_key = next_key;
        progress = capture_prev ? 0.0f : std::min(progress, kMid * 0.5f);
      }
    }
    else if (progress < 1.0f)
    {
      progress = std::min(1.0f, progress + std::clamp(dt, 0.0f, 0.05f) / kDuration);
    }
    return capture_prev;
  }

  RenderState GetRenderState() const
  {
    if (progress >= 1.0f)
      return {false, 1.0f, 0.0f};
    if (progress < kMid)
    {
      const float u = SmoothStep(progress / kMid);
      return {true, 1.0f - u, u * 3.0f};
    }
    const float u = SmoothStep((progress - kMid) / (1.0f - kMid));
    return {false, u, (1.0f - u) * 3.0f};
  }
};

// Main top navigation bar switches exclusively on L/R (or direct touch), never D-pad.
inline int StepTopTabLR(int current_tab, int count, bool l_pressed, bool r_pressed, bool blocked)
{
  if (blocked || count <= 0)
    return current_tab;
  if (l_pressed && !r_pressed)
    return (current_tab + count - 1) % count;
  if (r_pressed && !l_pressed)
    return (current_tab + 1) % count;
  return current_tab;
}

// Places a contextual panel directly beside an anchor disc/control, flipping left/right
// and clamping within screen boundaries so it never clips off-screen or covers the header.
inline ImVec2 PlaceContextualPanel(ImVec2 anchor_center, float anchor_r, float panel_w, float panel_h,
                                   float min_x, float max_x, float min_y, float max_y)
{
  constexpr float kGap = 18.0f;
  float px = anchor_center.x + anchor_r + kGap;
  if (px + panel_w > max_x)
    px = anchor_center.x - anchor_r - kGap - panel_w;
  px = std::clamp(px, min_x, std::max(min_x, max_x - panel_w));
  float py = anchor_center.y - panel_h * 0.45f;
  py = std::clamp(py, min_y, std::max(min_y, max_y - panel_h));
  return ImVec2(px, py);
}

inline int SettingsTarget(std::span<const ImGuiID> tiles, bool& focus_sidebar)
{
  const ImGuiID focus = ImGui::GetCurrentContext()->NavId;
  const auto it = std::find(tiles.begin(), tiles.end(), focus);
  if (!focus || it == tiles.end())
    return -1;

  const int index = static_cast<int>(it - tiles.begin());
  const auto pressed = [](ImGuiKey pad, ImGuiKey key) {
    return ImGui::IsKeyPressed(pad) || ImGui::IsKeyPressed(key);
  };
  if (pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_DownArrow))
    return index + 2 < static_cast<int>(tiles.size()) ? index + 2 : index;
  if (pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_UpArrow))
    return index >= 2 ? index - 2 : index;
  if (pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_RightArrow))
    return std::min(index | 1, static_cast<int>(tiles.size()) - 1);
  if (pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_LeftArrow))
  {
    if (index % 2)
      return index - 1;
    focus_sidebar = true;
    ImGui::NavMoveRequestCancel();
  }
  return -1;
}

// Tracks dynamic Home game showcase cross-fades and debounces async save-state screenshot reads.
struct HomeShowcaseState
{
  static constexpr float kTransitionDuration = 0.22f;
  static constexpr float kAsyncLoadDelay = 0.14f;

  std::string active_path;
  std::string prev_path;
  float transition = 1.0f;
  float settle_timer = 0.0f;

  bool Update(const std::string& target_path, float dt, bool reduce_animations)
  {
    const float clamped_dt = std::clamp(dt, 0.0f, 0.05f);
    if (target_path != active_path)
    {
      if (active_path.empty() || reduce_animations)
      {
        prev_path.clear();
        active_path = target_path;
        transition = 1.0f;
        settle_timer = reduce_animations ? kAsyncLoadDelay : 0.0f;
      }
      else
      {
        prev_path = active_path;
        active_path = target_path;
        transition = 0.0f;
        settle_timer = 0.0f;
      }
      return true;
    }
    if (transition < 1.0f)
      transition = std::min(1.0f, transition + clamped_dt / kTransitionDuration);
    if (settle_timer < kAsyncLoadDelay)
      settle_timer = std::min(kAsyncLoadDelay, settle_timer + clamped_dt);
    return false;
  }

  float BlendAlpha() const { return PromptFadeState::SmoothStep(transition); }
  bool ReadyForAsyncBackdrop() const { return !active_path.empty() && settle_timer >= kAsyncLoadDelay; }

  void Reset()
  {
    active_path.clear();
    prev_path.clear();
    transition = 1.0f;
    settle_timer = 0.0f;
  }
};

enum class PerfOverlayPreset : std::uint8_t
{
  Off = 0,
  FpsOnly,
  FpsAndSpeed,
  FullStats,
  Custom,
};

inline PerfOverlayPreset ClassifyPerfOverlay(bool fps, bool speed, bool res, bool cpu, bool gpu)
{
  if (!fps && !speed && !res && !cpu && !gpu)
    return PerfOverlayPreset::Off;
  if (fps && !speed && !res && !cpu && !gpu)
    return PerfOverlayPreset::FpsOnly;
  if (fps && speed && !res && !cpu && !gpu)
    return PerfOverlayPreset::FpsAndSpeed;
  if (fps && speed && res && cpu && gpu)
    return PerfOverlayPreset::FullStats;
  return PerfOverlayPreset::Custom;
}

} // namespace NXDashboardNavigation
