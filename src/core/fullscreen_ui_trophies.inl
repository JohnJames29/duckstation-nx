// SPDX-License-Identifier: GPL-3.0-or-later
// Included in the Switch dashboard namespace. Collection reads never touch the live RA client.
std::future<NXTrophies::Collection> s_trophy_read;
NXTrophies::Collection s_trophy_collection;
std::string s_trophy_account, s_requested_account;
bool s_trophy_local = true, s_trophy_unofficial = false, s_trophy_refresh = true;
u32 s_trophy_game = 0;

void DrawTrophyEmblem(ImDrawList* dl, ImVec2 center, float size, NXTrophies::Tier tier, bool dimmed = false)
{
  const float s = LayoutScale(size);
  const float a = dimmed ? 0.34f : 1.0f;
  ImVec4 main_col, dark_col, hi_col, rim_col, plinth_col;
  switch (tier)
  {
    case NXTrophies::Tier::Platinum:
      main_col = ImVec4(0.62f, 0.85f, 0.99f, a);
      dark_col = ImVec4(0.24f, 0.49f, 0.80f, a);
      hi_col = ImVec4(0.92f, 0.98f, 1.00f, a);
      rim_col = ImVec4(0.45f, 0.78f, 1.00f, a);
      plinth_col = ImVec4(0.18f, 0.32f, 0.56f, a);
      break;
    case NXTrophies::Tier::Gold:
      main_col = ImVec4(0.95f, 0.75f, 0.22f, a);
      dark_col = ImVec4(0.68f, 0.46f, 0.08f, a);
      hi_col = ImVec4(1.00f, 0.93f, 0.58f, a);
      rim_col = ImVec4(0.99f, 0.84f, 0.36f, a);
      plinth_col = ImVec4(0.46f, 0.30f, 0.06f, a);
      break;
    case NXTrophies::Tier::Silver:
      main_col = ImVec4(0.76f, 0.81f, 0.89f, a);
      dark_col = ImVec4(0.45f, 0.51f, 0.61f, a);
      hi_col = ImVec4(0.96f, 0.98f, 1.00f, a);
      rim_col = ImVec4(0.86f, 0.90f, 0.95f, a);
      plinth_col = ImVec4(0.30f, 0.36f, 0.44f, a);
      break;
    default:
      main_col = ImVec4(0.80f, 0.47f, 0.24f, a);
      dark_col = ImVec4(0.50f, 0.25f, 0.10f, a);
      hi_col = ImVec4(0.96f, 0.70f, 0.46f, a);
      rim_col = ImVec4(0.88f, 0.56f, 0.32f, a);
      plinth_col = ImVec4(0.36f, 0.18f, 0.08f, a);
      break;
  }

  const ImU32 c_main = Ink(main_col);
  const ImU32 c_dark = Ink(dark_col);
  const ImU32 c_hi = Ink(hi_col);
  const ImU32 c_rim = Ink(rim_col);
  const ImU32 c_plinth = Ink(plinth_col);

  if (tier == NXTrophies::Tier::Platinum && !dimmed)
  {
    dl->AddCircleFilled(ImVec2(center.x, center.y - s * 0.08f), s * 0.56f, IM_COL32(82, 185, 255, 28), 24);
    dl->AddCircleFilled(ImVec2(center.x, center.y - s * 0.10f), s * 0.36f, IM_COL32(160, 225, 255, 34), 24);
  }
  else if (tier == NXTrophies::Tier::Gold && !dimmed)
  {
    dl->AddCircleFilled(ImVec2(center.x, center.y - s * 0.08f), s * 0.48f, IM_COL32(255, 198, 56, 22), 20);
  }

  const float stroke = std::max(1.2f, s * 0.068f);

  // S-curved PlayStation chalice handles
  dl->PathClear();
  dl->PathLineTo(ImVec2(center.x - s * 0.24f, center.y - s * 0.32f));
  dl->PathBezierCubicCurveTo(
    ImVec2(center.x - s * 0.48f, center.y - s * 0.32f),
    ImVec2(center.x - s * 0.45f, center.y - s * 0.04f),
    ImVec2(center.x - s * 0.14f, center.y - s * 0.02f));
  dl->PathStroke(c_dark, 0, stroke);

  dl->PathClear();
  dl->PathLineTo(ImVec2(center.x + s * 0.24f, center.y - s * 0.32f));
  dl->PathBezierCubicCurveTo(
    ImVec2(center.x + s * 0.48f, center.y - s * 0.32f),
    ImVec2(center.x + s * 0.45f, center.y - s * 0.04f),
    ImVec2(center.x + s * 0.14f, center.y - s * 0.02f));
  dl->PathStroke(c_dark, 0, stroke);

  // Inner handle sheen
  dl->PathClear();
  dl->PathLineTo(ImVec2(center.x - s * 0.24f, center.y - s * 0.33f));
  dl->PathBezierCubicCurveTo(
    ImVec2(center.x - s * 0.44f, center.y - s * 0.33f),
    ImVec2(center.x - s * 0.42f, center.y - s * 0.08f),
    ImVec2(center.x - s * 0.16f, center.y - s * 0.05f));
  dl->PathStroke(c_rim, 0, std::max(0.8f, stroke * 0.45f));

  // Tapered sculptural PlayStation goblet bowl (10-point curved chalice)
  const ImVec2 bowl[10] = {
    {center.x - s * 0.26f, center.y - s * 0.37f},
    {center.x + s * 0.26f, center.y - s * 0.37f},
    {center.x + s * 0.24f, center.y - s * 0.20f},
    {center.x + s * 0.19f, center.y - s * 0.05f},
    {center.x + s * 0.11f, center.y + s * 0.06f},
    {center.x + s * 0.06f, center.y + s * 0.11f},
    {center.x - s * 0.06f, center.y + s * 0.11f},
    {center.x - s * 0.11f, center.y + s * 0.06f},
    {center.x - s * 0.19f, center.y - s * 0.05f},
    {center.x - s * 0.24f, center.y - s * 0.20f},
  };
  dl->AddConvexPolyFilled(bowl, 10, c_main);

  // Right-side sculptural shadow contour for depth
  const ImVec2 shade[6] = {
    {center.x + s * 0.07f, center.y - s * 0.35f},
    {center.x + s * 0.25f, center.y - s * 0.35f},
    {center.x + s * 0.23f, center.y - s * 0.18f},
    {center.x + s * 0.16f, center.y - s * 0.03f},
    {center.x + s * 0.06f, center.y + s * 0.10f},
    {center.x + s * 0.02f, center.y + s * 0.09f},
  };
  dl->AddConvexPolyFilled(shade, 6, c_dark);

  // Flared top crown rim + bright specular highlight ribbon
  dl->AddRectFilled(ImVec2(center.x - s * 0.29f, center.y - s * 0.41f),
                    ImVec2(center.x + s * 0.29f, center.y - s * 0.34f), c_hi, s * 0.035f);
  dl->AddQuadFilled({center.x - s * 0.17f, center.y - s * 0.32f}, {center.x - s * 0.07f, center.y - s * 0.32f},
                    {center.x - s * 0.04f, center.y + s * 0.03f}, {center.x - s * 0.10f, center.y + s * 0.02f}, c_hi);

  // Platinum diamond jewel core at bowl center
  if (tier == NXTrophies::Tier::Platinum)
  {
    const float jc_y = center.y - s * 0.16f;
    const ImVec2 gem[4] = {
      {center.x, jc_y - s * 0.085f},
      {center.x + s * 0.065f, jc_y},
      {center.x, jc_y + s * 0.085f},
      {center.x - s * 0.065f, jc_y},
    };
    dl->AddConvexPolyFilled(gem, 4, c_hi);
  }

  // Stem collar + slim pillar + two-tier PlayStation pedestal
  dl->AddRectFilled(ImVec2(center.x - s * 0.09f, center.y + s * 0.10f),
                    ImVec2(center.x + s * 0.09f, center.y + s * 0.145f), c_rim, s * 0.02f);
  dl->AddRectFilled(ImVec2(center.x - s * 0.045f, center.y + s * 0.14f),
                    ImVec2(center.x + s * 0.045f, center.y + s * 0.26f), c_dark);
  dl->AddRectFilled(ImVec2(center.x - s * 0.15f, center.y + s * 0.24f),
                    ImVec2(center.x + s * 0.15f, center.y + s * 0.305f), c_main, s * 0.025f);
  dl->AddRectFilled(ImVec2(center.x - s * 0.22f, center.y + s * 0.295f),
                    ImVec2(center.x + s * 0.22f, center.y + s * 0.415f), c_plinth, s * 0.03f);
  dl->AddRectFilled(ImVec2(center.x - s * 0.19f, center.y + s * 0.30f),
                    ImVec2(center.x + s * 0.19f, center.y + s * 0.32f), c_rim, s * 0.01f);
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
    {account.empty() ? "Verified account (not signed in)" : fmt::format("Verified account ({})", account), !s_trophy_local && !s_trophy_unofficial},
    {"Unofficial local", s_trophy_unofficial},
    {"RetroAchievements settings...", false},
  };
  OpenAnchoredChoiceDialog("Trophy Source", ImRect(Point(492, 17), Point(698, 49)), false, std::move(choices),
    [has_acc = !account.empty()](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i == 0) { s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true; }
    else if (i == 1) {
      if (!has_acc) { SwitchToSettings(); s_settings_page = SettingsPage::Achievements; QueueResetFocus(); return; }
      s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
    }
    else if (i == 2) { s_trophy_local = true; s_trophy_unofficial = true; s_trophy_game = 0; s_trophy_refresh = true; }
    else if (i == 3) { SwitchToSettings(); s_settings_page = SettingsPage::Achievements; QueueResetFocus(); }
  });
}

