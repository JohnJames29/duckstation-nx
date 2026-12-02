// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "imgui_internal.h"
#include <algorithm>
#include <span>

namespace NXDashboardNavigation {
inline void FocusItem()
{
  auto* window = ImGui::GetCurrentWindow();
  ImGui::FocusWindow(window);
  ImGui::SetFocusID(ImGui::GetItemID(), window);
  ImGui::NavMoveRequestCancel();
}

// Absolute positioning puts the Settings sidebar inside ImGui's vertical
// scoring range. Keep directional focus in the tile's column until Left exits.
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
}
