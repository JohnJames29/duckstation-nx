// SPDX-License-Identifier: GPL-3.0-or-later
// Polished Achievements page (sketch #3) — enlarged typography & 3D trophy renders.
std::future<NXTrophies::Collection> s_trophy_read;
NXTrophies::Collection s_trophy_collection;
std::string s_trophy_account, s_requested_account;
bool s_trophy_local = true, s_trophy_unofficial = false, s_trophy_refresh = true;
u32 s_trophy_game = 0;
float s_trophy_list_scroll = 0.0f;
float s_trophy_detail_scroll = 0.0f;
bool s_trophy_list_scroll_follow = false;
bool s_trophy_detail_scroll_follow = false;
float s_trophy_list_hl_y = -1.0f;
float s_trophy_detail_hl_y = -1.0f;

NXUIAssets::TrophyIcon ToUIAssetTrophy(NXTrophies::Tier tier)
{
  switch (tier)
  {
    case NXTrophies::Tier::Platinum: return NXUIAssets::TrophyIcon::Platinum;
    case NXTrophies::Tier::Gold:     return NXUIAssets::TrophyIcon::Gold;
    case NXTrophies::Tier::Silver:   return NXUIAssets::TrophyIcon::Silver;
    default:                         return NXUIAssets::TrophyIcon::Bronze;
  }
}

void DrawTrophyEmblem(ImDrawList* dl, ImVec2 center, float size, NXTrophies::Tier tier, bool dimmed = false)
{
  NXUIAssets::DrawTrophyIcon(dl, ToUIAssetTrophy(tier), center, size, dimmed);
}

std::string NormalizeTrophyTitle(const std::string& input)
{
  std::string out;
  out.reserve(input.size());
  int paren_depth = 0;
  bool last_space = true;
  for (unsigned char ch : input)
  {
    if (ch == '(' || ch == '[') { paren_depth++; continue; }
    if (ch == ')' || ch == ']') { if (paren_depth > 0) paren_depth--; continue; }
    if (paren_depth > 0) continue;
    if (std::isalnum(ch))
    {
      out.push_back(static_cast<char>(std::tolower(ch)));
      last_space = false;
    }
    else if (!last_space)
    {
      out.push_back(' ');
      last_space = true;
    }
  }
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  return out;
}

const GameList::Entry* FindTrophyGameEntry(const std::string& trophy_title)
{
  const std::string clean = NormalizeTrophyTitle(trophy_title);
  if (clean.empty())
    return nullptr;
  auto lock = GameList::GetLock();
  const GameList::Entry* partial = nullptr;
  for (u32 i = 0; i < GameList::GetEntryCount(); ++i)
  {
    const auto* e = GameList::GetEntryByIndex(i);
    const std::string norm = NormalizeTrophyTitle(e->title);
    if (norm == clean)
      return e;
    if (!partial && norm.size() >= 5 && clean.size() >= 5 &&
        (norm.find(clean) != std::string::npos || clean.find(norm) != std::string::npos))
      partial = e;
  }
  return partial;
}

void OpenTrophySourceMenu()
{
  const auto account = Host::GetBaseStringSettingValue("Cheevos", "Username");
  ImGuiFullscreen::ChoiceDialogOptions choices = {
    {"Local offline", s_trophy_local && !s_trophy_unofficial},
    {account.empty() ? "Verified account (not signed in)" : fmt::format("Verified account ({})", account),
     !s_trophy_local && !s_trophy_unofficial},
    {"Unofficial local", s_trophy_unofficial},
    {"RetroAchievements settings...", false},
  };
  OpenAnchoredChoiceDialog("Trophy Source", ImRect(Point(750, 118), Point(1120, 152)), false, std::move(choices),
    [has_acc = !account.empty()](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i == 0) { s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_list_hl_y = -1.0f; s_trophy_detail_hl_y = -1.0f; s_trophy_refresh = true; }
    else if (i == 1) {
      if (!has_acc) { DashboardPageTo(DashboardPage::Settings); s_settings_category = 6; return; }
      s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_list_hl_y = -1.0f; s_trophy_detail_hl_y = -1.0f; s_trophy_refresh = true;
    }
    else if (i == 2) { s_trophy_local = true; s_trophy_unofficial = true; s_trophy_game = 0; s_trophy_list_hl_y = -1.0f; s_trophy_detail_hl_y = -1.0f; s_trophy_refresh = true; }
    else if (i == 3) { DashboardPageTo(DashboardPage::Settings); s_settings_category = 6; }
  });
}