void DrawTrophyCollection()
{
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

  // Compact source selector pills aligned cleanly in header space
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
      if (prev != s_trophy_toolbar_idx)
      {
        s_trophy_toolbar_idx = prev;
        s_apply_zone_focus = true;
      }
      else
      {
        EnterZone(FocusZone::Sidebar);
      }
    }
    else if (NavRight())
    {
      const int nxt = next_toolbar_idx(s_trophy_toolbar_idx, +1);
      if (nxt != s_trophy_toolbar_idx)
      {
        s_trophy_toolbar_idx = nxt;
        s_apply_zone_focus = true;
      }
    }
    else if (NavDown())
    {
      if (s_trophy_game > 0)
      {
        s_trophy_detail_idx = -1;
        EnterZone(FocusZone::TrophyList);
      }
      else if (!s_trophy_collection.games.empty() && !s_trophy_read.valid())
      {
        EnterZone(FocusZone::TrophyList, true);
      }
    }
  }

  const auto ctrl_focus = [](FocusZone z, int idx) {
    return (s_apply_zone_focus && s_focus_zone == z &&
            (z == FocusZone::TrophyToolbar ? s_trophy_toolbar_idx == idx : s_trophy_detail_idx == idx));
  };
  if (Control("local", "Local", 492, 17, 88, 30, s_trophy_local && !s_trophy_unofficial, true, true, 14.5f, 7.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 0)))
  {
    s_focus_zone = FocusZone::TrophyToolbar;
    s_trophy_toolbar_idx = 0;
    s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("account", "Account", 588, 17, 102, 30, !s_trophy_local, has_account, true, 14.5f, 7.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 1)))
  {
    s_focus_zone = FocusZone::TrophyToolbar;
    s_trophy_toolbar_idx = 1;
    s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("variants", "Unofficial", 698, 17, 108, 30, s_trophy_unofficial, true, true, 14.5f, 7.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 2)))
  {
    s_focus_zone = FocusZone::TrophyToolbar;
    s_trophy_toolbar_idx = 2;
    s_trophy_unofficial = true; s_trophy_local = true; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("ra-configuration", ICON_FA_COG "  Setup", 814, 17, 96, 30, false, true, true, 14.5f, 7.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 3)))
  {
    s_focus_zone = FocusZone::TrophyToolbar;
    s_trophy_toolbar_idx = 3;
    SwitchToSettings();
    s_settings_page = SettingsPage::Achievements;
    QueueResetFocus();
    return;
  }

  if (s_trophy_read.valid() || requested != s_trophy_account)
  {
    Panel(226, 82, 1024, 96, 12.0f);
    Label(258, 118, 900, 20, "Loading trophy collections...", UIDisabledColor);
    return;
  }

  const auto& collection = s_trophy_collection;
  auto* dl = ImGui::GetWindowDrawList();

  if (s_trophy_game)
  {
    const size_t selected = s_trophy_game - 1;
    if (selected >= collection.games.size())
    {
      s_trophy_game = 0;
      return;
    }
    const auto& g = collection.games[selected];
    const auto tc = g.TierCounts();
    const u32 earned = g.Earned();
    const float pct = g.required ? (100.0f * earned / g.required) : 0.0f;

    const int n_trophies = static_cast<int>(g.trophies.size());
    s_trophy_detail_idx = std::clamp(s_trophy_detail_idx, -1, std::max(-1, n_trophies - 1));
    if (s_focus_zone == FocusZone::TrophyList)
    {
      if (NavUp())
      {
        if (s_trophy_detail_idx > 0)
        {
          s_trophy_detail_idx--;
          s_apply_zone_focus = true;
          s_scroll_to_zone_item = true;
        }
        else if (s_trophy_detail_idx == 0)
        {
          s_trophy_detail_idx = -1;
          s_apply_zone_focus = true;
        }
        else
        {
          EnterZone(FocusZone::TrophyToolbar);
        }
      }
      else if (NavDown())
      {
        if (s_trophy_detail_idx < n_trophies - 1)
        {
          s_trophy_detail_idx++;
          s_apply_zone_focus = true;
          s_scroll_to_zone_item = true;
        }
      }
      else if (NavLeft())
      {
        EnterZone(FocusZone::Sidebar);
      }
    }

    // Game Trophy Summary Header Card
    Panel(226, 78, 1024, 94, 12.0f);
    if (Control("back_trophies", ICON_FA_UNDO "  Back", 244, 104, 104, 42, false, true, true, 15.0f, 8.0f,
                ctrl_focus(FocusZone::TrophyList, -1)))
    {
      s_trophy_game = 0;
      EnterZone(FocusZone::TrophyList, true);
    }
    if (const auto* entry = FindTrophyGameEntry(g.title))
      DrawCover(entry, Point(362, 92), Point(442, 158), 6.0f);
    else
    {
      dl->AddRectFilled(Point(362, 92), Point(442, 158), Ink(UIPrimaryDarkColor), LayoutScale(6));
      DrawTrophyEmblem(dl, Point(402, 125), 34.0f, NXTrophies::Tier::Gold);
    }
    Label(456, 94, 430, 22, g.title.c_str(), UIPrimaryTextColor);
    const std::string sub = fmt::format("{} / {} achievements ({:.0f}%)   {}", earned, g.required, pct,
                                        g.Complete(true) ? "Hardcore Mastery" : g.Complete() ? "Platinum Earned" : "");
    Label(456, 124, 430, 15, sub.c_str(), UIDisabledColor);
    // Progress bar
    dl->AddRectFilled(Point(456, 149), Point(686, 155), Ink(UIPrimaryDarkColor), LayoutScale(3));
    if (pct > 0.0f)
      dl->AddRectFilled(Point(456, 149), Point(456 + 230.0f * std::clamp(pct / 100.0f, 0.0f, 1.0f), 155),
                        Ink(UISecondaryStrongColor), LayoutScale(3));

    dl->AddLine(Point(904, 94), Point(904, 156), Ink(UIPrimaryLineColor));
    static constexpr NXTrophies::Tier order[] = {
      NXTrophies::Tier::Platinum, NXTrophies::Tier::Gold, NXTrophies::Tier::Silver, NXTrophies::Tier::Bronze};
    for (int k = 0; k < 4; k++)
    {
      const int idx = 3 - k;
      const float tx = 928.0f + k * 80.0f;
      DrawTrophyEmblem(dl, Point(tx, 125), 24.0f, order[k], tc[idx] == 0);
      Label(tx + 18, 114, 52, 19, fmt::format("{}", tc[idx]).c_str(), tc[idx] ? UIPrimaryTextColor : UIDisabledColor);
    }

    ImGui::SetCursorScreenPos(Point(226, 186));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(8.0f));
    ImGui::BeginChild("Trophy details", Point(1024, 462), 0, ImGuiWindowFlags_NoBackground);
    const float row_w = ImGui::GetWindowWidth() - (ImGui::GetScrollMaxY() > 0.0f ? LayoutScale(12.0f) : 0.0f);
    const float row_h = LayoutScale(66);
    const float stride = row_h + LayoutScale(8);
    if (s_focus_zone == FocusZone::TrophyList && s_scroll_to_zone_item && s_trophy_detail_idx >= 0)
    {
      const float item_top = s_trophy_detail_idx * stride;
      const float item_bot = item_top + row_h;
      const float sy = ImGui::GetScrollY();
      const float wh = ImGui::GetWindowHeight();
      if (item_top < sy)
        ImGui::SetScrollY(std::max(0.0f, item_top - LayoutScale(4)));
      else if (item_bot > sy + wh)
        ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), item_bot - wh + LayoutScale(4)));
      s_scroll_to_zone_item = false;
    }
    ImGuiListClipper clipper;
    clipper.Begin(n_trophies, stride);
    while (clipper.Step())
    {
      for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; index++)
      {
        const auto& t = g.trophies[index];
        const auto tier = NXTrophies::Classify(t.points);
        ImGui::PushID(static_cast<int>(t.id));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Button("##trophy", ImVec2(row_w, row_h));
        if (s_apply_zone_focus && s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx == index)
        {
          FocusDashboardItem();
          s_apply_zone_focus = false;
        }
        const bool selected_row = s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx == index;
        const bool focus = selected_row || ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
        auto* rdl = ImGui::GetWindowDrawList();
        rdl->AddRectFilled(p, p + ImVec2(row_w, row_h), Ink(focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(10));
        rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(focus ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(10), 0,
                     LayoutScale(focus ? 2.2f : 1.0f));

        // Badge or lock box
        const ImVec2 ba(p.x + LayoutScale(14), p.y + LayoutScale(11));
        const ImVec2 bb(ba.x + LayoutScale(44), ba.y + LayoutScale(44));
        rdl->AddRectFilled(ba, bb, Ink(UIPrimaryDarkColor), LayoutScale(6));
        if (t.earned && !t.badge_path.empty())
          rdl->AddImageRounded(GetCachedTextureAsync(t.badge_path.c_str()), ba, bb, {0, 0}, {1, 1}, IM_COL32_WHITE, LayoutScale(6));
        else
        {
          const char* sym = t.earned ? ICON_FA_TROPHY : ICON_FA_LOCK;
          const ImVec2 ss = g_large_font->CalcTextSizeA(LayoutScale(20), FLT_MAX, 0.0f, sym);
          rdl->AddText(g_large_font, LayoutScale(20), ImVec2((ba.x + bb.x - ss.x) * 0.5f, (ba.y + bb.y - ss.y) * 0.5f),
                       Ink(UIDisabledColor), sym);
        }

        DrawTrophyEmblem(rdl, ImVec2(p.x + LayoutScale(84), p.y + row_h * 0.5f), 26.0f, tier, !t.earned);

        const std::string title_txt = t.earned ? t.title : "Hidden trophy";
        const std::string desc_txt = t.earned ? t.description : "Earn this achievement to reveal its details.";
        rdl->PushClipRect(p + Point(112, 6), p + ImVec2(row_w - LayoutScale(140), row_h - LayoutScale(6)), true);
        rdl->AddText(g_medium_font, LayoutScale(18.5f),
                     ImVec2(std::floor(p.x + LayoutScale(112) + 0.5f), std::floor(p.y + LayoutScale(11) + 0.5f)),
                     Ink(t.earned ? UIPrimaryTextColor : UIDisabledColor), title_txt.c_str());
        rdl->AddText(g_medium_font, LayoutScale(14.5f),
                     ImVec2(std::floor(p.x + LayoutScale(112) + 0.5f), std::floor(p.y + LayoutScale(36) + 0.5f)),
                     Ink(UIDisabledColor), desc_txt.c_str());
        rdl->PopClipRect();

        const std::string pts = fmt::format("{}   |   {} pts", NXTrophies::Names[static_cast<u8>(tier)], t.points);
        const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(14.5f), FLT_MAX, 0.0f, pts.c_str());
        rdl->AddText(g_medium_font, LayoutScale(14.5f),
                     ImVec2(std::floor(p.x + row_w - ps.x - LayoutScale(18) + 0.5f),
                            std::floor(p.y + (row_h - ps.y) * 0.5f + 0.5f)),
                     Ink(t.earned ? UIPrimaryTextColor : UIDisabledColor), pts.c_str());

        if (clicked)
        {
          s_focus_zone = FocusZone::TrophyList;
          s_trophy_detail_idx = index;
          if (!t.earned)
            ImGuiFullscreen::OpenInfoMessageDialog("Hidden trophy", "Earn this achievement to reveal its name, description and badge.");
          else
          {
            std::string description = t.description;
            description += fmt::format("\n\n{} points   |   {}", t.points,
                                       s_trophy_unofficial ? "Unofficial local profile" :
                                       s_trophy_local ? "Local offline" :
                                       t.hardcore ? "Verified Hardcore" : "Verified Casual");
            if (t.rarity > 0 && t.rarity < 100)
              description += fmt::format("\nRarity: {:.2f}%", t.rarity);
            ImGuiFullscreen::OpenInfoMessageDialog(t.title, std::move(description));
          }
        }
        ImGui::PopID();
      }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    return;
  }

  // Summary Banner Card
  Panel(226, 78, 1024, 92, 12.0f);
  const u64 total_trophies = static_cast<u64>(collection.counts[0]) + collection.counts[1] +
                             collection.counts[2] + collection.counts[3];
  DrawTrophyEmblem(dl, Point(282, 124), 48.0f, NXTrophies::Tier::Platinum, false);
  Label(326, 98, 145, 29, fmt::format("{}", total_trophies).c_str(), UIPrimaryTextColor);
  Label(326, 130, 145, 14, fmt::format("Total Trophies  ·  Lv.{}", 1 + collection.xp / 100).c_str(), UIDisabledColor);
  dl->AddLine(Point(488, 96), Point(488, 152), Ink(UIPrimaryLineColor));

  static constexpr NXTrophies::Tier tier_order[] = {
    NXTrophies::Tier::Platinum, NXTrophies::Tier::Gold, NXTrophies::Tier::Silver, NXTrophies::Tier::Bronze};
  for (int k = 0; k < 4; k++)
  {
    const int idx = 3 - k;
    const float tx = 540.0f + k * 176.0f;
    DrawTrophyEmblem(dl, Point(tx, 124), 30.0f, tier_order[k], false);
    Label(tx + 24, 110, 126, 24, fmt::format("{}", collection.counts[idx]).c_str(), UIPrimaryTextColor);
  }

  const int n_games = static_cast<int>(collection.games.size());
  if (n_games > 0)
    s_trophy_row_idx = std::clamp(s_trophy_row_idx, 0, n_games - 1);
  else
    s_trophy_row_idx = 0;

  if (s_focus_zone == FocusZone::TrophyList)
  {
    if (NavUp())
    {
      if (s_trophy_row_idx > 0)
      {
        s_trophy_row_idx--;
        s_apply_zone_focus = true;
        s_scroll_to_zone_item = true;
      }
      else
      {
        EnterZone(FocusZone::TrophyToolbar);
      }
    }
    else if (NavDown())
    {
      if (s_trophy_row_idx + 1 < n_games)
      {
        s_trophy_row_idx++;
        s_apply_zone_focus = true;
        s_scroll_to_zone_item = true;
      }
    }
    else if (NavLeft())
    {
      EnterZone(FocusZone::Sidebar);
    }
  }

  ImGui::SetCursorScreenPos(Point(226, 184));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(8.0f));
  ImGui::BeginChild("Trophy collections", Point(1024, 464), 0, ImGuiWindowFlags_NoBackground);
  if (collection.games.empty())
  {
    if (s_focus_zone == FocusZone::TrophyList)
      EnterZone(FocusZone::TrophyToolbar);
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(w, LayoutScale(120)), Ink(UIPrimaryColor), LayoutScale(12));
    ImGui::GetWindowDrawList()->AddRect(p, p + ImVec2(w, LayoutScale(120)), Ink(UIPrimaryLineColor), LayoutScale(12));
    const char* msg = s_trophy_unofficial ? "Scan a version with a validated compatibility profile to see its trophies here." :
                      s_trophy_local ? "Download a game set in RetroAchievements settings to see its local trophies here." :
                      "Load a supported game while signed in to read its verified unlock history.";
    ImGui::SetCursorPos(Point(24, 24));
    ImGui::PushFont(g_large_font);
    ImGui::TextWrapped("%s", msg);
    ImGui::PopFont();
  }
  else
  {
    const float row_w = ImGui::GetWindowWidth() - (ImGui::GetScrollMaxY() > 0.0f ? LayoutScale(12.0f) : 0.0f);
    const float row_h = LayoutScale(74);
    const float gap = LayoutScale(10);
    const float stride = row_h + gap;
    if (s_focus_zone == FocusZone::TrophyList && s_scroll_to_zone_item)
    {
      const float item_top = s_trophy_row_idx * stride;
      const float item_bot = item_top + row_h;
      const float sy = ImGui::GetScrollY();
      const float wh = ImGui::GetWindowHeight();
      if (item_top < sy)
        ImGui::SetScrollY(std::max(0.0f, item_top - LayoutScale(4)));
      else if (item_bot > sy + wh)
        ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), item_bot - wh + LayoutScale(4)));
      s_scroll_to_zone_item = false;
    }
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
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Button("##game_trophies", ImVec2(row_w, row_h));
        if (s_apply_zone_focus && s_focus_zone == FocusZone::TrophyList && s_trophy_row_idx == i)
        {
          FocusDashboardItem();
          s_apply_zone_focus = false;
        }
        const bool selected_row = s_focus_zone == FocusZone::TrophyList && s_trophy_row_idx == i;
        const bool focus = selected_row || ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());

        auto* rdl = ImGui::GetWindowDrawList();
        rdl->AddRectFilled(p, p + ImVec2(row_w, row_h), Ink(focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(10));
        rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(focus ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(10), 0,
                     LayoutScale(focus ? 2.2f : 1.0f));

        // Cover thumbnail
        const ImVec2 ca(p.x + LayoutScale(12), p.y + LayoutScale(9));
        const ImVec2 cb(ca.x + LayoutScale(76), ca.y + LayoutScale(56));
        if (const auto* entry = FindTrophyGameEntry(g.title))
          DrawCover(entry, ca, cb, 6.0f);
        else
        {
          rdl->AddRectFilled(ca, cb, Ink(UIPrimaryDarkColor), LayoutScale(6));
          rdl->AddRect(ca, cb, Ink(UIPrimaryLineColor), LayoutScale(6));
          DrawTrophyEmblem(rdl, ImVec2((ca.x + cb.x) * 0.5f, (ca.y + cb.y) * 0.5f), 28.0f, NXTrophies::Tier::Gold);
        }

        // Title + [PS1] badge
        rdl->PushClipRect(p + Point(104, 6), p + Point(505, 40), true);
        rdl->AddText(g_medium_font, LayoutScale(19.0f),
                     ImVec2(std::floor(p.x + LayoutScale(104) + 0.5f), std::floor(p.y + LayoutScale(11) + 0.5f)),
                     Ink(UIPrimaryTextColor), g.title.c_str());
        rdl->PopClipRect();

        const ImVec2 ba = p + Point(104, 41);
        const ImVec2 bb = p + Point(148, 61);
        rdl->AddRectFilled(ba, bb, Ink(UIPrimaryDarkColor), LayoutScale(4));
        rdl->AddRect(ba, bb, Ink(UIPrimaryLineColor), LayoutScale(4));
        const ImVec2 ps1_sz = g_medium_font->CalcTextSizeA(LayoutScale(13.5f), FLT_MAX, 0.0f, "PS1");
        rdl->AddText(g_medium_font, LayoutScale(13.5f),
                     ImVec2(std::floor((ba.x + bb.x - ps1_sz.x) * 0.5f + 0.5f),
                            std::floor((ba.y + bb.y - ps1_sz.y) * 0.5f + 0.5f)),
                     Ink(UIDisabledColor), "PS1");

        // Percentage & sleek progress bar
        const std::string pct_str = g.required ? fmt::format("{:.0f}%", pct) : "N/A";
        const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(17.0f), FLT_MAX, 0.0f, pct_str.c_str());
        rdl->AddText(g_medium_font, LayoutScale(17.0f),
                     ImVec2(std::floor(p.x + LayoutScale(650) - ps.x + 0.5f), std::floor(p.y + LayoutScale(15) + 0.5f)),
                     Ink(UIPrimaryTextColor), pct_str.c_str());
        const ImVec2 bar_a = p + Point(522, 44);
        const ImVec2 bar_b = p + Point(650, 50);
        rdl->AddRectFilled(bar_a, bar_b, Ink(UIPrimaryDarkColor), LayoutScale(3));
        if (pct > 0.0f)
        {
          const ImU32 fill = s_theme == NXTheme::Dark ? IM_COL32(107, 192, 255, 255) : Ink(UISecondaryStrongColor);
          rdl->AddRectFilled(bar_a, ImVec2(bar_a.x + LayoutScale(128.0f) * std::clamp(pct / 100.0f, 0.0f, 1.0f), bar_b.y),
                             fill, LayoutScale(3));
        }

        // Divider + 4 PlayStation tier counters
        rdl->AddLine(p + Point(672, 16), p + Point(672, 58), Ink(UIPrimaryLineColor));
        for (int k = 0; k < 4; k++)
        {
          const int idx = 3 - k;
          const float tx = 702.0f + k * 80.0f;
          DrawTrophyEmblem(rdl, p + Point(tx, 37), 22.0f, tier_order[k], tc[idx] == 0);
          rdl->AddText(g_medium_font, LayoutScale(17.0f),
                       ImVec2(std::floor(p.x + LayoutScale(tx + 17) + 0.5f), std::floor(p.y + LayoutScale(26) + 0.5f)),
                       Ink(tc[idx] ? UIPrimaryTextColor : UIDisabledColor), fmt::format("{}", tc[idx]).c_str());
        }

        if (clicked)
        {
          s_trophy_row_idx = i;
          s_trophy_game = static_cast<u32>(i) + 1;
          s_trophy_detail_idx = 0;
          EnterZone(FocusZone::TrophyList, true);
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
}
