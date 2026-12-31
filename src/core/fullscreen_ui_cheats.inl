// SPDX-License-Identifier: GPL-3.0-or-later
// Interactive Mods & Cheat Code Manager (Dashboard + In-Game Quick Menu)
// Deterministic controller focus + full touchscreen support.

namespace FullscreenUI {
namespace {

struct NXCheatManagerState
{
  bool open = false;
  bool in_game = false;
  int open_frame = 0;
  int focus_zone = 0; // 0 = toolbar (0..4), 1 = filter chips, 2 = code rows
  int tb_idx = 0;
  int chip_idx = 0;
  int row_idx = 0;
  int row_col = 0; // 0 = toggle/apply, 1 = edit
  bool scroll_to_row = false;
  std::string serial;
  std::string raw_title;
  std::string display_title;
  std::string filter_group; // "" = All, "__enabled__" = Enabled Only
  std::unique_ptr<CheatList> owned_list;
  std::string status_note;
  bool dirty = false;
};

NXCheatManagerState s_cheat_mgr;

std::string NXCheatFilePathFor(const std::string& raw_title, const std::string& serial, bool prefer_existing = false)
{
  if (!raw_title.empty())
  {
    const std::string by_title = Path::Combine(EmuFolders::Cheats, fmt::format("{}.cht", raw_title));
    if (!prefer_existing || FileSystem::FileExists(by_title.c_str()))
      return by_title;
  }
  if (!serial.empty())
  {
    const std::string by_serial = Path::Combine(EmuFolders::Cheats, fmt::format("{}.cht", serial));
    if (!prefer_existing || FileSystem::FileExists(by_serial.c_str()))
      return by_serial;
  }
  if (!raw_title.empty())
    return Path::Combine(EmuFolders::Cheats, fmt::format("{}.cht", raw_title));
  if (!serial.empty())
    return Path::Combine(EmuFolders::Cheats, fmt::format("{}.cht", serial));
  return {};
}

CheatList* GetActiveNXCheatList()
{
  return s_cheat_mgr.in_game ? System::GetCheatList() : s_cheat_mgr.owned_list.get();
}

void EnsureActiveNXCheatList()
{
  if (s_cheat_mgr.in_game)
  {
    if (!System::GetCheatList() && System::IsValid())
    {
      auto cl = std::make_unique<CheatList>();
      const std::string f = NXCheatFilePathFor(System::GetGameTitle(), System::GetGameSerial(), true);
      bool loaded = !f.empty() && FileSystem::FileExists(f.c_str()) &&
                    cl->LoadFromFile(f.c_str(), CheatList::Format::Autodetect);
      if (!loaded && !System::GetGameSerial().empty())
        loaded = cl->LoadFromPackage(System::GetGameSerial());
      if (loaded)
        s_cheat_mgr.status_note = fmt::format("Loaded {} codes.", cl->GetCodeCount());
      System::SetCheatList(std::move(cl));
    }
    return;
  }
  if (!s_cheat_mgr.owned_list)
  {
    auto cl = std::make_unique<CheatList>();
    const std::string f = NXCheatFilePathFor(s_cheat_mgr.raw_title, s_cheat_mgr.serial, true);
    bool loaded = false;
    if (!f.empty() && FileSystem::FileExists(f.c_str()))
    {
      loaded = cl->LoadFromFile(f.c_str(), CheatList::Format::Autodetect);
      if (loaded)
        s_cheat_mgr.status_note = fmt::format("Loaded custom file ({} codes).", cl->GetCodeCount());
    }
    if (!loaded && !s_cheat_mgr.serial.empty())
    {
      loaded = cl->LoadFromPackage(s_cheat_mgr.serial);
      if (loaded)
        s_cheat_mgr.status_note = fmt::format("Loaded built-in DB ({} codes).", cl->GetCodeCount());
    }
    if (!loaded)
      s_cheat_mgr.status_note = "No cheats saved yet. Add a code, import .cht/.txt, or load DB.";
    s_cheat_mgr.owned_list = std::move(cl);
  }
}

bool SaveActiveNXCheatList()
{
  CheatList* cl = GetActiveNXCheatList();
  if (!cl)
    return false;
  FileSystem::EnsureDirectoryExists(EmuFolders::Cheats.c_str(), true);
  if (s_cheat_mgr.in_game)
  {
    const bool ok = System::SaveCheatList();
    if (ok)
      s_cheat_mgr.dirty = false;
    return ok;
  }
  const std::string path = NXCheatFilePathFor(s_cheat_mgr.raw_title, s_cheat_mgr.serial, false);
  if (path.empty())
    return false;
  const bool ok = cl->SaveToPCSXRFile(path.c_str());
  if (ok)
    s_cheat_mgr.dirty = false;
  return ok;
}

bool IsNXCheatBlockedByHardcore()
{
  return s_cheat_mgr.in_game && Achievements::IsHardcoreModeActive();
}

void OpenNXCheatCodeEditor(s32 edit_index)
{
  CheatList* cl = GetActiveNXCheatList();
  if (!cl)
    return;

  const bool is_edit = (edit_index >= 0 && static_cast<u32>(edit_index) < cl->GetCodeCount());
  const std::string init_desc = is_edit ? cl->GetCode(static_cast<u32>(edit_index)).description : "";
  const std::string init_group = is_edit ? cl->GetCode(static_cast<u32>(edit_index)).group : "Custom";
  const std::string init_hex = is_edit ? cl->GetCode(static_cast<u32>(edit_index)).GetInstructionsAsString() : "";

  OpenInputStringDialog(
    is_edit ? "Edit Cheat Description" : "New Cheat - Description",
    "Enter a clear name for this cheat code.",
    init_desc, "Next",
    [edit_index, is_edit, init_group, init_hex](std::string desc) {
      if (desc.empty())
        return;
      OpenInputStringDialog(
        is_edit ? "Edit GameShark / AR Codes" : "New Cheat - Hex Codes",
        "Enter code lines (XXXXXXXX YYYY), separated by spaces or semicolons.",
        init_hex, "Save Code",
        [edit_index, is_edit, desc = std::move(desc), init_group](std::string hex) {
          CheatList* cl2 = GetActiveNXCheatList();
          if (!cl2)
            return;
          std::string normalized = hex;
          for (char& ch : normalized)
          {
            if (ch == ';' || ch == ',')
              ch = '\n';
          }
          CheatCode cc;
          if (is_edit && static_cast<u32>(edit_index) < cl2->GetCodeCount())
          {
            const CheatCode& existing = cl2->GetCode(static_cast<u32>(edit_index));
            cc.group = existing.group;
            cc.comments = existing.comments;
            cc.type = existing.type;
            cc.activation = existing.activation;
            cc.enabled = existing.enabled;
          }
          else
          {
            cc.group = init_group;
            cc.type = CheatCode::Type::Gameshark;
            cc.activation = CheatCode::Activation::EndFrame;
            cc.enabled = false;
          }
          cc.description = desc;
          if (!cc.SetInstructionsFromString(normalized) || cc.instructions.empty())
          {
            SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
            ImGuiFullscreen::OpenInfoMessageDialog(
              "Invalid Cheat Code",
              "Could not parse the GameShark hex code.\n\nUse pairs like:\n80012345 00FF\nSeparate multiple lines with semicolons (;).");
            return;
          }
          if (is_edit && static_cast<u32>(edit_index) < cl2->GetCodeCount())
            cl2->SetCode(static_cast<u32>(edit_index), std::move(cc));
          else
            cl2->AddCode(std::move(cc));
          SaveActiveNXCheatList();
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
          ShowToast("Cheat Saved", desc);
        });
    });
}

void OpenNXCheatRowActions(u32 index)
{
  CheatList* cl = GetActiveNXCheatList();
  if (!cl || index >= cl->GetCodeCount())
    return;
  const CheatCode& cc = cl->GetCode(index);
  const std::string cc_desc = cc.description;
  const CheatCode::Activation cc_act = cc.activation;
  ImGuiFullscreen::ChoiceDialogOptions opts = {
    {ICON_FA_WRENCH "  Edit Description & Hex Codes", false},
    {ICON_FA_FOLDER_OPEN "  Edit Group", false},
    {cc_act == CheatCode::Activation::Manual ? ICON_FA_SYNC "  Switch to Continuous (EndFrame)"
                                             : ICON_FA_PLAY "  Switch to Apply Once (Manual)",
     false},
    {ICON_FA_TRASH "  Delete Code", false},
  };
  OpenChoiceDialog(cc_desc.c_str(), false, std::move(opts),
                   [index](s32 sel, const std::string&, bool) {
                     CloseChoiceDialog();
                     CheatList* cl2 = GetActiveNXCheatList();
                     if (!cl2 || index >= cl2->GetCodeCount())
                       return;
                     if (sel == 0)
                     {
                       OpenNXCheatCodeEditor(static_cast<s32>(index));
                     }
                     else if (sel == 1)
                     {
                       const std::string cur_group = cl2->GetCode(index).group;
                       OpenInputStringDialog(
                         "Edit Cheat Group", "Group label used for filtering (e.g. Health, Items, Custom).",
                         cur_group, "Save", [index](std::string g) {
                           CheatList* cl3 = GetActiveNXCheatList();
                           if (!cl3 || index >= cl3->GetCodeCount())
                             return;
                           cl3->GetCode(index).group = g;
                           SaveActiveNXCheatList();
                           SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
                         });
                     }
                     else if (sel == 2)
                     {
                       auto& code = cl2->GetCode(index);
                       code.activation = (code.activation == CheatCode::Activation::Manual)
                                           ? CheatCode::Activation::EndFrame
                                           : CheatCode::Activation::Manual;
                       if (code.activation == CheatCode::Activation::Manual)
                         code.enabled = false;
                       SaveActiveNXCheatList();
                       SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                     }
                     else if (sel == 3)
                     {
                       const std::string d = cl2->GetCode(index).description;
                       OpenConfirmMessageDialog("Delete Cheat Code?", fmt::format("Remove \"{}\"?", d),
                                                [index](bool yes) {
                                                  if (!yes)
                                                    return;
                                                  CheatList* cl3 = GetActiveNXCheatList();
                                                  if (!cl3 || index >= cl3->GetCodeCount())
                                                    return;
                                                  cl3->RemoveCode(index);
                                                  SaveActiveNXCheatList();
                                                  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                                                });
                     }
                   });
}

void OpenNXCheatImport()
{
  ImGuiFullscreen::FileSelectorFilters filters = {"*.cht", "*.txt"};
  OpenFileSelector(ICON_FA_UPLOAD "  Import Cheat File", false, [](const std::string& path) {
    CloseFileSelector();
    if (path.empty())
      return;
    CheatList imported;
    if (!imported.LoadFromFile(path.c_str(), CheatList::Format::Autodetect) || imported.GetCodeCount() == 0)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
      ImGuiFullscreen::OpenInfoMessageDialog(
        "Import Failed",
        fmt::format("Could not read valid cheat codes from:\n{}", path));
      return;
    }
    EnsureActiveNXCheatList();
    CheatList* cl = GetActiveNXCheatList();
    if (!cl)
      return;
    const u32 before = cl->GetCodeCount();
    cl->MergeList(imported);
    SaveActiveNXCheatList();
    const u32 added = cl->GetCodeCount() - before;
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
    s_cheat_mgr.status_note = fmt::format("Imported {} codes ({} total).", added, cl->GetCodeCount());
    ShowToast("Cheats Imported", s_cheat_mgr.status_note);
  }, filters);
}

void ReloadNXCheatDatabase()
{
  if (s_cheat_mgr.serial.empty())
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
    ImGuiFullscreen::OpenInfoMessageDialog("No Game Serial", "Built-in database lookup requires a valid PS1 serial.");
    return;
  }
  auto db = std::make_shared<CheatList>();
  if (!db->LoadFromPackage(s_cheat_mgr.serial) || db->GetCodeCount() == 0)
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
    ImGuiFullscreen::OpenInfoMessageDialog(
      "Not Found in Database",
      fmt::format("No built-in cheats found for serial {}.", s_cheat_mgr.serial));
    return;
  }
  EnsureActiveNXCheatList();
  CheatList* cl = GetActiveNXCheatList();
  if (!cl)
    return;
  OpenConfirmMessageDialog(
    "Merge Built-in Cheat DB?",
    fmt::format("Found {} codes for {} in chtdb.txt.\nMerge them with your current list?",
                db->GetCodeCount(), s_cheat_mgr.serial),
    [db](bool yes) {
      if (!yes)
        return;
      CheatList* cl2 = GetActiveNXCheatList();
      if (!cl2)
        return;
      cl2->MergeList(*db);
      SaveActiveNXCheatList();
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
      s_cheat_mgr.status_note = fmt::format("Database merged ({} total codes).", cl2->GetCodeCount());
      ShowToast("Database Loaded", s_cheat_mgr.status_note);
    });
}

} // namespace