void DrawTrophyCollection()
{
  const bool dark = s_theme == NXTheme::Dark;
  const auto account = Host::GetBaseStringSettingValue("Cheevos", "Username");
  if (account.empty() && !s_trophy_local) { s_trophy_local = true; s_trophy_game = 0; s_trophy_refresh = true; }
  const std::string requested = s_trophy_unofficial ? "variant" : s_trophy_local ? "local" : "account/" + account;
  if (s_trophy_read.valid() && s_trophy_read.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
  {
    auto collection = s_trophy_read.get();
    if (s_requested_account == requested)
    {
      s_trophy_collection = std::move(collection);
      s_trophy_account = requested;
    }
  }
  if (!s_trophy_read.valid() && (s_trophy_refresh || requested != s_trophy_account))
  {
    s_trophy_refresh = false;
    s_requested_account = requested;
    s_trophy_read = std::async(std::launch::async, NXTrophies::ReadCollection, EmuFolders::DataRoot,
                               s_trophy_local ? std::string() : account, s_trophy_unofficial);
  }

  Label(54, 83, 340, 27, "Achievements", UIBackgroundTextColor);
  const bool has_account = !account.empty();
  const auto next_toolbar_idx = [has_account](int cur, int dir) {
    for (int step = cur + dir; step >= 0 && step <= 3; step += dir)
    {
      if (step != 1 || has_account)
        return step;
    }
    return cur;
  };
  if (s_focus_zone == FocusZone::TrophyToolbar)
  {
    if (s_trophy_toolbar_idx == 1 && !has_account)
      s_trophy_toolbar_idx = 2;
    if (NavLeft())
    {
      const int prev = next_toolbar_idx(s_trophy_toolbar_idx, -1);
      if (prev != s_trophy_toolbar_idx) { s_trophy_toolbar_idx = prev; s_apply_zone_focus = true; }
    }
    else if (NavRight())
    {
      const int nxt = next_toolbar_idx(s_trophy_toolbar_idx, +1);
      if (nxt != s_trophy_toolbar_idx) { s_trophy_toolbar_idx = nxt; s_apply_zone_focus = true; }
    }
    else if (NavDown())
    {
      if (s_trophy_game > 0) { s_trophy_detail_idx = -1; EnterZone(FocusZone::TrophyList); }
      else if (!s_trophy_collection.games.empty() && !s_trophy_read.valid()) EnterZone(FocusZone::TrophyList, true);
    }
  }

  const auto ctrl_focus = [](FocusZone z, int idx) {
    return (s_apply_zone_focus && s_focus_zone == z &&
            (z == FocusZone::TrophyToolbar ? s_trophy_toolbar_idx == idx : s_trophy_detail_idx == idx));
  };
  if (Control("tr_local", "Local", 760, 80, 94, 34, s_trophy_local && !s_trophy_unofficial, true, true, 15.0f, 17.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 0)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 0;
    s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_list_hl_y = -1.0f; s_trophy_detail_hl_y = -1.0f; s_trophy_refresh = true;
  }
  if (Control("tr_account", "Account", 862, 80, 112, 34, !s_trophy_local, has_account, true, 15.0f, 17.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 1)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 1;
    s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_list_hl_y = -1.0f; s_trophy_detail_hl_y = -1.0f; s_trophy_refresh = true;
  }
  if (Control("tr_unofficial", "Unofficial", 982, 80, 122, 34, s_trophy_unofficial, true, true, 15.0f, 17.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 2)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 2;
    s_trophy_unofficial = true; s_trophy_local = true; s_trophy_game = 0; s_trophy_list_hl_y = -1.0f; s_trophy_detail_hl_y = -1.0f; s_trophy_refresh = true;
  }
  if (Control("tr_setup", ICON_FA_COG "  Setup", 1112, 80, 116, 34, false, true, true, 15.0f, 17.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 3)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 3;
    DashboardPageTo(DashboardPage::Settings);
    s_settings_category = 6;
    return;
  }

  if (s_trophy_read.valid() || requested != s_trophy_account)
  {
    Panel(52, 126, 1176, 100, 18.0f, true);
    Label(92, 162, 900, 21, "Loading trophy collections...", UIDisabledColor);
    return;
  }

  const auto& collection = s_trophy_collection;
  auto* dl = ImGui::GetWindowDrawList();

  if (s_trophy_game)
  {
    const size_t selected = s_trophy_game - 1;
    if (selected >= collection.games.size()) { s_trophy_game = 0; return; }
    const auto& g = collection.games[selected];
    const auto tc = g.TierCounts();
    const u32 earned = g.Earned();
    const float pct = g.required ? (100.0f * earned / g.required) : 0.0f;

    const int n_trophies = static_cast<int>(g.trophies.size());
    s_trophy_detail_idx = std::clamp(s_trophy_detail_idx, -1, std::max(-1, n_trophies - 1));
    bool trophy_confirm = false;
    if (s_focus_zone == FocusZone::TrophyList)
    {
      if (NavUp())
      {
        if (s_trophy_detail_idx > 0) { s_trophy_detail_idx--; s_trophy_detail_scroll_follow = true; }
        else if (s_trophy_detail_idx == 0) { s_trophy_detail_idx = -1; s_apply_zone_focus = true; }
        else EnterZone(FocusZone::TrophyToolbar);
      }
      else if (NavDown() && s_trophy_detail_idx < n_trophies - 1)
      {
        s_trophy_detail_idx++; s_trophy_detail_scroll_follow = true;
      }
      else if (!AnyOverlayActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadL2, true) && s_trophy_detail_idx > 0)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_trophy_detail_idx = std::max(0, s_trophy_detail_idx - 5);
        s_trophy_detail_scroll_follow = true;
      }
      else if (!AnyOverlayActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadR2, true) && s_trophy_detail_idx + 1 < n_trophies)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_trophy_detail_idx = std::min(n_trophies - 1, s_trophy_detail_idx + 5);
        s_trophy_detail_scroll_follow = true;
      }
      else if (!AnyOverlayActive() && s_trophy_detail_idx >= 0 &&
               (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)))
      {
        trophy_confirm = true;
      }
    }

    Panel(52, 126, 1176, 106, 18.0f, true);
    if (Control("back_trophies", ICON_FA_UNDO "  Back", 72, 157, 112, 44, false, true, true, 16.0f, 10.0f,
                ctrl_focus(FocusZone::TrophyList, -1)))
    {
      s_trophy_game = 0;
      s_trophy_detail_hl_y = -1.0f;
      s_trophy_detail_scroll = 0.0f;
      s_trophy_list_scroll_follow = true;
      EnterZone(FocusZone::TrophyList, false);
    }

    const GameList::Entry* entry = FindTrophyGameEntry(g.title);
    NXUIAssets::DrawTexturedDisc(dl, entry ? GetDiscTexture(entry) : nullptr, Point(240, 179), LayoutScale(38.0f), 0.0f,
                                 IM_COL32_WHITE, false, dark, Ink(UITextHighlightColor), false);
    Label(298, 144, 480, 24, CleanDisplayTitle(g.title).c_str(), UIPrimaryTextColor);
    const std::string sub = fmt::format("{} / {} achievements ({:.0f}%)  {}", earned, g.required, pct,
                                        g.Complete(true) ? "|  Hardcore Mastery" : g.Complete() ? "|  Platinum Earned" : "");
    Label(298, 175, 480, 16.0f, sub.c_str(), UIDisabledColor);
    dl->AddRectFilled(Point(298, 203), Point(574, 211), Ink(UIPrimaryDarkColor), LayoutScale(4));
    if (pct > 0.0f)
      dl->AddRectFilled(Point(298, 203), Point(298 + 276.0f * std::clamp(pct / 100.0f, 0.0f, 1.0f), 211),
                        Ink(UISecondaryStrongColor), LayoutScale(4));

    dl->AddLine(Point(804, 142), Point(804, 216), Ink(UIPrimaryLineColor));
    static constexpr NXTrophies::Tier order[] = {
      NXTrophies::Tier::Platinum, NXTrophies::Tier::Gold, NXTrophies::Tier::Silver, NXTrophies::Tier::Bronze};
    for (int k = 0; k < 4; k++)
    {
      const int idx = 3 - k;
      const float tx = 846.0f + k * 92.0f;
      DrawTrophyEmblem(dl, Point(tx, 179), 38.0f, order[k], tc[idx] == 0);
      Label(tx + 26, 165, 52, 22, fmt::format("{}", tc[idx]).c_str(), tc[idx] ? UIPrimaryTextColor : UIDisabledColor);
    }

    ImGui::SetCursorScreenPos(Point(52, 244));
    const float row_h = LayoutScale(74);
    const float row_gap = LayoutScale(8);
    const float stride = row_h + row_gap;
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, row_gap));
    const ImGuiWindowFlags tr_child_flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav |
      (AnyOverlayActive() ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0);
    ImGui::BeginChild("Trophy details", Point(1176, 398), 0, tr_child_flags);
    const float row_w = ImGui::GetWindowWidth() - (ImGui::GetScrollMaxY() > 0.0f ? LayoutScale(12.0f) : 0.0f);
    if (SwitchInputSource::IsTouchDragging() || std::abs(ImGui::GetIO().MouseWheel) > 0.001f)
    {
      s_trophy_detail_scroll_follow = false;
      s_trophy_detail_scroll = ImGui::GetScrollY();
    }
    if (s_trophy_detail_scroll_follow && s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx >= 0)
    {
      const float item_top = s_trophy_detail_idx * stride;
      const float item_bot = item_top + row_h;
      const float wh = ImGui::GetWindowHeight();
      const float max_s = ImGui::GetScrollMaxY();
      const float pad = LayoutScale(12);
      float target_s = std::clamp(s_trophy_detail_scroll, 0.0f, max_s);
      if (item_top < target_s + pad) target_s = std::max(0.0f, item_top - pad);
      else if (item_bot > target_s + wh - pad) target_s = std::min(max_s, item_bot - wh + pad);
      if (s_reduce_animations || std::abs(target_s - s_trophy_detail_scroll) < 0.5f)
      {
        s_trophy_detail_scroll = target_s;
        if (std::abs(target_s - ImGui::GetScrollY()) < 1.0f)
          s_trophy_detail_scroll_follow = false;
      }
      else
      {
        s_trophy_detail_scroll += (target_s - s_trophy_detail_scroll) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
      }
      ImGui::SetScrollY(std::clamp(s_trophy_detail_scroll, 0.0f, max_s));
    }
    else
    {
      s_trophy_detail_scroll = ImGui::GetScrollY();
    }
    if (s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx >= 0)
    {
      const float target_cy = s_trophy_detail_idx * stride;
      if (s_trophy_detail_hl_y < 0.0f || s_reduce_animations || std::abs(target_cy - s_trophy_detail_hl_y) < 0.5f)
        s_trophy_detail_hl_y = target_cy;
      else
        s_trophy_detail_hl_y += (target_cy - s_trophy_detail_hl_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 22.0f);
    }
    int opened_detail_idx = -1;
    ImGuiListClipper clipper;
    clipper.Begin(n_trophies, stride);
    while (clipper.Step())
    {
      for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; index++)
      {
        const auto& t = g.trophies[index];
        const auto tier = NXTrophies::Classify(t.points);
        ImGui::PushID(static_cast<int>(t.id));
        ImGui::SetCursorPosY(index * stride);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton("##trophy", ImVec2(row_w, row_h));
        const bool selected_row = s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx == index;
        const bool focus = selected_row || (!IsGamepadInputSource() && ImGui::IsItemHovered());
        auto* rdl = ImGui::GetWindowDrawList();
        rdl->AddRectFilled(p, p + ImVec2(row_w, row_h), Ink(focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(14));
        rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(UIPrimaryLineColor), LayoutScale(14), 0, LayoutScale(1.0f));
        if (!selected_row && focus)
          rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(UITextHighlightColor), LayoutScale(14), 0, LayoutScale(2.0f));

        const ImVec2 ba(p.x + LayoutScale(14), p.y + LayoutScale(13));
        const ImVec2 bb(ba.x + LayoutScale(48), ba.y + LayoutScale(48));
        rdl->AddRectFilled(ba, bb, Ink(UIPrimaryDarkColor), LayoutScale(8));
        if (!t.badge_path.empty())
        {
          if (GPUTexture* bt = GetCachedTextureAsync(t.badge_path.c_str()))
            rdl->AddImageRounded(bt, ba, bb, {0, 0}, {1, 1},
                                 t.earned ? IM_COL32_WHITE : IM_COL32(150, 158, 175, 190), LayoutScale(8));
          else
          {
            const char* sym = t.earned ? ICON_FA_TROPHY : ICON_FA_LOCK;
            const ImVec2 ss = g_large_font->CalcTextSizeA(LayoutScale(20), FLT_MAX, 0.0f, sym);
            rdl->AddText(g_large_font, LayoutScale(20), ImVec2((ba.x + bb.x - ss.x) * 0.5f, (ba.y + bb.y - ss.y) * 0.5f),
                         Ink(UIDisabledColor), sym);
          }
        }
        else
        {
          const char* sym = t.earned ? ICON_FA_TROPHY : ICON_FA_LOCK;
          const ImVec2 ss = g_large_font->CalcTextSizeA(LayoutScale(20), FLT_MAX, 0.0f, sym);
          rdl->AddText(g_large_font, LayoutScale(20), ImVec2((ba.x + bb.x - ss.x) * 0.5f, (ba.y + bb.y - ss.y) * 0.5f),
                       Ink(t.earned ? UISecondaryStrongColor : UIDisabledColor), sym);
        }

        DrawTrophyEmblem(rdl, ImVec2(p.x + LayoutScale(92), p.y + row_h * 0.5f), 38.0f, tier, !t.earned);

        const std::string title_txt = !t.title.empty() ? t.title : fmt::format("Achievement #{}", t.id);
        const std::string desc_txt = !t.description.empty() ? t.description : "No description available.";
        rdl->PushClipRect(p + Point(126, 6), p + ImVec2(row_w - LayoutScale(184), row_h - LayoutScale(6)), true);
        rdl->AddText(g_medium_font, LayoutScale(19.5f),
                     ImVec2(std::floor(p.x + LayoutScale(126) + 0.5f), std::floor(p.y + LayoutScale(12) + 0.5f)),
                     Ink(t.earned ? UIPrimaryTextColor : ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, 0.80f)),
                     title_txt.c_str());
        rdl->AddText(g_medium_font, LayoutScale(15.0f),
                     ImVec2(std::floor(p.x + LayoutScale(126) + 0.5f), std::floor(p.y + LayoutScale(41) + 0.5f)),
                     Ink(UIDisabledColor), desc_txt.c_str());
        rdl->PopClipRect();

        const std::string pts = fmt::format("{}  |  {} pts", NXTrophies::Names[static_cast<u8>(tier)], t.points);
        const std::string status_lbl = t.earned ? "Unlocked" : "Locked";
        const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(15.0f), FLT_MAX, 0.0f, pts.c_str());
        const ImVec2 ss = g_medium_font->CalcTextSizeA(LayoutScale(13.0f), FLT_MAX, 0.0f, status_lbl.c_str());
        rdl->AddText(g_medium_font, LayoutScale(15.0f),
                     ImVec2(std::floor(p.x + row_w - ps.x - LayoutScale(20) + 0.5f), std::floor(p.y + LayoutScale(15) + 0.5f)),
                     Ink(t.earned ? UIPrimaryTextColor : UIDisabledColor), pts.c_str());
        rdl->AddText(g_medium_font, LayoutScale(13.0f),
                     ImVec2(std::floor(p.x + row_w - ss.x - LayoutScale(20) + 0.5f), std::floor(p.y + LayoutScale(42) + 0.5f)),
                     Ink(t.earned ? UISecondaryStrongColor : UIDisabledColor), status_lbl.c_str());

        if (clicked && !AnyOverlayActive())
        {
          s_focus_zone = FocusZone::TrophyList;
          s_trophy_detail_idx = index;
          opened_detail_idx = index;
        }
        ImGui::PopID();
      }
    }
    if (s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx >= 0 && s_trophy_detail_hl_y >= 0.0f)
    {
      const ImVec2 wp = ImGui::GetWindowPos();
      const float hy = std::floor(wp.y + s_trophy_detail_hl_y - ImGui::GetScrollY() + 0.5f);
      auto* hdl = ImGui::GetWindowDrawList();
      hdl->AddRect(ImVec2(wp.x, hy), ImVec2(wp.x + row_w, hy + row_h),
                   Ink(UITextHighlightColor), LayoutScale(14), 0, LayoutScale(2.4f));
    }
    if (trophy_confirm && s_trophy_detail_idx >= 0 && s_trophy_detail_idx < n_trophies)
      opened_detail_idx = s_trophy_detail_idx;
    if (opened_detail_idx >= 0)
    {
      const auto& t = g.trophies[opened_detail_idx];
      const auto tier = NXTrophies::Classify(t.points);
      const std::string title_txt = !t.title.empty() ? t.title : fmt::format("Achievement #{}", t.id);
      std::string description = !t.description.empty() ? t.description : "No description available.";
      description += fmt::format("\n\n{}  |  {}  |  {} points  |  {}",
                                 t.earned ? "Unlocked" : "Locked",
                                 NXTrophies::Names[static_cast<u8>(tier)],
                                 t.points,
                                 s_trophy_unofficial ? "Unofficial local profile" :
                                 s_trophy_local ? "Local offline" :
                                 t.hardcore ? "Verified Hardcore" : "Verified Casual");
      if (t.rarity > 0 && t.rarity < 100)
        description += fmt::format("\nRarity: {:.2f}%", t.rarity);
      ImGuiFullscreen::OpenInfoMessageDialog(title_txt, std::move(description));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    return;
  }

  // Enlarged 5-column horizontal trophy summary banner
  Panel(52, 126, 1176, 114, 20.0f, true);
  u32 games_complete = 0;
  for (const auto& g : collection.games)
  {
    if (g.Complete())
      games_complete++;
  }
  struct SummaryCol { NXUIAssets::TrophyIcon icon; u32 count; const char* label; };
  const SummaryCol cols[5] = {
    {NXUIAssets::TrophyIcon::Complete100, games_complete,       "100% Complete"},
    {NXUIAssets::TrophyIcon::Platinum,    collection.counts[3], "Platinum"},
    {NXUIAssets::TrophyIcon::Gold,        collection.counts[2], "Gold"},
    {NXUIAssets::TrophyIcon::Silver,      collection.counts[1], "Silver"},
    {NXUIAssets::TrophyIcon::Bronze,      collection.counts[0], "Bronze"},
  };
  constexpr float kColW = 1176.0f / 5.0f;
  for (int c = 0; c < 5; c++)
  {
    const float x0 = 52.0f + c * kColW;
    if (c > 0)
      dl->AddLine(Point(x0, 148), Point(x0, 218), Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLineColor, 0.65f)));
    NXUIAssets::DrawTrophyIcon(dl, cols[c].icon, Point(x0 + 62.0f, 183.0f), c == 0 ? 64.0f : 58.0f, false);
    Label(x0 + 104.0f, 146.0f, kColW - 112.0f, 36.0f, fmt::format("{}", cols[c].count).c_str(), UIPrimaryTextColor);
    Label(x0 + 104.0f, 188.0f, kColW - 112.0f, 15.5f, cols[c].label, UIDisabledColor);
  }

  const int n_games = static_cast<int>(collection.games.size());
  s_trophy_row_idx = n_games > 0 ? std::clamp(s_trophy_row_idx, 0, n_games - 1) : 0;

  bool list_confirm = false;
  if (s_focus_zone == FocusZone::TrophyList)
  {
    if (NavUp())
    {
      if (s_trophy_row_idx > 0) { s_trophy_row_idx--; s_trophy_list_scroll_follow = true; }
      else EnterZone(FocusZone::TrophyToolbar);
    }
    else if (NavDown() && s_trophy_row_idx + 1 < n_games)
    {
      s_trophy_row_idx++; s_trophy_list_scroll_follow = true;
    }
    else if (!AnyOverlayActive() && n_games > 0 && ImGui::IsKeyPressed(ImGuiKey_GamepadL2, true) && s_trophy_row_idx > 0)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      s_trophy_row_idx = std::max(0, s_trophy_row_idx - 4);
      s_trophy_list_scroll_follow = true;
    }
    else if (!AnyOverlayActive() && n_games > 0 && ImGui::IsKeyPressed(ImGuiKey_GamepadR2, true) && s_trophy_row_idx + 1 < n_games)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      s_trophy_row_idx = std::min(n_games - 1, s_trophy_row_idx + 4);
      s_trophy_list_scroll_follow = true;
    }
    else if (!AnyOverlayActive() && n_games > 0 &&
             (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)))
    {
      list_confirm = true;
    }
  }

  ImGui::SetCursorScreenPos(Point(52, 252));
  const float list_row_h = LayoutScale(80);
  const float list_row_gap = LayoutScale(10);
  const float list_stride = list_row_h + list_row_gap;
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, list_row_gap));
  const ImGuiWindowFlags tr_list_flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav |
    (AnyOverlayActive() ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0);
  ImGui::BeginChild("Trophy collections", Point(1176, 392), 0, tr_list_flags);
  if (collection.games.empty())
  {
    if (s_focus_zone == FocusZone::TrophyList)
      EnterZone(FocusZone::TrophyToolbar);
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(w, LayoutScale(120)), Ink(UIPrimaryColor), LayoutScale(16));
    ImGui::GetWindowDrawList()->AddRect(p, p + ImVec2(w, LayoutScale(120)), Ink(UIPrimaryLineColor), LayoutScale(16));
    const char* msg = s_trophy_unofficial ? "Scan a version with a validated compatibility profile to see its trophies here." :
                      s_trophy_local ? "Download a game set in Achievements settings to see its local trophies here." :
                      "Load a supported game while signed in to read its verified unlock history.";
    ImGui::SetCursorPos(Point(28, 30));
    ImGui::PushFont(g_large_font);
    ImGui::TextWrapped("%s", msg);
    ImGui::PopFont();
  }
  else
  {
    const float row_w = ImGui::GetWindowWidth() - (ImGui::GetScrollMaxY() > 0.0f ? LayoutScale(12.0f) : 0.0f);
    const float row_h = list_row_h;
    const float stride = list_stride;
    if (SwitchInputSource::IsTouchDragging() || std::abs(ImGui::GetIO().MouseWheel) > 0.001f)
    {
      s_trophy_list_scroll_follow = false;
      s_trophy_list_scroll = ImGui::GetScrollY();
    }
    if (s_trophy_list_scroll_follow && s_focus_zone == FocusZone::TrophyList)
    {
      const float item_top = s_trophy_row_idx * stride;
      const float item_bot = item_top + row_h;
      const float wh = ImGui::GetWindowHeight();
      const float max_s = ImGui::GetScrollMaxY();
      const float pad = LayoutScale(12);
      float target_s = std::clamp(s_trophy_list_scroll, 0.0f, max_s);
      if (item_top < target_s + pad) target_s = std::max(0.0f, item_top - pad);
      else if (item_bot > target_s + wh - pad) target_s = std::min(max_s, item_bot - wh + pad);
      if (s_reduce_animations || std::abs(target_s - s_trophy_list_scroll) < 0.5f)
      {
        s_trophy_list_scroll = target_s;
        if (std::abs(target_s - ImGui::GetScrollY()) < 1.0f)
          s_trophy_list_scroll_follow = false;
      }
      else
      {
        s_trophy_list_scroll += (target_s - s_trophy_list_scroll) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
      }
      ImGui::SetScrollY(std::clamp(s_trophy_list_scroll, 0.0f, max_s));
    }
    else
    {
      s_trophy_list_scroll = ImGui::GetScrollY();
    }
    if (s_focus_zone == FocusZone::TrophyList && n_games > 0)
    {
      const float target_cy = s_trophy_row_idx * stride;
      if (s_trophy_list_hl_y < 0.0f || s_reduce_animations || std::abs(target_cy - s_trophy_list_hl_y) < 0.5f)
        s_trophy_list_hl_y = target_cy;
      else
        s_trophy_list_hl_y += (target_cy - s_trophy_list_hl_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 22.0f);
    }
    static constexpr NXTrophies::Tier tier_order[] = {
      NXTrophies::Tier::Platinum, NXTrophies::Tier::Gold, NXTrophies::Tier::Silver, NXTrophies::Tier::Bronze};
    int open_game_idx = -1;
    ImGuiListClipper clipper;
    clipper.Begin(n_games, stride);
    while (clipper.Step())
    {
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
      {
        const auto& g = collection.games[i];
        const auto tc = g.TierCounts();
        const u32 earned = g.Earned();
        const float pct = g.required ? (100.0f * earned / g.required) : 0.0f;
        ImGui::PushID(i);
        ImGui::SetCursorPosY(i * stride);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton("##game_trophies", ImVec2(row_w, row_h));
        const bool selected_row = s_focus_zone == FocusZone::TrophyList && s_trophy_row_idx == i;
        const bool focus = selected_row || (!IsGamepadInputSource() && ImGui::IsItemHovered());

        auto* rdl = ImGui::GetWindowDrawList();
        rdl->AddRectFilled(p, p + ImVec2(row_w, row_h), Ink(focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(16));
        rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(UIPrimaryLineColor), LayoutScale(16), 0, LayoutScale(1.0f));
        if (!selected_row && focus)
          rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(UITextHighlightColor), LayoutScale(16), 0, LayoutScale(2.0f));

        const GameList::Entry* entry = FindTrophyGameEntry(g.title);
        NXUIAssets::DrawTexturedDisc(rdl, entry ? GetDiscTexture(entry) : nullptr, p + Point(50, 40), LayoutScale(29.0f),
                                     0.0f, IM_COL32_WHITE, false, dark, Ink(UITextHighlightColor), false);

        rdl->PushClipRect(p + Point(96, 6), p + Point(575, 44), true);
        rdl->AddText(g_medium_font, LayoutScale(20.5f),
                     ImVec2(std::floor(p.x + LayoutScale(96) + 0.5f), std::floor(p.y + LayoutScale(14) + 0.5f)),
                     Ink(UIPrimaryTextColor), CleanDisplayTitle(g.title).c_str());
        rdl->PopClipRect();
        rdl->AddText(g_medium_font, LayoutScale(15.5f),
                     ImVec2(std::floor(p.x + LayoutScale(96) + 0.5f), std::floor(p.y + LayoutScale(44) + 0.5f)),
                     Ink(UIDisabledColor), fmt::format("PS1  |  {} / {} trophies", earned, g.required).c_str());

        const std::string pct_str = g.required ? fmt::format("{:.0f}%", pct) : "N/A";
        const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(18.5f), FLT_MAX, 0.0f, pct_str.c_str());
        rdl->AddText(g_medium_font, LayoutScale(18.5f),
                     ImVec2(std::floor(p.x + LayoutScale(752) - ps.x + 0.5f), std::floor(p.y + LayoutScale(16) + 0.5f)),
                     Ink(UIPrimaryTextColor), pct_str.c_str());
        const ImVec2 bar_a = p + Point(598, 49);
        const ImVec2 bar_b = p + Point(752, 57);
        rdl->AddRectFilled(bar_a, bar_b, Ink(UIPrimaryDarkColor), LayoutScale(4));
        if (pct > 0.0f)
          rdl->AddRectFilled(bar_a, ImVec2(bar_a.x + LayoutScale(154.0f) * std::clamp(pct / 100.0f, 0.0f, 1.0f), bar_b.y),
                             Ink(UISecondaryStrongColor), LayoutScale(4));

        rdl->AddLine(p + Point(778, 16), p + Point(778, 64), Ink(UIPrimaryLineColor));
        for (int k = 0; k < 4; k++)
        {
          const int idx = 3 - k;
          const float tx = 814.0f + k * 89.0f;
          DrawTrophyEmblem(rdl, p + Point(tx, 40), 32.0f, tier_order[k], tc[idx] == 0);
          rdl->AddText(g_medium_font, LayoutScale(18.5f),
                       ImVec2(std::floor(p.x + LayoutScale(tx + 23) + 0.5f), std::floor(p.y + LayoutScale(28) + 0.5f)),
                       Ink(tc[idx] ? UIPrimaryTextColor : UIDisabledColor), fmt::format("{}", tc[idx]).c_str());
        }

        if (clicked && !AnyOverlayActive())
          open_game_idx = i;
        ImGui::PopID();
      }
    }
    if (s_focus_zone == FocusZone::TrophyList && n_games > 0 && s_trophy_list_hl_y >= 0.0f)
    {
      const ImVec2 wp = ImGui::GetWindowPos();
      const float hy = std::floor(wp.y + s_trophy_list_hl_y - ImGui::GetScrollY() + 0.5f);
      auto* hdl = ImGui::GetWindowDrawList();
      hdl->AddRect(ImVec2(wp.x, hy), ImVec2(wp.x + row_w, hy + row_h),
                   Ink(UITextHighlightColor), LayoutScale(16), 0, LayoutScale(2.4f));
    }
    if (list_confirm && s_trophy_row_idx >= 0 && s_trophy_row_idx < n_games)
      open_game_idx = s_trophy_row_idx;
    if (open_game_idx >= 0)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      s_trophy_row_idx = open_game_idx;
      s_trophy_game = static_cast<u32>(open_game_idx) + 1;
      s_trophy_detail_idx = 0;
      s_trophy_detail_hl_y = -1.0f;
      s_trophy_detail_scroll = 0.0f;
      s_trophy_detail_scroll_follow = true;
      EnterZone(FocusZone::TrophyList, false);
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
}
