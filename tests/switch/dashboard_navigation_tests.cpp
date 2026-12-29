// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nx_dashboard_navigation.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>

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

  // Test ModalGuard exclusivity, 1-frame close guard, and exact restore signal
  {
    NXDashboardNavigation::ModalGuard guard;
    bool just_closed = false;
    if (guard.Update(false, 10, just_closed) || just_closed) return 2;
    if (!guard.Update(true, 11, just_closed) || just_closed) return 3;
    if (!guard.Update(true, 12, just_closed) || just_closed) return 4;
    if (!guard.Update(false, 13, just_closed) || !just_closed) return 5; // 1-frame close guard + restore signal
    if (guard.Update(false, 14, just_closed) || just_closed) return 6;  // unlocked next frame
    checks += 5;
  }

  // Test L/R-only Top Nav tab stepping (blocked state never changes tab)
  {
    if (NXDashboardNavigation::StepTopTabLR(0, 5, true, false, false) != 4) return 7;
    if (NXDashboardNavigation::StepTopTabLR(4, 5, false, true, false) != 0) return 8;
    if (NXDashboardNavigation::StepTopTabLR(2, 5, true, false, true) != 2) return 9;
    if (NXDashboardNavigation::StepTopTabLR(2, 5, false, true, true) != 2) return 10;
    if (NXDashboardNavigation::StepTopTabLR(2, 5, false, false, false) != 2) return 11;
    checks += 5;
  }

  // Test PlaceContextualPanel left/right flip and viewport clamping across all 5 disc columns
  {
    const float panel_w = 302.0f, panel_h = 440.0f;
    for (int col = 0; col < 5; ++col)
    {
      const float cx = 160.0f + col * 240.0f;
      const ImVec2 p = NXDashboardNavigation::PlaceContextualPanel(
        ImVec2(cx, 220.0f), 74.0f, panel_w, panel_h, 40.0f, 1240.0f, 126.0f, 648.0f);
      if (p.x < 40.0f || p.x + panel_w > 1240.0f || p.y < 126.0f || p.y + panel_h > 648.0f)
      {
        std::fprintf(stderr, "Contextual panel out of bounds for col %d: (%.1f, %.1f)\n", col, p.x, p.y);
        return 12;
      }
      if (col == 0 && p.x <= cx) return 13; // opens right of col 0
      if (col == 4 && p.x + panel_w >= cx) return 14; // flips left of col 4
      ++checks;
    }
  }

  ImGui::DestroyContext();
  std::printf("PASS %d navigation checks (Settings tiles, ModalGuard, L/R TopNav, Contextual panel placement)\n",
              checks);
}