bool IsNXCheatManagerOpen()
{
  return s_cheat_mgr.open;
}

void CloseNXCheatManagerModal()
{
  if (!s_cheat_mgr.open)
    return;
  if (s_cheat_mgr.dirty)
    SaveActiveNXCheatList();
  s_cheat_mgr.open = false;
  s_cheat_mgr.owned_list.reset();
  s_cheat_mgr.filter_group.clear();
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
  QueueResetFocus();
}

void OpenNXCheatManagerModal(const std::string& serial, const std::string& raw_title, const std::string& display_title,
                             bool in_game)
{
  s_cheat_mgr = {};
  s_cheat_mgr.open = true;
  s_cheat_mgr.in_game = in_game;
  s_cheat_mgr.open_frame = ImGui::GetFrameCount();
  s_cheat_mgr.serial = serial;
  s_cheat_mgr.raw_title = raw_title;
  s_cheat_mgr.display_title = display_title.empty() ? raw_title : display_title;
  EnsureActiveNXCheatList();
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
  QueueResetFocus();
}

void DrawNXCheatManagerModal()
{
  if (!s_cheat_mgr.open)
    return;

  const bool child_dialog_open = ImGuiFullscreen::IsChoiceDialogOpen() || ImGuiFullscreen::IsFileSelectorOpen() ||
                                 ImGuiFullscreen::IsInputDialogOpen() || ImGuiFullscreen::IsMessageBoxDialogOpen();
  const bool can_pad = !child_dialog_open && ImGui::GetFrameCount() > s_cheat_mgr.open_frame;

  if (can_pad && WantsToCloseMenu())
  {
    CloseNXCheatManagerModal();
    return;
  }

  EnsureActiveNXCheatList();
  CheatList* cl = GetActiveNXCheatList();
  const bool hardcore_blocked = IsNXCheatBlockedByHardcore();
  const bool dashboard_hardcore = !s_cheat_mgr.in_game &&
                                  Host::GetBaseBoolSettingValue("Cheevos", "ChallengeMode", false);

  // Build filtered group chips & row indices up front for deterministic navigation
  std::vector<std::pair<std::string, std::string>> chips;
  chips.emplace_back("All", "");
  if (cl && cl->GetCodeCount() > 0)
  {
    chips.emplace_back("Enabled", "__enabled__");
    u32 shown = 0;
    for (const std::string& g : cl->GetCodeGroups())
    {
      if (g.empty() || shown >= 5)
        continue;
      chips.emplace_back(g, g);
      shown++;
    }
  }
  std::vector<u32> visible_indices;
  if (cl)
  {
    for (u32 i = 0; i < cl->GetCodeCount(); i++)
    {
      const CheatCode& cc = cl->GetCode(i);
      if (s_cheat_mgr.filter_group == "__enabled__" && !cc.enabled)
        continue;
      if (!s_cheat_mgr.filter_group.empty() && s_cheat_mgr.filter_group != "__enabled__" &&
          cc.group != s_cheat_mgr.filter_group)
        continue;
      visible_indices.push_back(i);
    }
  }
  const int n_chips = static_cast<int>(chips.size());
  const int n_rows = static_cast<int>(visible_indices.size());
  s_cheat_mgr.chip_idx = std::clamp(s_cheat_mgr.chip_idx, 0, std::max(0, n_chips - 1));
  s_cheat_mgr.row_idx = std::clamp(s_cheat_mgr.row_idx, 0, std::max(0, n_rows - 1));

  const bool pad_up = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) ||
                                  ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) ||
                                  ImGui::IsKeyPressed(ImGuiKey_UpArrow));
  const bool pad_down = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) ||
                                    ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) ||
                                    ImGui::IsKeyPressed(ImGuiKey_DownArrow));
  const bool pad_left = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) ||
                                    ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) ||
                                    ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
  const bool pad_right = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) ||
                                     ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) ||
                                     ImGui::IsKeyPressed(ImGuiKey_RightArrow));
  const bool pad_ok = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
                                  ImGui::IsKeyPressed(ImGuiKey_Enter, false));

  if (pad_up)
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
    if (s_cheat_mgr.focus_zone == 2)
    {
      if (s_cheat_mgr.row_idx > 0)
      {
        s_cheat_mgr.row_idx--;
        s_cheat_mgr.scroll_to_row = true;
      }
      else
        s_cheat_mgr.focus_zone = (n_chips > 1) ? 1 : 0;
    }
    else if (s_cheat_mgr.focus_zone == 1)
      s_cheat_mgr.focus_zone = 0;
  }
  else if (pad_down)
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
    if (s_cheat_mgr.focus_zone == 0)
      s_cheat_mgr.focus_zone = (n_chips > 1) ? 1 : (n_rows > 0 ? 2 : 0);
    else if (s_cheat_mgr.focus_zone == 1)
    {
      if (n_rows > 0)
      {
        s_cheat_mgr.focus_zone = 2;
        s_cheat_mgr.scroll_to_row = true;
      }
    }
    else if (s_cheat_mgr.focus_zone == 2 && s_cheat_mgr.row_idx + 1 < n_rows)
    {
      s_cheat_mgr.row_idx++;
      s_cheat_mgr.scroll_to_row = true;
    }
  }
  else if (pad_left)
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
    if (s_cheat_mgr.focus_zone == 0 && s_cheat_mgr.tb_idx > 0)
      s_cheat_mgr.tb_idx--;
    else if (s_cheat_mgr.focus_zone == 1 && s_cheat_mgr.chip_idx > 0)
      s_cheat_mgr.chip_idx--;
    else if (s_cheat_mgr.focus_zone == 2 && s_cheat_mgr.row_col > 0)
      s_cheat_mgr.row_col = 0;
  }
  else if (pad_right)
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
    if (s_cheat_mgr.focus_zone == 0 && s_cheat_mgr.tb_idx < 4)
      s_cheat_mgr.tb_idx++;
    else if (s_cheat_mgr.focus_zone == 1 && s_cheat_mgr.chip_idx + 1 < n_chips)
      s_cheat_mgr.chip_idx++;
    else if (s_cheat_mgr.focus_zone == 2 && s_cheat_mgr.row_col == 0)
      s_cheat_mgr.row_col = 1;
  }

  const ImVec2 display = ImGui::GetIO().DisplaySize;
  ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), display, IM_COL32(5, 8, 16, 198));

  const ImVec2 win_size(LayoutScale(980.0f), LayoutScale(620.0f));
  const ImVec2 win_pos(std::floor((display.x - win_size.x) * 0.5f), std::floor((display.y - win_size.y) * 0.5f));

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(14.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.5f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(LayoutScale(22.0f), LayoutScale(18.0f)));
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGuiFullscreen::UIPopupBackgroundColor);

  ImGui::SetNextWindowPos(win_pos, ImGuiCond_Always);
  ImGui::SetNextWindowSize(win_size, ImGuiCond_Always);
  const ImGuiWindowFlags wflags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav |
                                  (child_dialog_open ? ImGuiWindowFlags_NoInputs : 0);
  if (ImGui::Begin("##nx-cheat-manager", nullptr, wflags))
  {
    if (!child_dialog_open)
    {
      ImGui::FocusWindow(ImGui::GetCurrentWindow());
      ImGui::NavMoveRequestCancel();
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushFont(g_large_font);
    ImGui::TextColored(UIPrimaryTextColor, ICON_FA_WRENCH "  Mods & Cheats - %s", s_cheat_mgr.display_title.c_str());
    ImGui::PopFont();
    const u32 total_codes = cl ? cl->GetCodeCount() : 0;
    const u32 enabled_codes = cl ? cl->GetEnabledCodeCount() : 0;
    ImGui::TextColored(UIDisabledColor, "Serial: %s   |   %u enabled / %u total   |   %s",
                       s_cheat_mgr.serial.empty() ? "Unknown" : s_cheat_mgr.serial.c_str(),
                       enabled_codes, total_codes,
                       s_cheat_mgr.in_game ? "In-Game Session" : "Library Editor");

    if (hardcore_blocked)
    {
      const ImVec2 b0 = ImGui::GetCursorScreenPos();
      const ImVec2 b1(b0.x + ImGui::GetContentRegionAvail().x, b0.y + LayoutScale(40.0f));
      dl->AddRectFilled(b0, b1, IM_COL32(160, 40, 48, 220), LayoutScale(8.0f));
      dl->AddText(g_medium_font, g_medium_font->FontSize, ImVec2(b0.x + LayoutScale(14.0f), b0.y + LayoutScale(10.0f)),
                  IM_COL32(255, 236, 236, 255),
                  ICON_FA_LOCK "  RetroAchievements Hardcore mode is active - cheats are locked to preserve integrity.");
      ImGui::Dummy(ImVec2(0, LayoutScale(46.0f)));
    }
    else if (dashboard_hardcore)
    {
      const ImVec2 b0 = ImGui::GetCursorScreenPos();
      const ImVec2 b1(b0.x + ImGui::GetContentRegionAvail().x, b0.y + LayoutScale(36.0f));
      dl->AddRectFilled(b0, b1, IM_COL32(145, 98, 22, 200), LayoutScale(8.0f));
      dl->AddText(g_medium_font, g_medium_font->FontSize, ImVec2(b0.x + LayoutScale(14.0f), b0.y + LayoutScale(8.0f)),
                  IM_COL32(255, 245, 210, 255),
                  ICON_FA_EXCLAMATION_TRIANGLE "  Hardcore mode is enabled: cheats configured here will be blocked during Hardcore play.");
      ImGui::Dummy(ImVec2(0, LayoutScale(42.0f)));
    }
    else if (!s_cheat_mgr.status_note.empty())
    {
      ImGui::TextColored(UISecondaryTextColor, "%s", s_cheat_mgr.status_note.c_str());
    }

    ImGui::Spacing();
    // Action toolbar (0..4)
    auto draw_tb = [&](int idx, const char* label, const ImVec2& sz) -> bool {
      const bool focused = (s_cheat_mgr.focus_zone == 0 && s_cheat_mgr.tb_idx == idx);
      if (focused)
        ImGui::PushStyleColor(ImGuiCol_Button, UISecondaryStrongColor);
      const bool clicked = ImGui::Button(label, sz);
      if (focused)
        ImGui::PopStyleColor();
      if (focused || ImGui::IsItemHovered())
        dl->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                    ImGui::GetColorU32(UITextHighlightColor), LayoutScale(6.0f), 0, LayoutScale(2.5f));
      if (clicked)
      {
        s_cheat_mgr.focus_zone = 0;
        s_cheat_mgr.tb_idx = idx;
      }
      return clicked || (focused && pad_ok);
    };

    const ImVec2 btn_sz(LayoutScale(170.0f), LayoutScale(38.0f));
    if (draw_tb(0, ICON_FA_PLUS "  Add Code", btn_sz))
    {
      if (hardcore_blocked) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
      else OpenNXCheatCodeEditor(-1);
    }
    ImGui::SameLine(0, LayoutScale(10.0f));
    if (draw_tb(1, ICON_FA_UPLOAD "  Import .cht", btn_sz))
      OpenNXCheatImport();
    ImGui::SameLine(0, LayoutScale(10.0f));
    if (draw_tb(2, ICON_FA_SYNC "  Load Built-in DB", ImVec2(LayoutScale(195.0f), btn_sz.y)))
      ReloadNXCheatDatabase();
    ImGui::SameLine(0, LayoutScale(10.0f));
    const bool master_on = cl ? cl->GetMasterEnable() : false;
    if (draw_tb(3, master_on ? ICON_FA_CHECK "  Master: ON" : ICON_FA_TIMES "  Master: OFF",
                ImVec2(LayoutScale(165.0f), btn_sz.y)))
    {
      if (hardcore_blocked)
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
      else if (cl)
      {
        cl->SetMasterEnable(!master_on);
        SwitchUIAudio::PlaySfx(cl->GetMasterEnable() ? SwitchUIAudio::Sfx::ToggleOn : SwitchUIAudio::Sfx::ToggleOff);
        s_cheat_mgr.dirty = true;
      }
    }
    ImGui::SameLine(0, LayoutScale(10.0f));
    if (draw_tb(4, ICON_FA_TIMES "  Close", ImVec2(LayoutScale(120.0f), btn_sz.y)))
    {
      CloseNXCheatManagerModal();
      ImGui::End();
      ImGui::PopStyleColor(3);
      ImGui::PopStyleVar(3);
      return;
    }

    // Group filter chips (zone 1)
    if (n_chips > 1)
    {
      ImGui::Spacing();
      for (int c = 0; c < n_chips; c++)
      {
        const bool active = (s_cheat_mgr.filter_group == chips[c].second);
        const bool focused = (s_cheat_mgr.focus_zone == 1 && s_cheat_mgr.chip_idx == c);
        if (active || focused)
          ImGui::PushStyleColor(ImGuiCol_Button, focused ? UISecondaryStrongColor : UIPrimaryLightColor);
        ImGui::PushID(c + 5000);
        const bool clicked = ImGui::Button(chips[c].first.c_str(), ImVec2(0, LayoutScale(30.0f)));
        ImGui::PopID();
        if (active || focused)
          ImGui::PopStyleColor();
        if (focused || ImGui::IsItemHovered())
          dl->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                      ImGui::GetColorU32(UITextHighlightColor), LayoutScale(6.0f), 0, LayoutScale(2.2f));
        if (clicked || (focused && pad_ok))
        {
          s_cheat_mgr.focus_zone = 1;
          s_cheat_mgr.chip_idx = c;
          s_cheat_mgr.filter_group = chips[c].second;
          s_cheat_mgr.row_idx = 0;
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
        }
        ImGui::SameLine(0, LayoutScale(8.0f));
      }
      ImGui::NewLine();
    }

    ImGui::Separator();
    ImGui::Spacing();

    // Cheat code list (zone 2)
    const float list_h = ImGui::GetContentRegionAvail().y - LayoutScale(34.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    if (ImGui::BeginChild("nx-cheat-list", ImVec2(0, list_h), false,
                          ImGuiWindowFlags_NoNav | (child_dialog_open ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0)))
    {
      if (!cl || cl->GetCodeCount() == 0)
      {
        ImGui::Spacing();
        ImGui::TextColored(UIDisabledColor,
                           "No cheat codes found for this game.\n"
                           "Use \"Add Code\" for GameShark/AR codes, \"Import .cht\" to load a file,\n"
                           "or \"Load Built-in DB\" to search DuckStation's included chtdb.txt.");
      }
      else if (visible_indices.empty())
      {
        ImGui::Spacing();
        ImGui::TextColored(UIDisabledColor, "No codes match the current filter.");
      }
      else
      {
        const float row_h = LayoutScale(56.0f);
        const float step_h = row_h + ImGui::GetStyle().ItemSpacing.y;
        if (s_cheat_mgr.scroll_to_row)
        {
          const float top = s_cheat_mgr.row_idx * step_h;
          const float bot = top + row_h;
          const float sy = ImGui::GetScrollY();
          const float wh = ImGui::GetWindowHeight();
          if (top < sy)
            ImGui::SetScrollY(std::max(0.0f, top - LayoutScale(4.0f)));
          else if (bot > sy + wh)
            ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), bot - wh + LayoutScale(4.0f)));
          s_cheat_mgr.scroll_to_row = false;
        }

        for (int r = 0; r < n_rows; r++)
        {
          const u32 i = visible_indices[r];
          const CheatCode& cc = cl->GetCode(i);
          ImGui::PushID(static_cast<int>(i));
          const bool is_manual = (cc.activation == CheatCode::Activation::Manual);
          const float row_w = ImGui::GetContentRegionAvail().x;
          const float edit_w = LayoutScale(106.0f);
          const float main_w = row_w - edit_w - LayoutScale(22.0f);
          const ImVec2 rp = ImGui::GetCursorScreenPos();
          const bool row_focused = (s_cheat_mgr.focus_zone == 2 && s_cheat_mgr.row_idx == r && s_cheat_mgr.row_col == 0);
          const bool edit_focused = (s_cheat_mgr.focus_zone == 2 && s_cheat_mgr.row_idx == r && s_cheat_mgr.row_col == 1);

          const bool clicked_row = ImGui::Button("##toggle", ImVec2(main_w, row_h));
          const bool hi_row = row_focused || ImGui::IsItemHovered();
          ImDrawList* rdl = ImGui::GetWindowDrawList();
          rdl->AddRectFilled(rp, ImVec2(rp.x + main_w, rp.y + row_h),
                             ImGui::GetColorU32(hi_row ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(8.0f));
          rdl->AddRect(rp, ImVec2(rp.x + main_w, rp.y + row_h),
                       ImGui::GetColorU32(hi_row ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(8.0f), 0,
                       LayoutScale(hi_row ? 2.5f : 1.0f));

          const float pad_x = LayoutScale(14.0f);
          const std::string sub = fmt::format("{}  |  {}  |  {} instr",
                                              cc.group.empty() ? "General" : cc.group.c_str(),
                                              is_manual ? "Manual (Apply Once)" : "Continuous (EndFrame)",
                                              cc.instructions.size());
          const float max_title_w = std::max(LayoutScale(80.0f), main_w - pad_x - LayoutScale(98.0f));
          std::string desc = cc.description;
          const float title_sz = LayoutScale(17.0f);
          if (g_medium_font->CalcTextSizeA(title_sz, FLT_MAX, 0.0f, desc.c_str()).x > max_title_w)
          {
            while (desc.size() > 3 &&
                   g_medium_font->CalcTextSizeA(title_sz, FLT_MAX, 0.0f, (desc + "...").c_str()).x > max_title_w)
            {
              desc.pop_back();
            }
            desc += "...";
          }
          rdl->PushClipRect(rp, ImVec2(rp.x + main_w - LayoutScale(96.0f), rp.y + row_h), true);
          rdl->AddText(g_medium_font, title_sz, ImVec2(rp.x + pad_x, rp.y + LayoutScale(8.0f)),
                       ImGui::GetColorU32(UIPrimaryTextColor), desc.c_str());
          rdl->AddText(g_medium_font, LayoutScale(13.5f), ImVec2(rp.x + pad_x, rp.y + LayoutScale(31.0f)),
                       ImGui::GetColorU32(UIDisabledColor), sub.c_str());
          rdl->PopClipRect();

          const ImVec2 badge_sz(LayoutScale(68.0f), LayoutScale(26.0f));
          const ImVec2 bp(rp.x + main_w - badge_sz.x - LayoutScale(14.0f), rp.y + (row_h - badge_sz.y) * 0.5f);
          const ImU32 bcol = is_manual ? IM_COL32(60, 104, 195, 220)
                                       : (cc.enabled ? IM_COL32(38, 160, 96, 235) : IM_COL32(72, 82, 102, 200));
          rdl->AddRectFilled(bp, bp + badge_sz, bcol, LayoutScale(6.0f));
          const char* btxt = is_manual ? "APPLY" : (cc.enabled ? "ON" : "OFF");
          const ImVec2 bts = g_medium_font->CalcTextSizeA(LayoutScale(13.0f), FLT_MAX, 0, btxt);
          rdl->AddText(g_medium_font, LayoutScale(13.0f),
                       ImVec2(bp.x + (badge_sz.x - bts.x) * 0.5f, bp.y + (badge_sz.y - bts.y) * 0.5f),
                       IM_COL32(255, 255, 255, 255), btxt);

          if (clicked_row || (row_focused && pad_ok))
          {
            s_cheat_mgr.focus_zone = 2;
            s_cheat_mgr.row_idx = r;
            s_cheat_mgr.row_col = 0;
            if (hardcore_blocked)
              SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
            else if (is_manual)
            {
              if (s_cheat_mgr.in_game)
              {
                System::ApplyCheatCode(i);
                SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
                ShowToast("Cheat Applied", cc.description);
              }
              else
              {
                SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
                ShowToast("In-Game Only", "Manual codes apply once during active gameplay.");
              }
            }
            else
            {
              const bool next = !cc.enabled;
              if (s_cheat_mgr.in_game)
                System::SetCheatCodeState(i, next);
              else
                cl->SetCodeEnabled(i, next);
              SaveActiveNXCheatList();
              SwitchUIAudio::PlaySfx(next ? SwitchUIAudio::Sfx::ToggleOn : SwitchUIAudio::Sfx::ToggleOff);
            }
          }

          ImGui::SameLine(0, LayoutScale(10.0f));
          if (edit_focused)
            ImGui::PushStyleColor(ImGuiCol_Button, UISecondaryStrongColor);
          const bool clicked_edit = ImGui::Button(ICON_FA_SLIDERS_H "  Edit", ImVec2(edit_w, row_h));
          if (edit_focused)
            ImGui::PopStyleColor();
          if (edit_focused || ImGui::IsItemHovered())
            rdl->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                         ImGui::GetColorU32(UITextHighlightColor), LayoutScale(6.0f), 0, LayoutScale(2.5f));
          if (clicked_edit || (edit_focused && pad_ok))
          {
            s_cheat_mgr.focus_zone = 2;
            s_cheat_mgr.row_idx = r;
            s_cheat_mgr.row_col = 1;
            if (hardcore_blocked)
              SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
            else
              OpenNXCheatRowActions(i);
          }

          ImGui::PopID();
        }
      }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::Separator();
    const float footer_y = ImGui::GetCursorScreenPos().y + LayoutScale(18.0f);
    const ImU32 fg = ImGui::GetColorU32(UIPrimaryTextColor);
    ImGui::GetWindowDrawList()->AddText(g_medium_font, LayoutScale(14.5f),
                                        ImVec2(ImGui::GetCursorScreenPos().x, footer_y - LayoutScale(8.0f)),
                                        ImGui::GetColorU32(UIDisabledColor),
                                        ICON_FA_EXCLAMATION_TRIANGLE "  Cheats may affect stability or saves.");
    const std::array<NXUIAssets::PromptItem, 3> ch_prompts = {{
      {NXUIAssets::PromptIcon::DPad, "Move"},
      {NXUIAssets::PromptIcon::A, "Toggle"},
      {NXUIAssets::PromptIcon::B, "Close"},
    }};
    const ImVec2 wp = ImGui::GetWindowPos();
    const ImVec2 ws = ImGui::GetWindowSize();
    NXUIAssets::DrawPromptBar(ch_prompts, wp.x + ws.x - LayoutScale(22.0f), footer_y, 14.5f, 22.0f, false, fg, fg);
  }
  ImGui::End();
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(3);
}

} // namespace FullscreenUI
