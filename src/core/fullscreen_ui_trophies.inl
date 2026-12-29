// SPDX-License-Identifier: GPL-3.0-or-later
// Redesigned Achievements page (sketch #3):
//   Full-width 5-column horizontal trophy summary (100% Complete, Platinum, Gold, Silver, Bronze)
//   using bespoke 3D sculpted PlayStation-inspired trophy PNGs + inline source pills +
//   circular mini-disc game rows & sleek progress bars.
std::future<NXTrophies::Collection> s_trophy_read;
NXTrophies::Collection s_trophy_collection;
std::string s_trophy_account, s_requested_account;
bool s_trophy_local = true, s_trophy_unofficial = false, s_trophy_refresh = true;
u32 s_trophy_game = 0;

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
  OpenAnchoredChoiceDialog("Trophy Source", ImRect(Point(780, 114), Point(1120, 146)), false, std::move(choices),
    [has_acc = !account.empty()](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i == 0) { s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true; }
    else if (i == 1) {
      if (!has_acc) { DashboardPageTo(DashboardPage::Settings, true); s_settings_category = 6; return; }
      s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
    }
    else if (i == 2) { s_trophy_local = true; s_trophy_unofficial = true; s_trophy_game = 0; s_trophy_refresh = true; }
    else if (i == 3) { DashboardPageTo(DashboardPage::Settings, true); s_settings_category = 6; }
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

  // Inline source selector pills beneath stationary top nav (x=760..1224, y=82..112)
  Label(58, 84, 340, 24, "Achievements", UIBackgroundTextColor);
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
    else if (NavUp())
    {
      EnterZone(FocusZone::TopNav);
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
  if (Control("tr_local", "Local", 796, 82, 86, 30, s_trophy_local && !s_trophy_unofficial, true, true, 13.5f, 15.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 0)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 0;
    s_trophy_local = true; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("tr_account", "Account", 890, 82, 102, 30, !s_trophy_local, has_account, true, 13.5f, 15.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 1)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 1;
    s_trophy_local = false; s_trophy_unofficial = false; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("tr_unofficial", "Unofficial", 1000, 82, 110, 30, s_trophy_unofficial, true, true, 13.5f, 15.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 2)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 2;
    s_trophy_unofficial = true; s_trophy_local = true; s_trophy_game = 0; s_trophy_refresh = true;
  }
  if (Control("tr_setup", ICON_FA_COG "  Setup", 1118, 82, 104, 30, false, true, true, 13.5f, 15.0f,
              ctrl_focus(FocusZone::TrophyToolbar, 3)))
  {
    s_focus_zone = FocusZone::TrophyToolbar; s_trophy_toolbar_idx = 3;
    DashboardPageTo(DashboardPage::Settings, true);
    s_settings_category = 6;
    return;
  }

  if (s_trophy_read.valid() || requested != s_trophy_account)
  {
    Panel(56, 126, 1168, 96, 18.0f, true);
    Label(92, 162, 900, 19, "Loading trophy collections...", UIDisabledColor);
    return;
  }

  const auto& collection = s_trophy_collection;
  auto* dl = ImGui::GetWindowDrawList();

  // Game trophy detail view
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
    if (s_focus_zone == FocusZone::TrophyList)
    {
      if (NavUp())
      {
        if (s_trophy_detail_idx > 0) { s_trophy_detail_idx--; s_apply_zone_focus = true; s_scroll_to_zone_item = true; }
        else if (s_trophy_detail_idx == 0) { s_trophy_detail_idx = -1; s_apply_zone_focus = true; }
        else EnterZone(FocusZone::TrophyToolbar);
      }
      else if (NavDown() && s_trophy_detail_idx < n_trophies - 1)
      {
        s_trophy_detail_idx++; s_apply_zone_focus = true; s_scroll_to_zone_item = true;
      }
    }

    Panel(56, 126, 1168, 102, 18.0f, true);
    if (Control("back_trophies", ICON_FA_UNDO "  Back", 76, 156, 104, 42, false, true, true, 14.5f, 10.0f,
                ctrl_focus(FocusZone::TrophyList, -1)))
    {
      s_trophy_game = 0;
      EnterZone(FocusZone::TrophyList, true);
    }

    const GameList::Entry* entry = FindTrophyGameEntry(g.title);
    NXUIAssets::DrawTexturedDisc(dl, entry ? GetDiscTexture(entry) : nullptr, Point(236, 177), LayoutScale(36.0f), 0.0f,
                                 IM_COL32_WHITE, false, dark, Ink(UITextHighlightColor), false);
    Label(292, 145, 480, 22, CleanDisplayTitle(g.title).c_str(), UIPrimaryTextColor);
    const std::string sub = fmt::format("{} / {} achievements ({:.0f}%)  {}", earned, g.required, pct,
                                        g.Complete(true) ? "|  Hardcore Mastery" : g.Complete() ? "|  Platinum Earned" : "");
    Label(292, 174, 480, 14.5f, sub.c_str(), UIDisabledColor);
    dl->AddRectFilled(Point(292, 200), Point(560, 207), Ink(UIPrimaryDarkColor), LayoutScale(4));
    if (pct > 0.0f)
      dl->AddRectFilled(Point(292, 200), Point(292 + 268.0f * std::clamp(pct / 100.0f, 0.0f, 1.0f), 207),
                        Ink(UISecondaryStrongColor), LayoutScale(4));

    dl->AddLine(Point(804, 142), Point(804, 212), Ink(UIPrimaryLineColor));
    static constexpr NXTrophies::Tier order[] = {
      NXTrophies::Tier::Platinum, NXTrophies::Tier::Gold, NXTrophies::Tier::Silver, NXTrophies::Tier::Bronze};
    for (int k = 0; k < 4; k++)
    {
      const int idx = 3 - k;
      const float tx = 846.0f + k * 92.0f;
      DrawTrophyEmblem(dl, Point(tx, 177), 34.0f, order[k], tc[idx] == 0);
      Label(tx + 24, 165, 52, 20, fmt::format("{}", tc[idx]).c_str(), tc[idx] ? UIPrimaryTextColor : UIDisabledColor);
    }

    ImGui::SetCursorScreenPos(Point(56, 240));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
    ImGui::BeginChild("Trophy details", Point(1168, 408), 0, ImGuiWindowFlags_NoBackground);
    const float row_w = ImGui::GetWindowWidth() - (ImGui::GetScrollMaxY() > 0.0f ? LayoutScale(12.0f) : 0.0f);
    const float row_h = LayoutScale(66);
    const float stride = row_h + LayoutScale(8);
    if (s_focus_zone == FocusZone::TrophyList && s_scroll_to_zone_item && s_trophy_detail_idx >= 0)
    {
      const float item_top = s_trophy_detail_idx * stride;
      const float item_bot = item_top + row_h;
      const float sy = ImGui::GetScrollY();
      const float wh = ImGui::GetWindowHeight();
      if (item_top < sy) ImGui::SetScrollY(std::max(0.0f, item_top - LayoutScale(4)));
      else if (item_bot > sy + wh) ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), item_bot - wh + LayoutScale(4)));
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
        const bool clicked = ImGui::InvisibleButton("##trophy", ImVec2(row_w, row_h));
        if (s_apply_zone_focus && s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx == index)
        { FocusDashboardItem(); s_apply_zone_focus = false; }
        const bool selected_row = s_focus_zone == FocusZone::TrophyList && s_trophy_detail_idx == index;
        const bool focus = selected_row || (!IsGamepadInputSource() && ImGui::IsItemHovered());
        auto* rdl = ImGui::GetWindowDrawList();
        rdl->AddRectFilled(p, p + ImVec2(row_w, row_h), Ink(focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(14));
        rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(focus ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(14), 0,
                     LayoutScale(focus ? 1.8f : 1.0f));

        const ImVec2 ba(p.x + LayoutScale(14), p.y + LayoutScale(11));
        const ImVec2 bb(ba.x + LayoutScale(44), ba.y + LayoutScale(44));
        rdl->AddRectFilled(ba, bb, Ink(UIPrimaryDarkColor), LayoutScale(8));
        if (t.earned && !t.badge_path.empty())
          rdl->AddImageRounded(GetCachedTextureAsync(t.badge_path.c_str()), ba, bb, {0, 0}, {1, 1}, IM_COL32_WHITE, LayoutScale(8));
        else
        {
          const char* sym = t.earned ? ICON_FA_TROPHY : ICON_FA_LOCK;
          const ImVec2 ss = g_large_font->CalcTextSizeA(LayoutScale(19), FLT_MAX, 0.0f, sym);
          rdl->AddText(g_large_font, LayoutScale(19), ImVec2((ba.x + bb.x - ss.x) * 0.5f, (ba.y + bb.y - ss.y) * 0.5f),
                       Ink(UIDisabledColor), sym);
        }

        DrawTrophyEmblem(rdl, ImVec2(p.x + LayoutScale(88), p.y + row_h * 0.5f), 34.0f, tier, !t.earned);

        const std::string title_txt = t.earned ? t.title : "Hidden trophy";
        const std::string desc_txt = t.earned ? t.description : "Earn this achievement to reveal its details.";
        rdl->PushClipRect(p + Point(120, 6), p + ImVec2(row_w - LayoutScale(160), row_h - LayoutScale(6)), true);
        rdl->AddText(g_medium_font, LayoutScale(18.0f),
                     ImVec2(std::floor(p.x + LayoutScale(120) + 0.5f), std::floor(p.y + LayoutScale(11) + 0.5f)),
                     Ink(t.earned ? UIPrimaryTextColor : UIDisabledColor), title_txt.c_str());
        rdl->AddText(g_medium_font, LayoutScale(14.0f),
                     ImVec2(std::floor(p.x + LayoutScale(120) + 0.5f), std::floor(p.y + LayoutScale(36) + 0.5f)),
                     Ink(UIDisabledColor), desc_txt.c_str());
        rdl->PopClipRect();

        const std::string pts = fmt::format("{}  |  {} pts", NXTrophies::Names[static_cast<u8>(tier)], t.points);
        const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(14.0f), FLT_MAX, 0.0f, pts.c_str());
        rdl->AddText(g_medium_font, LayoutScale(14.0f),
                     ImVec2(std::floor(p.x + row_w - ps.x - LayoutScale(20) + 0.5f),
                            std::floor(p.y + (row_h - ps.y) * 0.5f + 0.5f)),
                     Ink(t.earned ? UIPrimaryTextColor : UIDisabledColor), pts.c_str());

        if (clicked && !AnyOverlayActive())
        {
          s_focus_zone = FocusZone::TrophyList;
          s_trophy_detail_idx = index;
          if (!t.earned)
            ImGuiFullscreen::OpenInfoMessageDialog("Hidden trophy", "Earn this achievement to reveal its name, description and badge.");
          else
          {
            std::string description = t.description;
            description += fmt::format("\n\n{} points  |  {}", t.points,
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

  // Sketch #3: Clean 5-column horizontal trophy summary banner:
  //   100% Complete | Platinum | Gold | Silver | Bronze
  Panel(56, 126, 1168, 108, 20.0f, true);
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
  constexpr float kColW = 1168.0f / 5.0f;
  for (int c = 0; c < 5; c++)
  {
    const float x0 = 56.0f + c * kColW;
    if (c > 0)
      dl->AddLine(Point(x0, 148), Point(x0, 212), Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLineColor, 0.65f)));
    NXUIAssets::DrawTrophyIcon(dl, cols[c].icon, Point(x0 + 68.0f, 180.0f), c == 0 ? 58.0f : 52.0f, false);
    Label(x0 + 108.0f, 148.0f, kColW - 116.0f, 32.0f, fmt::format("{}", cols[c].count).c_str(), UIPrimaryTextColor);
    Label(x0 + 108.0f, 184.0f, kColW - 116.0f, 13.5f, cols[c].label, UIDisabledColor);
  }

  const int n_games = static_cast<int>(collection.games.size());
  s_trophy_row_idx = n_games > 0 ? std::clamp(s_trophy_row_idx, 0, n_games - 1) : 0;

  if (s_focus_zone == FocusZone::TrophyList)
  {
    if (NavUp())
    {
      if (s_trophy_row_idx > 0) { s_trophy_row_idx--; s_apply_zone_focus = true; s_scroll_to_zone_item = true; }
      else EnterZone(FocusZone::TrophyToolbar);
    }
    else if (NavDown() && s_trophy_row_idx + 1 < n_games)
    {
      s_trophy_row_idx++; s_apply_zone_focus = true; s_scroll_to_zone_item = true;
    }
  }

  ImGui::SetCursorScreenPos(Point(56, 248));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
  ImGui::BeginChild("Trophy collections", Point(1168, 400), 0, ImGuiWindowFlags_NoBackground);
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
    const float row_h = LayoutScale(76);
    const float stride = row_h + LayoutScale(10);
    if (s_focus_zone == FocusZone::TrophyList && s_scroll_to_zone_item)
    {
      const float item_top = s_trophy_row_idx * stride;
      const float item_bot = item_top + row_h;
      const float sy = ImGui::GetScrollY();
      const float wh = ImGui::GetWindowHeight();
      if (item_top < sy) ImGui::SetScrollY(std::max(0.0f, item_top - LayoutScale(4)));
      else if (item_bot > sy + wh) ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), item_bot - wh + LayoutScale(4)));
      s_scroll_to_zone_item = false;
    }
    static constexpr NXTrophies::Tier tier_order[] = {
      NXTrophies::Tier::Platinum, NXTrophies::Tier::Gold, NXTrophies::Tier::Silver, NXTrophies::Tier::Bronze};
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
        const bool clicked = ImGui::InvisibleButton("##game_trophies", ImVec2(row_w, row_h));
        if (s_apply_zone_focus && s_focus_zone == FocusZone::TrophyList && s_trophy_row_idx == i)
        { FocusDashboardItem(); s_apply_zone_focus = false; }
        const bool selected_row = s_focus_zone == FocusZone::TrophyList && s_trophy_row_idx == i;
        const bool focus = selected_row || (!IsGamepadInputSource() && ImGui::IsItemHovered());

        auto* rdl = ImGui::GetWindowDrawList();
        rdl->AddRectFilled(p, p + ImVec2(row_w, row_h), Ink(focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(16));
        rdl->AddRect(p, p + ImVec2(row_w, row_h), Ink(focus ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(16), 0,
                     LayoutScale(focus ? 1.8f : 1.0f));

        // Circular mini-disc thumbnail matching the disc-based Library
        const GameList::Entry* entry = FindTrophyGameEntry(g.title);
        NXUIAssets::DrawTexturedDisc(rdl, entry ? GetDiscTexture(entry) : nullptr, p + Point(48, 38), LayoutScale(27.0f),
                                     0.0f, IM_COL32_WHITE, false, dark, Ink(UITextHighlightColor), false);

        // Title + PS1 subtitle
        rdl->PushClipRect(p + Point(92, 6), p + Point(575, 42), true);
        rdl->AddText(g_medium_font, LayoutScale(19.0f),
                     ImVec2(std::floor(p.x + LayoutScale(92) + 0.5f), std::floor(p.y + LayoutScale(14) + 0.5f)),
                     Ink(UIPrimaryTextColor), CleanDisplayTitle(g.title).c_str());
        rdl->PopClipRect();
        rdl->AddText(g_medium_font, LayoutScale(13.5f),
                     ImVec2(std::floor(p.x + LayoutScale(92) + 0.5f), std::floor(p.y + LayoutScale(42) + 0.5f)),
                     Ink(UIDisabledColor), fmt::format("PS1  |  {} / {} trophies", earned, g.required).c_str());

        // Progress percentage & bar
        const std::string pct_str = g.required ? fmt::format("{:.0f}%", pct) : "N/A";
        const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(17.0f), FLT_MAX, 0.0f, pct_str.c_str());
        rdl->AddText(g_medium_font, LayoutScale(17.0f),
                     ImVec2(std::floor(p.x + LayoutScale(748) - ps.x + 0.5f), std::floor(p.y + LayoutScale(16) + 0.5f)),
                     Ink(UIPrimaryTextColor), pct_str.c_str());
        const ImVec2 bar_a = p + Point(596, 46);
        const ImVec2 bar_b = p + Point(748, 53);
        rdl->AddRectFilled(bar_a, bar_b, Ink(UIPrimaryDarkColor), LayoutScale(4));
        if (pct > 0.0f)
          rdl->AddRectFilled(bar_a, ImVec2(bar_a.x + LayoutScale(152.0f) * std::clamp(pct / 100.0f, 0.0f, 1.0f), bar_b.y),
                             Ink(UISecondaryStrongColor), LayoutScale(4));

        // Divider + 4 sculpted 3D PlayStation tier counters
        rdl->AddLine(p + Point(776, 16), p + Point(776, 60), Ink(UIPrimaryLineColor));
        for (int k = 0; k < 4; k++)
        {
          const int idx = 3 - k;
          const float tx = 812.0f + k * 88.0f;
          DrawTrophyEmblem(rdl, p + Point(tx, 38), 28.0f, tier_order[k], tc[idx] == 0);
          rdl->AddText(g_medium_font, LayoutScale(17.5f),
                       ImVec2(std::floor(p.x + LayoutScale(tx + 21) + 0.5f), std::floor(p.y + LayoutScale(27) + 0.5f)),
                       Ink(tc[idx] ? UIPrimaryTextColor : UIDisabledColor), fmt::format("{}", tc[idx]).c_str());
        }

        if (clicked && !AnyOverlayActive())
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
