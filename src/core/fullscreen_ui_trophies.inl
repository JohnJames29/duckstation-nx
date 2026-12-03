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
  const float a = dimmed ? 0.36f : 1.0f;
  ImVec4 main_col, hi_col, base_col;
  switch (tier)
  {
    case NXTrophies::Tier::Platinum:
      main_col = ImVec4(0.45f, 0.84f, 1.00f, a);
      hi_col = ImVec4(0.84f, 0.96f, 1.00f, a);
      base_col = ImVec4(0.18f, 0.45f, 0.78f, a);
      break;
    case NXTrophies::Tier::Gold:
      main_col = ImVec4(0.96f, 0.77f, 0.24f, a);
      hi_col = ImVec4(1.00f, 0.92f, 0.56f, a);
      base_col = ImVec4(0.70f, 0.49f, 0.08f, a);
      break;
    case NXTrophies::Tier::Silver:
      main_col = ImVec4(0.77f, 0.82f, 0.90f, a);
      hi_col = ImVec4(0.95f, 0.97f, 1.00f, a);
      base_col = ImVec4(0.46f, 0.53f, 0.63f, a);
      break;
    default:
      main_col = ImVec4(0.82f, 0.50f, 0.27f, a);
      hi_col = ImVec4(0.97f, 0.72f, 0.50f, a);
      base_col = ImVec4(0.54f, 0.28f, 0.12f, a);
      break;
  }

  const ImU32 c_main = Ink(main_col);
  const ImU32 c_hi = Ink(hi_col);
  const ImU32 c_base = Ink(base_col);

  if (tier == NXTrophies::Tier::Platinum && !dimmed)
    dl->AddCircleFilled(ImVec2(center.x, center.y - s * 0.06f), s * 0.56f, IM_COL32(75, 175, 255, 36), 24);

  // Handles
  dl->AddCircle(ImVec2(center.x - s * 0.25f, center.y - s * 0.16f), s * 0.16f, c_base, 14, std::max(1.2f, s * 0.07f));
  dl->AddCircle(ImVec2(center.x + s * 0.25f, center.y - s * 0.16f), s * 0.16f, c_base, 14, std::max(1.2f, s * 0.07f));

  // Cup bowl
  const ImVec2 cup[4] = {
    {center.x - s * 0.26f, center.y - s * 0.36f},
    {center.x + s * 0.26f, center.y - s * 0.36f},
    {center.x + s * 0.14f, center.y + s * 0.08f},
    {center.x - s * 0.14f, center.y + s * 0.08f},
  };
  dl->AddQuadFilled(cup[0], cup[1], cup[2], cup[3], c_main);
  dl->AddRectFilled(ImVec2(center.x - s * 0.28f, center.y - s * 0.39f),
                    ImVec2(center.x + s * 0.28f, center.y - s * 0.31f), c_hi, s * 0.04f);
  // Specular highlight
  dl->AddQuadFilled({center.x - s * 0.16f, center.y - s * 0.30f}, {center.x - s * 0.05f, center.y - s * 0.30f},
                    {center.x - s * 0.03f, center.y + s * 0.02f}, {center.x - s * 0.09f, center.y + s * 0.02f}, c_hi);

  // Stem & stepped base
  dl->AddRectFilled(ImVec2(center.x - s * 0.055f, center.y + s * 0.07f),
                    ImVec2(center.x + s * 0.055f, center.y + s * 0.24f), c_base);
  dl->AddRectFilled(ImVec2(center.x - s * 0.19f, center.y + s * 0.22f),
                    ImVec2(center.x + s * 0.19f, center.y + s * 0.31f), c_main, s * 0.03f);
  dl->AddRectFilled(ImVec2(center.x - s * 0.25f, center.y + s * 0.30f),
                    ImVec2(center.x + s * 0.25f, center.y + s * 0.40f), c_base, s * 0.03f);
}

const GameList::Entry* FindTrophyGameEntry(const std::string& trophy_title)
{
  std::string clean = trophy_title;
  if (clean.size() > 11 && clean.back() == ']' && clean[clean.size() - 10] == '[')
    clean.resize(clean.size() - 11);
  auto lock = GameList::GetLock();
  for (u32 i = 0; i < GameList::GetEntryCount(); ++i)
  {
    const auto* e = GameList::GetEntryByIndex(i);
    if (StringUtil::EqualNoCase(e->title, clean))
      return e;
  }
  for (u32 i = 0; i < GameList::GetEntryCount(); ++i)
  {
    const auto* e = GameList::GetEntryByIndex(i);
    if (e->title.size() >= 5 && std::search(clean.begin(), clean.end(), e->title.begin(), e->title.end(),
        [](char a, char b) { return StringUtil::Strncasecmp(&a, &b, 1) == 0; }) != clean.end())
      return e;
    if (clean.size() >= 4 && std::search(e->title.begin(), e->title.end(), clean.begin(), clean.end(),
        [](char a, char b) { return StringUtil::Strncasecmp(&a, &b, 1) == 0; }) != e->title.end())
      return e;
  }
  return nullptr;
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
  OpenChoiceDialog("Trophy Source", false, std::move(choices), [has_acc = !account.empty()](s32 i, const std::string&, bool) {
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
  if (Control("local", "Local", 492, 17, 88, 30, s_trophy_local && !s_trophy_unofficial, true, true, 14.0f, 7.0f))
  {
    s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("account", "Account", 588, 17, 102, 30, !s_trophy_local, !account.empty(), true, 14.0f, 7.0f))
  {
    s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("variants", "Unofficial", 698, 17, 108, 30, s_trophy_unofficial, true, true, 14.0f, 7.0f))
  {
    s_trophy_unofficial = true; s_trophy_local = true; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("ra-configuration", ICON_FA_COG "  Setup", 814, 17, 96, 30, false, true, true, 14.0f, 7.0f))
  {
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

    // Game Trophy Summary Header Card
    Panel(226, 78, 1024, 94, 12.0f);
    if (Control("back_trophies", ICON_FA_UNDO "  Back", 244, 104, 104, 42, false, true, true, 15.0f, 8.0f))
      s_trophy_game = 0;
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
    ImGui::BeginChild("Trophy details", Point(1024, 462), 0, ImGuiWindowFlags_NavFlattened);
    const float row_w = ImGui::GetContentRegionAvail().x;
    const float row_h = LayoutScale(66);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(g.trophies.size()), row_h + LayoutScale(8));
    while (clipper.Step())
    {
      for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; index++)
      {
        const auto& t = g.trophies[index];
        const auto tier = NXTrophies::Classify(t.points);
        ImGui::PushID(static_cast<int>(t.id));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Button("##trophy", ImVec2(row_w, row_h));
        if (s_enter_content) { FocusDashboardItem(); s_enter_content = false; }
        const bool focus = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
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
    return;
  }

  // Summary Banner Card (Mockup 3)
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

  ImGui::SetCursorScreenPos(Point(226, 184));
  ImGui::BeginChild("Trophy collections", Point(1024, 464), 0, ImGuiWindowFlags_NavFlattened);
  if (collection.games.empty())
  {
    s_enter_content = false;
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
    const float row_w = ImGui::GetContentRegionAvail().x;
    const float row_h = LayoutScale(74);
    const float gap = LayoutScale(10);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(collection.games.size()), row_h + gap);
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
        if (s_enter_content) { FocusDashboardItem(); s_enter_content = false; }
        const bool focus = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());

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
          s_trophy_game = static_cast<u32>(i) + 1;
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
}
