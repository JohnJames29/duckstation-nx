// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "imgui_internal.h"
#include <algorithm>
#include <cstdint>
#include <span>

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

} // namespace NXDashboardNavigation
