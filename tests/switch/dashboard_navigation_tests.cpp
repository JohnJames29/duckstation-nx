// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nx_dashboard_navigation.h"
#include <array>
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
    ImGui::SetNextWindowPos(ImVec2(0,0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::SetCursorScreenPos(ImVec2(11,244));
    ImGui::Button("Settings", ImVec2(180,42));
    sidebar = ImGui::GetItemID();
    if (focus_sidebar) {NXDashboardNavigation::FocusItem(); focus_sidebar = false;}
    const int target = NXDashboardNavigation::SettingsTarget(tiles, focus_sidebar);
    for (int i = 0; i < static_cast<int>(tiles.size()); ++i)
    {
      ImGui::PushID(i);
      ImGui::SetCursorScreenPos(ImVec2(229.0f + (i%2)*500,144.0f + (i/2)*65));
      ImGui::Button("##action", ImVec2(479,48));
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
  for (int i=0; i<14; ++i)
  {
    const std::array keys{ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft,
                          ImGuiKey_GamepadDpadRight, ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow};
    for (size_t k=0; k<keys.size(); ++k)
    {
      force = i;
      frame();
      frame();
      io.AddKeyEvent(keys[k], true);
      frame();
      io.AddKeyEvent(keys[k], false);
      frame();
      frame();
      const int expected[] = {i>=2?i-2:i, i<12?i+2:i, i%2?i-1:-1, i|1};
      const int result=expected[k%4];
      if (ImGui::GetCurrentContext()->NavId != (result<0?sidebar:tiles[result]))
      {
        std::fprintf(stderr,"Unexpected focus from tile %d, key %s, expected %d\n",i,ImGui::GetKeyName(keys[k]),result);
        return 1;
      }
      ++checks;
    }
  }
  ImGui::DestroyContext();
  std::printf("PASS %d directional focus transitions across 14 Settings tiles and the sidebar\n", checks);
}
