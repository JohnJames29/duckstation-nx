// SPDX-License-Identifier: GPL-3.0-or-later
// Switch dashboard, drawn inside the existing fullscreen ImGui frame.
namespace FullscreenUI {
namespace {
enum class DashboardPage { Home, Library, Recents, Settings, Achievements };
DashboardPage s_dashboard_page = DashboardPage::Home;
constexpr const char* page_names[] = {"Home", "Library", "Recents", "Settings", "Achievements"};
constexpr const char* page_icons[] = {ICON_FA_HOME, ICON_FA_GAMEPAD, ICON_FA_CLOCK, ICON_FA_COG, ICON_FA_TROPHY};
constexpr const char* filter_names[] = {"All Games", "Favorites", "Recently Played", "Single-player only",
  "2 players", "3 players", "4 players", "5 or more players", "Matches connected players"};
constexpr const char* sort_names[] = {"Type", "Serial", "Title", "File Title", "Time Played", "Last Played",
                                      "File Size", "Uncompressed Size"};
std::string s_search, s_selected_path, s_collection;
std::vector<std::string> s_favorites, s_collection_paths;
std::vector<const GameList::Entry*> s_visible, s_recent, s_starred;
u64 s_index_revision = ~u64(0);
enum class FocusZone
{
  Sidebar,
  HomeHero,
  HomeRecent,
  HomeFavorites,
  LibToolbar,
  LibGrid,
  LibInspector,
  SettingsCats,
  SettingsContent,
  TrophyToolbar,
  TrophyList
};
FocusZone s_focus_zone = FocusZone::Sidebar;
bool s_apply_zone_focus = true, s_scroll_to_zone_item = false, s_nav_consumed = false;
int s_filter = 0, s_previous_controller_count = -1;
bool s_index_dirty = true, s_dashboard_initialized = false;
int s_home_hero_idx = 0, s_home_recent_idx = 0, s_home_fav_idx = 0;
int s_lib_toolbar_idx = 0, s_lib_grid_idx = 0, s_lib_inspector_idx = 0;
int s_settings_category = 0;
std::array<float, 10> s_settings_scroll{};
bool s_settings_caches_ready = false, s_was_in_settings_content = false, s_reset_settings_nav = false;
int s_trophy_toolbar_idx = 0, s_trophy_row_idx = 0, s_trophy_detail_idx = 0;
float s_sidebar_pill_y = -1.0f, s_cat_pill_y = -1.0f;
float s_page_fade = 1.0f, s_cat_fade = 1.0f, s_inspector_fade = 1.0f;
std::string s_inspector_prev_path;
std::string s_featured_path, s_featured_serial;
std::unique_ptr<GPUTexture> s_featured_texture;
std::future<std::optional<ExtendedSaveStateInfo>> s_featured_read;
std::unordered_map<std::string, bool> s_resume_available;

extern bool s_trophy_refresh;
std::string CleanDisplayTitle(const std::string& raw)
{
  std::string out = raw;
  // Strip trailing parenthetical region/language dumps like " (Europe) (En,Fr,De,Es,It,Nl)"
  // while preserving "(Disc N)" when present.
  std::string disc_tag;
  while (true)
  {
    const size_t end = out.find_last_not_of(" \t");
    if (end == std::string::npos || out[end] != ')')
      break;
    const size_t open = out.rfind('(', end);
    if (open == std::string::npos)
      break;
    const std::string tag = out.substr(open, end - open + 1);
    if (tag.find("Disc ") != std::string::npos || tag.find("disc ") != std::string::npos)
      disc_tag = " " + tag;
    out.resize(open);
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '\t'))
    out.pop_back();
  if (out.empty())
    return raw;
  return out + disc_tag;
}
bool ModalActive()
{
  return AreAnyDialogsOpen() || ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) || s_save_state_selector_open;
}
bool NavUp()
{
  const bool p = !s_nav_consumed && !ModalActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) ||
          ImGui::IsKeyPressed(ImGuiKey_UpArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
bool NavDown()
{
  const bool p = !s_nav_consumed && !ModalActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) ||
          ImGui::IsKeyPressed(ImGuiKey_DownArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
bool NavLeft()
{
  const bool p = !s_nav_consumed && !ModalActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) ||
          ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
bool NavRight()
{
  const bool p = !s_nav_consumed && !ModalActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) ||
          ImGui::IsKeyPressed(ImGuiKey_RightArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
void EnterZone(FocusZone zone, bool scroll = false)
{
  s_focus_zone = zone;
  s_apply_zone_focus = true;
  s_nav_consumed = true;
  if (scroll)
    s_scroll_to_zone_item = true;
  ImGui::NavMoveRequestCancel();
}
void DashboardPageTo(DashboardPage page)
{
  if (s_dashboard_page == DashboardPage::Settings && page != DashboardPage::Settings)
    CloseNXCard();
  if (page == DashboardPage::Home)
    SwitchToLanding();
  else
    SwitchToGameList();
  if (page == DashboardPage::Achievements) s_trophy_refresh = true;
  if (page != DashboardPage::Settings) s_settings_caches_ready = false;
  if (s_dashboard_page != page)
    s_page_fade = 0.28f;
  s_dashboard_page = page;
  s_was_in_settings_content = false;
  s_index_dirty = true;
  EnterZone(FocusZone::Sidebar);
}

void SelectDashboardPageFromSidebar(DashboardPage page, bool keep_sidebar_focus = true)
{
  if (s_dashboard_page == page)
    return;
  if (s_dashboard_page == DashboardPage::Settings)
  {
    s_settings_caches_ready = false;
    CloseNXCard();
  }
  s_page_fade = 0.28f;
  s_dashboard_page = page;
  s_current_main_window = (page == DashboardPage::Home) ? MainWindowType::Landing : MainWindowType::GameList;
  if (page == DashboardPage::Library || page == DashboardPage::Recents)
  {
    auto lock = Host::GetSettingsLock();
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }
  if (page == DashboardPage::Achievements) s_trophy_refresh = true;
  s_was_in_settings_content = false;
  s_index_dirty = true;
  if (keep_sidebar_focus)
    EnterZone(FocusZone::Sidebar);
}

void OpenLibrarySetup()
{
  SwitchToGameList();
  s_current_main_window = MainWindowType::GameListSettings;
}

void ManageCollections(const GameList::Entry* entry);
std::string Metadata(const GameList::Entry& e);

void OpenDashboardOptions()
{
  ImGuiFullscreen::ChoiceDialogOptions options = {{"Start Game / BIOS", false}, {"Library Settings", false},
    {"Connect Controllers", false}, {"Resume Last Session", false}, {"About DuckStation", false}, {"Exit", false}};
  const std::string path = s_selected_path;
  if (!path.empty() && (s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents))
  {
    options.emplace_back("Selected game options", false);
    options.emplace_back("Add to or remove from collection", false);
    options.emplace_back("Game information", false);
  }
  OpenChoiceDialog("Options", false, std::move(options), [path](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    switch (i) {
      case 0: s_current_main_window = MainWindowType::StartGame; QueueResetFocus(); break;
      case 1: OpenLibrarySetup(); break;
      case 2: Host::RunOnCPUThread([] { SwitchInputSource::ConnectControllers(true); }); break;
      case 3: DoResume(); break;
      case 4: OpenAboutWindow(); break;
      case 5: s_current_main_window = MainWindowType::Exit; QueueResetFocus(); break;
      case 6:
      case 7:
      case 8: {
        const auto lock = GameList::GetLock();
        if (const auto* entry = GameList::GetEntryForPath(path.c_str()))
        {
          if (i == 6) HandleGameListOptions(entry);
          else if (i == 7) ManageCollections(entry);
          else
          {
            std::string info = Metadata(*entry);
            if (!entry->serial.empty()) info += "\n" + entry->serial;
            if (const auto* game = GameDatabase::GetEntryForSerial(entry->serial); game && game->max_players)
              info += fmt::format("\nPlayers: {}–{}", std::max<unsigned>(1, game->min_players), game->max_players);
            if (!entry->disc_set_name.empty() && entry->disc_set_index >= 0)
              info += fmt::format("\n{} · Disc {}", entry->disc_set_name, entry->disc_set_index + 1);
            info += "\n" + entry->path;
            ImGuiFullscreen::OpenInfoMessageDialog(entry->title, std::move(info));
          }
        }
        break;
      }
    }
  });
}

bool InList(const std::vector<std::string>& paths, const std::string& path)
{
  return std::find(paths.begin(), paths.end(), path) != paths.end();
}

void ToggleMembership(const char* section, const char* key, const std::string& path, std::vector<std::string>& list)
{
  if (InList(list, path))
    Host::RemoveValueFromBaseStringListSetting(section, key, path.c_str());
  else
    Host::AddValueToBaseStringListSetting(section, key, path.c_str());
  list = Host::GetBaseStringListSetting(section, key);
  SetSettingsChanged(nullptr);
  s_index_dirty = true;
}

int PhysicalPlayerCount()
{
  int count = 0;
  for (u32 i = 0; i < SwitchInputSource::NUM_CONTROLLERS; i++)
    count += SwitchInputSource::PhysicalStyle(i) != 0;
  return count;
}

bool IncludesSearch(const std::string& text)
{
  return std::search(text.begin(), text.end(), s_search.begin(), s_search.end(),
    [](char a, char b) { return StringUtil::Strncasecmp(&a, &b, 1) == 0; }) != text.end();
}

bool MatchesFilter(const GameList::Entry& entry, int count)
{
  if (!s_collection.empty() && !InList(s_collection_paths, entry.path)) return false;
  if (!s_search.empty() && !IncludesSearch(entry.title) && !IncludesSearch(entry.serial)) return false;
  if (s_filter == 1) return InList(s_favorites, entry.path);
  if (s_filter == 2) return entry.last_played_time > 0;
  if (s_filter < 3) return true;
  const auto* game = GameDatabase::GetEntryForSerial(entry.serial);
  if (!game || !game->max_players) return false;
  if (s_filter == 3) return game->max_players == 1;
  if (s_filter == 7) return game->max_players >= 5;
  const int desired = s_filter == 8 ? count : s_filter - 2;
  return desired >= std::max<int>(1, game->min_players) && desired <= game->max_players;
}

void UpdateDashboardIndex()
{
  const int players = PhysicalPlayerCount();
  if (!s_index_dirty && s_index_revision == GameList::GetRevision() &&
      (s_filter != 8 || players == s_previous_controller_count)) return;
  s_previous_controller_count = players;
  s_index_revision = GameList::GetRevision();
  s_index_dirty = false;
  PopulateGameListEntryList();
  s_recent.clear();
  s_visible.clear();
  s_starred.clear();
  for (const auto* entry : s_game_list_sorted_entries) {
    if (entry->last_played_time > 0) s_recent.push_back(entry);
    if (InList(s_favorites, entry->path)) s_starred.push_back(entry);
    if (MatchesFilter(*entry, players)) s_visible.push_back(entry);
  }
  std::stable_sort(s_recent.begin(), s_recent.end(), [](const auto* a, const auto* b) {
    return a->last_played_time > b->last_played_time;
  });
  const auto& entries = s_dashboard_page == DashboardPage::Recents ? s_recent : s_visible;
  const auto found = std::find_if(entries.begin(), entries.end(), [](const auto* e) { return e->path == s_selected_path; });
  if (found == entries.end()) s_selected_path = entries.empty() ? std::string() : entries.front()->path;
}

// Coordinates are in the reference layout's 1280 x 720 handheld space.
ImFont* SwitchFontForSize(float size)
{
  return (size <= 19.5f && g_medium_font) ? g_medium_font : g_large_font;
}
ImVec2 Point(float x, float y) { return LayoutScale(x, y); }
ImVec2 SnapPoint(float x, float y)
{
  const ImVec2 p = LayoutScale(x, y);
  return ImVec2(std::floor(p.x + 0.5f), std::floor(p.y + 0.5f));
}
ImU32 Ink(const ImVec4& color) { return ImGui::GetColorU32(color); }
void Label(float x, float y, float width, float size, const char* text, ImVec4 color, bool wrap = false)
{
  auto* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = SnapPoint(x, y);
  ImFont* const font = SwitchFontForSize(size);
  dl->PushClipRect(p, ImVec2(p.x + LayoutScale(width), p.y + LayoutScale(size * (wrap ? 2.55f : 1.45f))), true);
  dl->AddText(font, LayoutScale(size), p, Ink(color), text, nullptr, wrap ? LayoutScale(width) : 0.0f);
  dl->PopClipRect();
}

void DrawAtmosphere()
{
  auto* dl = ImGui::GetWindowDrawList();
  if (s_theme == NXTheme::Dark)
  {
    const ImU32 glow_tr = IM_COL32(38, 92, 215, 42);
    const ImU32 glow_bl = IM_COL32(38, 92, 215, 46);
    const ImU32 zero = IM_COL32(14, 19, 34, 0);
    dl->AddRectFilledMultiColor(Point(520, 0), Point(1280, 460), zero, glow_tr, zero, zero);
    dl->AddRectFilledMultiColor(Point(0, 340), Point(420, 680), zero, zero, zero, glow_bl);
  }
  else if (s_theme == NXTheme::Light)
  {
    const ImU32 glow = IM_COL32(39, 119, 217, 16);
    const ImU32 zero = IM_COL32(221, 225, 233, 0);
    dl->AddRectFilledMultiColor(Point(520, 0), Point(1280, 440), zero, glow, zero, zero);
    dl->AddRectFilledMultiColor(Point(0, 360), Point(380, 680), zero, zero, zero, glow);
  }
}

void DrawActivePill(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool focused)
{
  DrawSwitchActivePill(dl, a, b, rounding, focused);
}

void Panel(float x, float y, float w, float h, float r = 12.0f)
{
  auto* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(Point(x, y), Point(x + w, y + h), Ink(UIPrimaryColor), LayoutScale(r));
  dl->AddRect(Point(x, y), Point(x + w, y + h), Ink(UIPrimaryLineColor), LayoutScale(r), 0, LayoutScale(1.0f));
}

void FocusDashboardItem()
{
  NXDashboardNavigation::FocusItem();
  ImGuiFullscreen::ForceKeyNavEnabled();
}

bool Control(const char* id, const char* text, float x, float y, float w, float h, bool primary = false,
             bool enabled = true, bool centered = false, float font_size = 17.0f, float rounding = 8.0f,
             bool focus_this = false)
{
  const ImVec2 a = Point(x, y);
  const ImVec2 b = Point(x + w, y + h);
  ImGui::SetCursorScreenPos(a);
  ImGui::PushID(id);
  ImGui::BeginDisabled(!enabled);
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
  const bool clicked = ImGui::Button("##action", Point(w, h));
  if (focus_this && enabled)
  {
    FocusDashboardItem();
    s_apply_zone_focus = false;
  }
  const bool focused = ImGui::IsItemFocused();
  const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
  ImGui::PopStyleColor(3);
  ImGui::EndDisabled();
  ImGui::PopID();

  auto* dl = ImGui::GetWindowDrawList();
  if (primary && enabled)
  {
    DrawActivePill(dl, a, b, rounding, focused || hovered);
  }
  else
  {
    const ImVec4 fill = enabled ? ((focused || hovered) ? UIPrimaryLightColor : UISecondaryColor) : UIPrimaryDarkColor;
    dl->AddRectFilled(a, b, Ink(fill), LayoutScale(rounding));
    dl->AddRect(a, b, Ink((focused || hovered) ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(rounding), 0,
                LayoutScale((focused || hovered) ? 2.2f : 1.0f));
  }

  const ImVec4 text_col = enabled ? ((primary && s_theme != NXTheme::Anniversary && (focused || hovered || s_theme != NXTheme::Light)) ? ImVec4(1, 1, 1, 1) : UIPrimaryTextColor) : UIDisabledColor;
  const float px = LayoutScale(font_size);
  ImFont* const font = SwitchFontForSize(font_size);
  if (centered)
  {
    const ImVec2 ts = font->CalcTextSizeA(px, FLT_MAX, 0.0f, text);
    const float tx = std::floor(a.x + std::max(LayoutScale(6), (b.x - a.x - ts.x) * 0.5f) + 0.5f);
    const float ty = std::floor(a.y + ((b.y - a.y) - ts.y) * 0.5f + 0.5f);
    dl->PushClipRect(a, b, true);
    dl->AddText(font, px, ImVec2(tx, ty), Ink(text_col), text);
    dl->PopClipRect();
  }
  else
  {
    Label(x + 14, y + (h - font_size) * 0.5f, w - 22, font_size, text, text_col);
  }
  return clicked;
}

void Symbol(ImDrawList* dl, int shape, float x, float y, float r, ImU32 col, float stroke)
{
  DrawSwitchSymbol(dl, shape, x, y, r, col, stroke);
}

void Stripes(ImDrawList* dl, float x, float top, float h)
{
  ImGuiFullscreen::DrawAnniversaryStripes(dl, Point(x, top), LayoutScale(h));
}

extern u32 s_trophy_game;
void OpenDashboardSearch();
void OpenTrophySourceMenu();
void OpenSettingsResetDialog();

void DrawChrome(bool can_enter_content)
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool anniversary = s_theme == NXTheme::Anniversary;
  DrawAtmosphere();

  dl->AddImage(s_app_icon_texture.get(), Point(22, 11), Point(66, 55));
  Label(75, 11, 175, 25, "DuckStation-NX", UIBackgroundTextColor);
  Label(76, 37, 175, 15, "PlayStation\xC2\xAE Emulator", UIDisabledColor);

  if (s_dashboard_page == DashboardPage::Settings)
  {
    dl->AddLine(Point(254, 18), Point(254, 48), Ink(UIBackgroundLineColor), LayoutScale(1.5f));
    Label(272, 20, 32, 24, ICON_FA_COG, UIDisabledColor);
    Label(306, 17, 220, 27, "Settings", UIBackgroundTextColor);
  }
  else if (s_dashboard_page == DashboardPage::Achievements)
  {
    dl->AddLine(Point(254, 18), Point(254, 48), Ink(UIBackgroundLineColor), LayoutScale(1.5f));
    Label(272, 20, 32, 24, ICON_FA_TROPHY, UIDisabledColor);
    Label(306, 17, 230, 27, "Achievements", UIBackgroundTextColor);
  }

  for (int i = 0; i < 4; i++)
    Symbol(dl, i, (anniversary ? 988.f : 1094.f) + 46 * i, 31, 11.5f, Ink(UIDisabledColor), 2.2f);
  if (anniversary)
    Stripes(dl, 1174, 0, 60);

  dl->PushClipRect(Point(0, 382), Point(206, 658), true);
  constexpr struct {
    float x_base;
    float sway_amp;
    float sway_freq;
    float y_start;
    float rise;
    float period;
    float phase;
    float radius;
    float peak_alpha;
  } lava[] = {
    {48.0f,  12.0f, 1.4f, 654.0f, 225.0f, 10.6f, 0.00f, 19.5f, 0.105f},
    {140.0f, 14.0f, 1.1f, 662.0f, 248.0f, 13.8f, 0.29f, 22.5f, 0.140f},
    {84.0f,  11.0f, 1.7f, 648.0f, 196.0f, 11.9f, 0.56f, 17.0f, 0.120f},
    {152.0f, 10.0f, 1.25f, 658.0f, 234.0f, 15.4f, 0.81f, 21.0f, 0.110f},
  };
  constexpr float static_coords[][2] = {{64, 492}, {132, 540}, {64, 594}, {136, 610}};
  const float t_now = static_cast<float>(ImGui::GetTime());
  for (int i = 0; i < 4; i++) {
    ImVec4 color = UIBackgroundTextColor;
    if (s_animate_symbols && !s_reduce_animations) {
      const float u = std::fmod(t_now / lava[i].period + lava[i].phase, 1.0f);
      const float ease = u * u * (3.0f - 2.0f * u);
      const float sx = lava[i].x_base + lava[i].sway_amp * std::sin(u * 6.2831853f * lava[i].sway_freq + i * 1.3f) +
                       3.5f * std::cos(t_now * 0.42f + i * 2.1f);
      const float sy = lava[i].y_start - lava[i].rise * ease;
      const float fade = std::pow(std::max(0.0f, std::sin(u * 3.14159265f)), 1.55f);
      const float rad = lava[i].radius * (0.91f + 0.09f * std::sin(u * 6.2831853f + i));
      color.w = lava[i].peak_alpha * fade;
      Symbol(dl, i, sx, sy, rad, Ink(color), 4.1f);
    } else {
      color.w = 0.09f;
      Symbol(dl, i, static_coords[i][0], static_coords[i][1], i == 2 ? 17.0f : 22.0f, Ink(color), 4.5f);
    }
  }
  dl->PopClipRect();
  if (anniversary) {
    ImVec4 watermark = UIDisabledColor;
    watermark.w = 0.65f;
    Label(34, 509, 54, 42, ICON_PF_PLAYSTATION, watermark);
    Label(88, 507, 75, 43, "30", watermark);
    Label(138, 530, 26, 18, "th", watermark);
    Label(36, 550, 140, 21, "Anniversary", watermark);
  }

  const int active_page = static_cast<int>(s_dashboard_page);
  if (s_focus_zone == FocusZone::Sidebar)
  {
    int target = active_page;
    if (NavDown())
    {
      target = std::min(active_page + 1, 4);
      s_nav_consumed = true;
    }
    else if (NavUp())
    {
      target = std::max(active_page - 1, 0);
      s_nav_consumed = true;
    }
    if (target != active_page)
      SelectDashboardPageFromSidebar(static_cast<DashboardPage>(target), true);
    else if ((NavRight() || (!ModalActive() && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
              ImGui::IsKeyPressed(ImGuiKey_Enter, false)))) && can_enter_content)
    {
      if (s_dashboard_page == DashboardPage::Home)
        EnterZone(FocusZone::HomeHero);
      else if (s_dashboard_page == DashboardPage::Settings)
        EnterZone(FocusZone::SettingsCats);
      else if (s_dashboard_page == DashboardPage::Achievements)
        EnterZone(FocusZone::TrophyList, true);
      else
        EnterZone(FocusZone::LibGrid, true);
    }
  }

  const float pill_target_y = 94.0f + active_page * 54.0f;
  if (s_sidebar_pill_y < 0.0f || s_reduce_animations)
    s_sidebar_pill_y = pill_target_y;
  else
    s_sidebar_pill_y += (pill_target_y - s_sidebar_pill_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);

  const ImVec2 pill_a = Point(14, s_sidebar_pill_y), pill_b = Point(200, s_sidebar_pill_y + 42);
  DrawActivePill(dl, pill_a, pill_b, 9.0f, s_focus_zone == FocusZone::Sidebar);

  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < 5; i++) {
    const float y = 94.f + i * 54.f;
    const float sidebar_width = 186.f;
    const bool active = i == active_page;
    ImGui::SetCursorScreenPos(Point(14, y));
    ImGui::PushID(i);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    const bool clicked = ImGui::Button("##nav", Point(sidebar_width, 42));
    ImGui::PopStyleColor(3);
    if (s_apply_zone_focus && s_focus_zone == FocusZone::Sidebar && active) {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
    const bool focus = (s_focus_zone == FocusZone::Sidebar && active) || hovered;
    ImGui::PopID();
    const ImVec2 a = Point(14, y), b = Point(14 + sidebar_width, y + 42);
    if (!active && hovered) {
      dl->AddRectFilled(a, b, Ink(UIPrimaryLightColor), LayoutScale(9));
      dl->AddRect(a, b, Ink(UITextHighlightColor), LayoutScale(9), 0, LayoutScale(2));
    }
    const ImVec4 text_color = (active && !anniversary && (s_focus_zone == FocusZone::Sidebar || s_theme != NXTheme::Light)) ? ImVec4(1, 1, 1, 1) : (active ? UIPrimaryTextColor : (focus ? UIBackgroundTextColor : UIDisabledColor));
    Label(32, y + 10, 28, 19.0f, page_icons[i], text_color);
    Label(68, y + 11, 124, 18.5f, page_names[i], text_color);
    if (clicked && !ModalActive()) {
      SelectDashboardPageFromSidebar(static_cast<DashboardPage>(i), true);
      if (can_enter_content) {
        if (s_dashboard_page == DashboardPage::Home) EnterZone(FocusZone::HomeHero);
        else if (s_dashboard_page == DashboardPage::Settings) EnterZone(FocusZone::SettingsCats);
        else if (s_dashboard_page == DashboardPage::Achievements) EnterZone(FocusZone::TrophyToolbar);
        else EnterZone(FocusZone::LibGrid, true);
      }
    }
  }
  ImGui::PopStyleColor();
}

void DrawDashboardFooter(bool home)
{
  if (ModalActive())
    return;
  auto* dl = ImGui::GetWindowDrawList();
  dl->AddLine(Point(0, 661), Point(1280, 661), Ink(UIBackgroundLineColor), LayoutScale(1.0f));
  DrawSwitchControllersBar(dl, 31.0f);
  if (s_theme == NXTheme::Anniversary)
    Stripes(dl, 1174, 662, 58);

  const bool library = s_dashboard_page == DashboardPage::Library;
  const bool recents = s_dashboard_page == DashboardPage::Recents;
  const bool achievements = s_dashboard_page == DashboardPage::Achievements;
  const bool settings = s_dashboard_page == DashboardPage::Settings;
  const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
  const char* confirm_key = swapped ? "B" : "A";
  const char* cancel_key = swapped ? "A" : "B";

  struct Hint { const char* key; const char* text; int action; };
  std::vector<Hint> hints;
  if (home)
    hints = {{"Y", "Search", 1}, {"+", "Options", 2}, {cancel_key, "Back", 3}, {confirm_key, "Confirm", 0}};
  else if (library || recents)
    hints = {{"Y", "Search", 1}, {"X", "View", 4}, {cancel_key, "Back", 3}, {confirm_key, "Confirm", 0}};
  else if (achievements)
    hints = {{"Y", "Source", 5}, {"+", "Options", 2}, {cancel_key, "Back", 3}, {confirm_key, "Confirm", 0}};
  else if (settings)
    hints = {{"Y", "Reset to Default", 6}, {"+", "Options", 2}, {cancel_key, "Back", 3}, {confirm_key, "Confirm", 0}};

  const float right_x = s_theme == NXTheme::Anniversary ? 1154.0f : 1252.0f;
  float total_w = -24.0f;
  for (const auto& h : hints)
    total_w += MeasureSwitchButtonHint(h.key, h.text);
  float hx = right_x - total_w;
  for (const auto& h : hints)
  {
    const float w = MeasureSwitchButtonHint(h.key, h.text);
    const ImVec2 ha = Point(hx - 6.0f, 667.0f), hb = Point(hx + w - 18.0f, 715.0f);
    if (h.action > 0 && !IsGamepadInputSource() && ImGui::IsMouseHoveringRect(ha, hb, false))
    {
      dl->AddRectFilled(ha, hb, Ink(UIPrimaryLightColor), LayoutScale(8));
      if (ImGui::IsMouseReleased(0))
      {
        switch (h.action)
        {
          case 1: OpenDashboardSearch(); break;
          case 2: OpenDashboardOptions(); break;
          case 3:
            if (achievements && s_trophy_game) { s_trophy_game = 0; EnterZone(FocusZone::TrophyList, true); }
            else if (settings && s_nx_card) CloseNXCard();
            else if (s_focus_zone != FocusZone::Sidebar) EnterZone(FocusZone::Sidebar);
            else if (home) { s_current_main_window = MainWindowType::Exit; QueueResetFocus(); }
            else DashboardPageTo(DashboardPage::Home);
            break;
          case 4: s_game_list_view = (s_game_list_view == GameListView::Grid) ? GameListView::List : GameListView::Grid; break;
          case 5: OpenTrophySourceMenu(); break;
          case 6: OpenSettingsResetDialog(); break;
        }
      }
    }
    hx += DrawSwitchButtonHint(dl, hx, 678.0f, h.key, h.text);
  }
}

void OpenDashboardSearch()
{
  SwkbdConfig keyboard{};
  if (R_FAILED(swkbdCreate(&keyboard, 0))) { ShowToast("Search", "Keyboard unavailable."); return; }
  swkbdConfigMakePresetDefault(&keyboard);
  swkbdConfigSetHeaderText(&keyboard, "Search Library");
  swkbdConfigSetGuideText(&keyboard, "Enter a title or serial. Clear the field to show all games.");
  swkbdConfigSetInitialText(&keyboard, s_search.c_str());
  swkbdConfigSetStringLenMax(&keyboard, 95);
  char value[384]{};
  const Result result = swkbdShow(&keyboard, value, sizeof(value));
  swkbdClose(&keyboard);
  SwitchInputSource::RequestInputReset();
  if (R_SUCCEEDED(result)) {
    s_search = value;
    DashboardPageTo(DashboardPage::Library);
  }
}

void ManageCollections(const GameList::Entry* entry)
{
  auto names = Host::GetBaseStringListSetting("GameList", "NXCollections");
  const std::string path = entry ? entry->path : "";
  ImGuiFullscreen::ChoiceDialogOptions choices;
  choices.emplace_back(path.empty() ? "All collections" : "New collection", false);
  for (const auto& name : names) choices.emplace_back(name, false);
  OpenChoiceDialog("Collections", false, std::move(choices), [names = std::move(names), path](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i < 0) return;
    std::string name = i > 0 ? names.at(i - 1) : "";
    if (path.empty()) {
      s_collection = name;
      s_collection_paths = Host::GetBaseStringListSetting("NXCollections", name.c_str());
    } else {
      if (name.empty()) {
        SwkbdConfig k{};
        if (R_FAILED(swkbdCreate(&k, 0))) return;
        swkbdConfigMakePresetDefault(&k);
        swkbdConfigSetHeaderText(&k, "Collection name");
        swkbdConfigSetStringLenMax(&k, 48);
        char value[196]{};
        auto result = swkbdShow(&k, value, sizeof(value));
        swkbdClose(&k);
        SwitchInputSource::RequestInputReset();
        if (R_FAILED(result) || !value[0]) return;
        name = value;
        if (name.find_first_of("[]=;#\r\n") != std::string::npos) { ShowToast("Collection name", "Choose a name without INI punctuation."); return; }
        Host::AddValueToBaseStringListSetting("GameList", "NXCollections", name.c_str());
      }
      auto paths = Host::GetBaseStringListSetting("NXCollections", name.c_str());
      ToggleMembership("NXCollections", name.c_str(), path, paths);
      if (s_collection == name) s_collection_paths = paths;
      ShowToast(name, InList(paths, path) ? "Game added" : "Game removed");
    }
    s_index_dirty = true;
  });
}

void OpenDashboardSort();
void OpenDashboardFilter(bool include_sort = false)
{
  ImGuiFullscreen::ChoiceDialogOptions choices;
  for (int i = 0; i < static_cast<int>(std::size(filter_names)); i++) choices.emplace_back(filter_names[i], s_filter == i);
  choices.emplace_back("Collections...", false);
  if (include_sort) choices.emplace_back("Sort games...", false);
  OpenAnchoredChoiceDialog("Filter", ImRect(Point(590, 120), Point(724, 154)), false, std::move(choices), [](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i < 0) return;
    if (i == static_cast<s32>(std::size(filter_names))) { ManageCollections(nullptr); return; }
    if (i == static_cast<s32>(std::size(filter_names)) + 1) { OpenDashboardSort(); return; }
    s_filter = i;
    s_collection.clear();
    s_index_dirty = true;
  });
}

void OpenDashboardSort()
{
  const int sort = Host::GetBaseIntSettingValue("Main", "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT);
  const bool reverse = Host::GetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", false);
  ImGuiFullscreen::ChoiceDialogOptions choices;
  for (int i = 0; i < 8; i++) choices.emplace_back(sort_names[i], sort == i);
  choices.emplace_back("Reverse order", reverse);
  OpenAnchoredChoiceDialog("Sort", ImRect(Point(384, 120), Point(532, 154)), false, std::move(choices), [reverse](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i < 0) return;
    if (i == 8) Host::SetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", !reverse);
    else Host::SetBaseIntSettingValue("Main", "FullscreenUIGameSort", i);
    SetSettingsChanged(nullptr);
    s_index_dirty = true;
  });
}

void DrawCover(const GameList::Entry* e, ImVec2 a, ImVec2 b, float rounding = 8.0f)
{
  GPUTexture* tex = GetGameListCover(e);
  auto* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(a, b, Ink(UIPrimaryDarkColor), LayoutScale(rounding));
  if (tex) {
    const ImRect fit = CenterImage(ImRect(a, b), ImVec2(tex->GetWidth(), tex->GetHeight()));
    dl->AddImageRounded(tex, fit.Min, fit.Max, {0, 0}, {1, 1}, IM_COL32_WHITE, LayoutScale(rounding));
  }
  dl->AddRect(a, b, Ink(UIPrimaryLineColor), LayoutScale(rounding));
}

std::string Metadata(const GameList::Entry& e)
{
  std::string result = e.genre;
  auto append = [&result](const std::string& value) {
    if (value.empty()) return;
    if (!result.empty()) result += "  |  ";
    result += value;
  };
  if (e.release_date) append(fmt::format("{:%Y}", fmt::gmtime(static_cast<std::time_t>(e.release_date))));
  append(e.publisher.empty() ? e.developer : e.publisher);
  return result;
}

void ResumeEntry(const GameList::Entry& e)
{
  if (Achievements::IsHardcoreModeActive()) { ShowToast("Resume", "Hardcore mode is active."); return; }
  auto path = System::GetGameSaveStateFileName(e.serial, -1);
  if (e.serial.empty() || !FileSystem::FileExists(path.c_str())) { ShowToast("Resume", "No resume state for this game."); return; }
  DoStartPath(e.path, std::move(path));
}

bool CanResume(const GameList::Entry& entry)
{
  if (entry.serial.empty() || Achievements::IsHardcoreModeActive())
    return false;
  auto [it, inserted] = s_resume_available.try_emplace(entry.serial, false);
  if (inserted)
    it->second = FileSystem::FileExists(System::GetGameSaveStateFileName(entry.serial, -1).c_str());
  return it->second;
}

void DrawRegionBadge(ImDrawList* dl, float x, float y, const char* text, float* out_width = nullptr)
{
  ImFont* const font = g_medium_font ? g_medium_font : g_large_font;
  const float fsize = LayoutScale(14.5f);
  const ImVec2 ts = font->CalcTextSizeA(fsize, FLT_MAX, 0.0f, text);
  const float pad_x = LayoutScale(8.0f);
  const float bw = ts.x + pad_x * 2.0f;
  const float bh = LayoutScale(23.0f);
  const ImVec2 a = SnapPoint(x, y);
  const ImVec2 b(std::floor(a.x + bw + 0.5f), std::floor(a.y + bh + 0.5f));
  dl->AddRectFilled(a, b, Ink(UIPrimaryDarkColor), LayoutScale(5));
  dl->AddRect(a, b, Ink(UIPrimaryLineColor), LayoutScale(5));
  dl->AddText(font, fsize, ImVec2(std::floor(a.x + pad_x + 0.5f), std::floor(a.y + (bh - ts.y) * 0.5f + 0.5f)),
              Ink(UIPrimaryTextColor), text);
  if (out_width)
    *out_width = (b.x - a.x) / LayoutScale(1.0f);
}

void DrawGameStatusRow(float x, float y, const GameList::Entry& entry, bool compact = false)
{
  auto* dl = ImGui::GetWindowDrawList();
  const auto seconds = std::max<std::time_t>(0, entry.total_played_time);
  const std::string time_str = fmt::format(ICON_FA_CLOCK "  {:02}:{:02}:{:02}",
                                           seconds / 3600, seconds / 60 % 60, seconds % 60);
  Label(x, y + 2, 74, compact ? 15.0f : 16.0f, ICON_FA_COMPACT_DISC "  PS1", UIPrimaryTextColor);
  float rw = 0.0f;
  DrawRegionBadge(dl, x + (compact ? 66.0f : 78.0f), y, Settings::GetDiscRegionName(entry.region), &rw);
  Label(x + (compact ? 78.0f : 96.0f) + rw, y + 2, 140, compact ? 15.0f : 16.0f, time_str.c_str(), UIPrimaryTextColor);
}

void DrawFeaturedBackdrop(const GameList::Entry& entry)
{
  if (s_featured_read.valid() && s_featured_read.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
  {
    const auto info = s_featured_read.get();
    if (info && entry.path == s_featured_path && info->serial == s_featured_serial && !info->screenshot_data.empty())
      s_featured_texture = g_gpu_device->FetchTexture(info->screenshot_width, info->screenshot_height, 1, 1, 1,
        GPUTexture::Type::Texture, GPUTexture::Format::RGBA8, info->screenshot_data.data(), sizeof(u32) * info->screenshot_width);
  }
  if (entry.path != s_featured_path && !s_featured_read.valid())
  {
    s_featured_texture.reset();
    s_featured_path = entry.path;
    s_featured_serial = entry.serial;
    if (!entry.serial.empty() && FileSystem::FileExists(System::GetGameSaveStateFileName(entry.serial, -1).c_str()))
    {
      s_featured_read = std::async(std::launch::async, [path = System::GetGameSaveStateFileName(entry.serial, -1)] {
        return System::GetExtendedSaveStateInfo(path.c_str());
      });
    }
  }
  GPUTexture* image = (s_featured_path == entry.path) ? s_featured_texture.get() : nullptr;
  if (!image)
  {
    image = GetGameListCover(&entry);
    if (!image || s_cover_image_map[entry.path].empty())
      return;
  }
  const ImVec2 a = Point(750, 75), b = Point(1253, 311);
  const float ratio = ((b.x - a.x) / (b.y - a.y)) * image->GetHeight() / image->GetWidth();
  const ImVec2 uv(std::min(1.0f, ratio), std::min(1.0f, 1.0f / ratio));
  const ImVec2 center(0.5f, 0.5f);
  auto* dl = ImGui::GetWindowDrawList();
  dl->AddImageRounded(image, a, b, center - uv * 0.5f, center + uv * 0.5f, IM_COL32_WHITE, LayoutScale(11));
  ImVec4 mid = UIPrimaryColor;
  mid.w = 0.84f;
  ImVec4 end = UIPrimaryColor;
  end.w = 0.24f;
  dl->AddRectFilledMultiColor(a, Point(960, 311), Ink(UIPrimaryColor), Ink(mid), Ink(mid), Ink(UIPrimaryColor));
  dl->AddRectFilledMultiColor(Point(960, 75), b, Ink(mid), Ink(end), Ink(end), Ink(mid));
  // Subtle top-to-bottom scrim for title legibility across bright cover art
  ImVec4 top_scrim = UIPrimaryColor;
  top_scrim.w = 0.52f;
  ImVec4 clear_scrim = UIPrimaryColor;
  clear_scrim.w = 0.0f;
  dl->AddRectFilledMultiColor(Point(750, 75), Point(1253, 185), Ink(top_scrim), Ink(top_scrim), Ink(clear_scrim), Ink(clear_scrim));
}

void DrawShelf(const char* id, const std::vector<const GameList::Entry*>& entries, float y, const char* empty,
               FocusZone zone, int& zone_idx)
{
  ImGui::GetWindowDrawList()->AddRectFilled(Point(224, y + 3), Point(229, y + 21), Ink(UISecondaryStrongColor), LayoutScale(2));
  Label(238, y, 900, 21, id, UIBackgroundTextColor);
  if (entries.empty()) { Label(238, y + 52, 940, 17, empty, UIDisabledColor); return; }

  const int n = static_cast<int>(entries.size());
  zone_idx = std::clamp(zone_idx, 0, n - 1);

  ImGui::SetCursorScreenPos(Point(224, y + 30));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::BeginChild(id, Point(1034, 130), 0, ImGuiWindowFlags_HorizontalScrollbar);
  const float stride = LayoutScale(171);
  if (s_scroll_to_zone_item && s_focus_zone == zone)
  {
    const float item_l = zone_idx * stride;
    const float item_r = item_l + LayoutScale(157);
    const float sx = ImGui::GetScrollX();
    const float ww = ImGui::GetWindowWidth();
    if (item_l < sx)
      ImGui::SetScrollX(std::max(0.0f, item_l - LayoutScale(6)));
    else if (item_r > sx + ww)
      ImGui::SetScrollX(std::min(ImGui::GetScrollMaxX(), item_r - ww + LayoutScale(6)));
    s_scroll_to_zone_item = false;
  }

  const size_t first = static_cast<size_t>(std::max(0.f, ImGui::GetScrollX() / stride - 2));
  const size_t end = std::min(entries.size(), static_cast<size_t>((ImGui::GetScrollX() + ImGui::GetWindowWidth()) / stride) + 2);
  for (size_t i = first; i < end; i++) {
    const float offset = i * stride;
    ImGui::SetCursorPos({offset, LayoutScale(3)});
    const auto* e = entries[i];
    ImGui::PushID(e->path.c_str());
    const ImVec2 p = ImGui::GetCursorScreenPos(), size = Point(157, 116);
    const bool clicked = ImGui::Button("##game", size);
    if (s_apply_zone_focus && s_focus_zone == zone && static_cast<int>(i) == zone_idx) {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    DrawCover(e, p, p + size, 8.0f);
    const bool sel = (s_focus_zone == zone && static_cast<int>(i) == zone_idx) ||
                     ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
    if (sel)
      ImGui::GetWindowDrawList()->AddRect(p, p + size, Ink(UITextHighlightColor), LayoutScale(8), 0, LayoutScale(2.8f));
    if (clicked) {
      s_focus_zone = zone;
      zone_idx = static_cast<int>(i);
      s_selected_path = e->path;
      DashboardPageTo(DashboardPage::Library);
      EnterZone(FocusZone::LibGrid, true);
      s_search.clear(); s_filter = 0; s_collection.clear();
    }
    ImGui::PopID();
  }
  ImGui::SetCursorPosX(std::max(0.f, entries.size() * stride - LayoutScale(10)));
  ImGui::Dummy({1, 1});
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

void DrawDashboardHome()
{
  const bool has_recent = !s_recent.empty();
  const bool can_resume = has_recent && CanResume(*s_recent.front());
  if (has_recent)
    s_home_hero_idx = std::clamp(s_home_hero_idx, can_resume ? 0 : 1, 1);
  else
    s_home_hero_idx = std::clamp(s_home_hero_idx, 0, 1);

  if (s_focus_zone == FocusZone::HomeHero)
  {
    const int min_idx = (has_recent && !can_resume) ? 1 : 0;
    if (NavLeft())
    {
      if (s_home_hero_idx > min_idx) { s_home_hero_idx--; s_apply_zone_focus = true; }
      else EnterZone(FocusZone::Sidebar);
    }
    else if (NavRight())
    {
      if (s_home_hero_idx < 1) { s_home_hero_idx++; s_apply_zone_focus = true; }
    }
    else if (NavDown())
    {
      if (!s_recent.empty()) EnterZone(FocusZone::HomeRecent, true);
      else if (!s_starred.empty()) EnterZone(FocusZone::HomeFavorites, true);
    }
  }
  else if (s_focus_zone == FocusZone::HomeRecent)
  {
    if (s_recent.empty())
      EnterZone(FocusZone::HomeHero);
    else if (NavLeft())
    {
      if (s_home_recent_idx > 0) { s_home_recent_idx--; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
      else EnterZone(FocusZone::Sidebar);
    }
    else if (NavRight())
    {
      if (s_home_recent_idx + 1 < static_cast<int>(s_recent.size())) { s_home_recent_idx++; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    }
    else if (NavUp())
      EnterZone(FocusZone::HomeHero);
    else if (NavDown() && !s_starred.empty())
      EnterZone(FocusZone::HomeFavorites, true);
  }
  else if (s_focus_zone == FocusZone::HomeFavorites)
  {
    if (s_starred.empty())
      EnterZone(!s_recent.empty() ? FocusZone::HomeRecent : FocusZone::HomeHero, true);
    else if (NavLeft())
    {
      if (s_home_fav_idx > 0) { s_home_fav_idx--; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
      else EnterZone(FocusZone::Sidebar);
    }
    else if (NavRight())
    {
      if (s_home_fav_idx + 1 < static_cast<int>(s_starred.size())) { s_home_fav_idx++; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    }
    else if (NavUp())
      EnterZone(!s_recent.empty() ? FocusZone::HomeRecent : FocusZone::HomeHero, true);
  }

  Panel(224, 74, 1030, 238, 12.0f);
  if (has_recent) {
    auto& e = *s_recent.front();
    DrawFeaturedBackdrop(e);
    DrawCover(&e, Point(246, 94), Point(442, 290), 8.0f);
    Label(468, 102, 740, 32, CleanDisplayTitle(e.title).c_str(), UIPrimaryTextColor);
    Label(468, 145, 740, 16, Metadata(e).c_str(), UIDisabledColor);
    if (Control("resume", ICON_FA_PLAY "   Resume", 468, 190, 162, 42, can_resume, can_resume, true, 17.0f, 8.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 0))
    {
      s_focus_zone = FocusZone::HomeHero; s_home_hero_idx = 0;
      ResumeEntry(e);
    }
    if (Control("play", ICON_FA_PLAY "   Play", 646, 190, 162, 42, !can_resume, true, true, 17.0f, 8.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 1))
    {
      s_focus_zone = FocusZone::HomeHero; s_home_hero_idx = 1;
      DoStartPath(e.path);
    }
    ImGui::GetWindowDrawList()->AddLine(Point(468, 248), Point(808, 248), Ink(UIPrimaryLineColor));
    DrawGameStatusRow(468, 262, e, false);
  } else {
    Label(256, 108, 940, 31, "Welcome to DuckStation-NX", UIPrimaryTextColor);
    Label(257, 158, 922, 19, "Your most recently played game will appear here.", UIDisabledColor);
    if (Control("library", "Open Library", 256, 218, 186, 44, true, true, true, 17.0f, 8.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 0))
      DashboardPageTo(DashboardPage::Library);
    if (Control("add", "Library Settings", 458, 218, 196, 44, false, true, true, 17.0f, 8.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 1))
      OpenLibrarySetup();
  }
  DrawShelf("Recently Played", s_recent, 332, "Play a game to start your history.", FocusZone::HomeRecent, s_home_recent_idx);
  DrawShelf("Favorites", s_starred, 502, "Choose Add to Favorites in the library.", FocusZone::HomeFavorites, s_home_fav_idx);
}

int NextInspectorIdx(int cur, int dir, bool can_resume, bool has_serial)
{
  const auto valid = [can_resume, has_serial](int i) {
    return i == 0 || (i == 1 && can_resume) || (i == 2 && has_serial) || i == 3 || i == 4 || i == 5;
  };
  for (int i = cur + dir; i >= 0 && i <= 5; i += dir)
  {
    if (valid(i))
      return i;
  }
  return cur;
}

void DrawGameDetails(const GameList::Entry& e)
{
  const bool can_resume = CanResume(e);
  const bool has_serial = !e.serial.empty();
  if ((s_lib_inspector_idx == 1 && !can_resume) || (s_lib_inspector_idx == 2 && !has_serial))
    s_lib_inspector_idx = NextInspectorIdx(s_lib_inspector_idx, -1, can_resume, has_serial);
  s_lib_inspector_idx = std::clamp(s_lib_inspector_idx, 0, 5);

  if (s_focus_zone == FocusZone::LibInspector)
  {
    if (NavUp())
    {
      const int prev = NextInspectorIdx(s_lib_inspector_idx, -1, can_resume, has_serial);
      if (prev != s_lib_inspector_idx) { s_lib_inspector_idx = prev; s_apply_zone_focus = true; }
      else EnterZone(FocusZone::LibToolbar);
    }
    else if (NavDown())
    {
      const int nxt = NextInspectorIdx(s_lib_inspector_idx, +1, can_resume, has_serial);
      if (nxt != s_lib_inspector_idx) { s_lib_inspector_idx = nxt; s_apply_zone_focus = true; }
    }
    else if (NavLeft())
    {
      EnterZone(FocusZone::LibGrid, true);
    }
  }

  const auto insp_focus = [](int idx) {
    return s_apply_zone_focus && s_focus_zone == FocusZone::LibInspector && s_lib_inspector_idx == idx;
  };

  if (s_inspector_prev_path != e.path)
  {
    s_inspector_prev_path = e.path;
    s_inspector_fade = s_reduce_animations ? 1.0f : 0.30f;
  }
  const std::string clean_title = CleanDisplayTitle(e.title);
  DrawCover(&e, Point(1036, 82), Point(1206, 250), 8.0f);
  Label(1004, 260, 234, clean_title.size() > 30 ? 17.5f : 20.0f, clean_title.c_str(), UIPrimaryTextColor, true);
  Label(1004, 306, 234, 13.5f, Metadata(e).c_str(), UIDisabledColor, true);
  DrawGameStatusRow(1004, 340, e, true);
  ImGui::GetWindowDrawList()->AddLine(Point(1004, 370), Point(1238, 370), Ink(UIPrimaryLineColor));
  if (s_inspector_fade < 1.0f)
  {
    s_inspector_fade = s_reduce_animations ? 1.0f : std::min(1.0f, s_inspector_fade + ImGui::GetIO().DeltaTime * 8.5f);
    ImVec4 iv = UIPrimaryColor;
    iv.w = (1.0f - s_inspector_fade) * 0.65f;
    ImGui::GetWindowDrawList()->AddRectFilled(Point(994, 76), Point(1248, 366), Ink(iv), LayoutScale(10));
  }
  if (Control("play", ICON_FA_PLAY "    Play", 1004, 380, 234, 35, true, true, false, 15.5f, 8.0f, insp_focus(0)))
  {
    s_focus_zone = FocusZone::LibInspector; s_lib_inspector_idx = 0;
    DoStartPath(e.path);
  }
  if (Control("resume", ICON_FA_PLAY "    Resume", 1004, 421, 234, 35, false, can_resume, false, 15.5f, 8.0f, insp_focus(1)))
  {
    s_focus_zone = FocusZone::LibInspector; s_lib_inspector_idx = 1;
    ResumeEntry(e);
  }
  if (Control("settings", ICON_FA_COG "    Game Settings", 1004, 462, 234, 35, false, has_serial, false, 15.5f, 8.0f, insp_focus(2)))
  {
    s_focus_zone = FocusZone::LibInspector; s_lib_inspector_idx = 2;
    SwitchToGameSettings(&e);
  }
  if (Control("favorite", InList(s_favorites, e.path) ? ICON_FA_STAR "    Remove Favorite" : ICON_FA_STAR "    Add to Favorites",
              1004, 503, 234, 35, false, true, false, 15.5f, 8.0f, insp_focus(3)))
  {
    s_focus_zone = FocusZone::LibInspector; s_lib_inspector_idx = 3;
    ToggleMembership("GameList", "NXFavorites", e.path, s_favorites);
  }
  if (Control("artwork", ICON_FA_IMAGE "    Manage Artwork", 1004, 544, 234, 35, false, true, false, 15.5f, 8.0f, insp_focus(4)))
  {
    s_focus_zone = FocusZone::LibInspector; s_lib_inspector_idx = 4;
    OpenNXArtworkModal(e);
  }
  if (Control("shortcut", ICON_FA_HOME "    HOME Shortcut", 1004, 585, 234, 35, false, true, false, 15.5f, 8.0f, insp_focus(5)))
  {
    s_focus_zone = FocusZone::LibInspector; s_lib_inspector_idx = 5;
    OpenNXForwarderModal(e.path, e.serial, clean_title, GameList::GetCoverImagePathForEntry(&e));
  }
}

void DrawDashboardLibrary(bool recents)
{
  const auto& entries = recents ? s_recent : s_visible;
  const bool grid = s_game_list_view == GameListView::Grid;
  const int cols = grid ? 5 : 1;
  const int n = static_cast<int>(entries.size());
  const int max_tb = recents ? 2 : 4;

  // Synchronize s_lib_grid_idx with s_selected_path
  if (n > 0)
  {
    auto it = std::find_if(entries.begin(), entries.end(), [](const auto* e) { return e->path == s_selected_path; });
    if (it != entries.end())
      s_lib_grid_idx = static_cast<int>(it - entries.begin());
    else
    {
      s_lib_grid_idx = std::clamp(s_lib_grid_idx, 0, n - 1);
      s_selected_path = entries[s_lib_grid_idx]->path;
    }
  }
  else
  {
    s_lib_grid_idx = std::clamp(s_lib_grid_idx, 0, recents ? 0 : 1);
  }

  const auto* selected_entry = (!entries.empty()) ? GameList::GetEntryForPath(s_selected_path.c_str()) : nullptr;

  if (s_focus_zone == FocusZone::LibToolbar)
  {
    s_lib_toolbar_idx = std::clamp(s_lib_toolbar_idx, 0, max_tb);
    if (NavLeft())
    {
      if (s_lib_toolbar_idx > 0) { s_lib_toolbar_idx--; s_apply_zone_focus = true; }
      else EnterZone(FocusZone::Sidebar);
    }
    else if (NavRight())
    {
      if (s_lib_toolbar_idx < max_tb) { s_lib_toolbar_idx++; s_apply_zone_focus = true; }
      else if (selected_entry) { s_lib_inspector_idx = 0; EnterZone(FocusZone::LibInspector); }
    }
    else if (NavDown())
    {
      EnterZone(FocusZone::LibGrid, true);
    }
  }
  else if (s_focus_zone == FocusZone::LibGrid)
  {
    if (entries.empty())
    {
      if (NavLeft())
      {
        if (s_lib_grid_idx > 0) { s_lib_grid_idx--; s_apply_zone_focus = true; }
        else EnterZone(FocusZone::Sidebar);
      }
      else if (NavRight() && !recents && s_lib_grid_idx == 0)
      {
        s_lib_grid_idx = 1; s_apply_zone_focus = true;
      }
      else if (NavUp())
      {
        EnterZone(FocusZone::LibToolbar);
      }
    }
    else
    {
      if (NavUp())
      {
        if (s_lib_grid_idx >= cols)
        {
          s_lib_grid_idx -= cols;
          s_selected_path = entries[s_lib_grid_idx]->path;
          s_scroll_to_zone_item = true;
          s_apply_zone_focus = true;
        }
        else
        {
          EnterZone(FocusZone::LibToolbar);
        }
      }
      else if (NavDown())
      {
        if (s_lib_grid_idx + cols < n)
        {
          s_lib_grid_idx += cols;
          s_selected_path = entries[s_lib_grid_idx]->path;
          s_scroll_to_zone_item = true;
          s_apply_zone_focus = true;
        }
        else if (cols > 1 && (s_lib_grid_idx / cols) < ((n - 1) / cols))
        {
          s_lib_grid_idx = n - 1;
          s_selected_path = entries[s_lib_grid_idx]->path;
          s_scroll_to_zone_item = true;
          s_apply_zone_focus = true;
        }
      }
      else if (NavLeft())
      {
        if (cols > 1 && (s_lib_grid_idx % cols) > 0)
        {
          s_lib_grid_idx--;
          s_selected_path = entries[s_lib_grid_idx]->path;
          s_scroll_to_zone_item = true;
          s_apply_zone_focus = true;
        }
        else
        {
          EnterZone(FocusZone::Sidebar);
        }
      }
      else if (NavRight())
      {
        if (cols == 1 || (s_lib_grid_idx % cols) == (cols - 1) || (s_lib_grid_idx + 1 >= n))
        {
          if (selected_entry)
          {
            s_lib_inspector_idx = 0;
            EnterZone(FocusZone::LibInspector);
          }
        }
        else
        {
          s_lib_grid_idx++;
          s_selected_path = entries[s_lib_grid_idx]->path;
          s_scroll_to_zone_item = true;
          s_apply_zone_focus = true;
        }
      }
    }
  }

  Panel(214, 68, 760, 582, 12.0f);
  Panel(986, 68, 270, 582, 12.0f);
  Label(232, 81, 520, 26, recents ? "Recents" : "Library", UIPrimaryTextColor);

  const auto tb_focus = [](int idx) {
    return s_apply_zone_focus && s_focus_zone == FocusZone::LibToolbar && s_lib_toolbar_idx == idx;
  };
  ImGui::GetWindowDrawList()->AddRectFilled(Point(232, 120), Point(318, 154), Ink(UIPrimaryDarkColor), LayoutScale(7));
  ImGui::GetWindowDrawList()->AddRect(Point(232, 120), Point(318, 154), Ink(UIPrimaryLineColor), LayoutScale(7));
  if (Control("grid", ICON_FA_BORDER_ALL, 233, 121, 42, 32, grid, true, true, 16.0f, 6.0f, tb_focus(0)))
  { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 0; s_game_list_view = GameListView::Grid; }
  if (Control("list", ICON_FA_LIST, 275, 121, 42, 32, !grid, true, true, 16.0f, 6.0f, tb_focus(1)))
  { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 1; s_game_list_view = GameListView::List; }
  ImGui::GetWindowDrawList()->AddLine(Point(330, 124), Point(330, 150), Ink(UIPrimaryLineColor));

  if (!recents) {
    const int sort = std::clamp(Host::GetBaseIntSettingValue("Main", "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT), 0, 7);
    const bool reversed = Host::GetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", false);
    Label(342, 128, 44, 16, "Sort:", UIDisabledColor);
    const char* sort_name = sort == 2 ? (reversed ? "Title (Z - A)" : "Title (A - Z)") : sort_names[sort];
    if (Control("sort", sort_name, 384, 120, 148, 34, false, true, false, 15.0f, 7.0f, tb_focus(2)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 2; OpenDashboardSort(); }
    Label(512, 128, 16, 14, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    Label(544, 128, 46, 16, "Filter:", UIDisabledColor);
    if (Control("filter", s_collection.empty() ? filter_names[s_filter] : s_collection.c_str(),
                590, 120, 134, 34, false, true, false, 15.0f, 7.0f, tb_focus(3)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 3; OpenDashboardFilter(); }
    Label(704, 128, 16, 14, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    if (Control("search", s_search.empty() ? ICON_FA_SEARCH "  Search Library..." : s_search.c_str(),
                736, 120, 222, 34, false, true, false, 15.0f, 7.0f, tb_focus(4)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 4; OpenDashboardSearch(); }
  } else {
    Label(344, 128, 340, 16, fmt::format("{} recently played", s_recent.size()).c_str(), UIDisabledColor);
    if (Control("filter_recents", ICON_FA_SEARCH "  Open in Library", 736, 120, 222, 34, false, true, true, 15.0f, 7.0f, tb_focus(2)))
      DashboardPageTo(DashboardPage::Library);
  }

  if (entries.empty()) {
    Label(236, 215, 710, 22, recents ? "No recently played games" : "No games to display", UIPrimaryTextColor);
    if (Control("manage", "Library Settings", 236, 268, 195, 40, true, true, true, 17.0f, 8.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && s_lib_grid_idx == 0))
      OpenLibrarySetup();
    if (!recents && Control("reset", "Clear search and filters", 446, 268, 247, 40, false, true, true, 17.0f, 8.0f,
                            s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && s_lib_grid_idx == 1)) {
      s_search.clear(); s_filter = 0; s_collection.clear(); s_index_dirty = true;
    }
    return;
  }

  ImGui::SetCursorScreenPos(Point(230, 170));
  ImGui::BeginChild(recents ? "recent-games" : "library-games", Point(730, 466), 0, 0);
  const float gap = LayoutScale(12);
  const float width = grid ? (ImGui::GetContentRegionAvail().x - gap * (cols - 1)) / cols : ImGui::GetContentRegionAvail().x;
  const float h = LayoutScale(grid ? 151 : 56);
  const float row_height = h + ImGui::GetStyle().ItemSpacing.y;
  if (s_scroll_to_zone_item && s_focus_zone == FocusZone::LibGrid)
  {
    const int target_row = s_lib_grid_idx / cols;
    const float item_top = target_row * row_height;
    const float item_bot = item_top + h;
    const float sy = ImGui::GetScrollY();
    const float wh = ImGui::GetWindowHeight();
    if (item_top < sy)
      ImGui::SetScrollY(std::max(0.0f, item_top - LayoutScale(4)));
    else if (item_bot > sy + wh)
      ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), item_bot - wh + LayoutScale(4)));
    s_scroll_to_zone_item = false;
  }

  ImGuiListClipper clip;
  clip.Begin(static_cast<int>((entries.size() + cols - 1) / cols), row_height);
  while (clip.Step()) {
    for (int row = clip.DisplayStart; row < clip.DisplayEnd; row++) {
      for (int c = 0; c < cols; c++) {
        const size_t index = static_cast<size_t>(row) * cols + c;
        if (index >= entries.size()) break;
        if (c) ImGui::SameLine(0, gap);
        const auto* e = entries[index];
        const bool was_selected = (e->path == s_selected_path);
        ImGui::PushID(e->path.c_str());
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Button("##game", {width, h});
        if (s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && static_cast<int>(index) == s_lib_grid_idx)
        {
          FocusDashboardItem();
          s_apply_zone_focus = false;
        }
        if (clicked)
        {
          s_selected_path = e->path;
          s_lib_grid_idx = static_cast<int>(index);
        }
        auto* dl = ImGui::GetWindowDrawList();
        const bool selected = e->path == s_selected_path;
        const bool focused_card = (s_focus_zone == FocusZone::LibGrid && selected) ||
                                  (!IsGamepadInputSource() && ImGui::IsItemHovered());
        const std::string card_title = CleanDisplayTitle(e->title);
        if (grid) {
          dl->AddRectFilled(p, p + ImVec2(width, h), Ink(UIPrimaryColor));
          const ImVec2 art(width, LayoutScale(112));
          DrawCover(e, p, p + art, 8.0f);
          if (focused_card)
            dl->AddRect(p, p + art, Ink(UITextHighlightColor), LayoutScale(8), 0, LayoutScale(3.0f));
          else if (selected)
            dl->AddRect(p, p + art, Ink(ImGuiFullscreen::ModAlpha(UISecondaryStrongColor, 0.55f)), LayoutScale(8), 0,
                        LayoutScale(1.8f));
          const float fsize = LayoutScale(14.5f);
          const float tw = g_medium_font->CalcTextSizeA(fsize, width, 0.0f, card_title.c_str()).x;
          ImVec2 title_pos(std::floor(p.x + std::max(0.0f, (width - tw) * 0.5f) + 0.5f),
                           std::floor(p.y + LayoutScale(116) + 0.5f));
          const float max_title_h = std::floor(fsize * 2.0f - LayoutScale(1.0f));
          dl->PushClipRect(ImVec2(p.x, title_pos.y - LayoutScale(1.0f)),
                           ImVec2(p.x + width, title_pos.y + max_title_h), true);
          dl->AddText(g_medium_font, fsize, title_pos, Ink(selected ? UIPrimaryTextColor : UIDisabledColor),
                      card_title.c_str(), nullptr, width);
          dl->PopClipRect();
        } else {
          dl->AddRectFilled(p, p + ImVec2(width, h), Ink(selected ? UIPrimaryLightColor : UIPrimaryDarkColor), LayoutScale(8));
          dl->AddRect(p, p + ImVec2(width, h), Ink(focused_card ? UITextHighlightColor : (selected ? UISecondaryStrongColor : UIPrimaryLineColor)),
                      LayoutScale(8), 0, LayoutScale(focused_card ? 2.4f : 1.0f));
          DrawCover(e, p + Point(6, 5), p + Point(52, 51), 6.0f);
          dl->PushClipRect(p + Point(64, 4), p + ImVec2(width - LayoutScale(150), h - LayoutScale(4)), true);
          dl->AddText(g_medium_font, LayoutScale(17.5f),
                      ImVec2(std::floor(p.x + LayoutScale(64) + 0.5f), std::floor(p.y + LayoutScale(8) + 0.5f)),
                      Ink(UIPrimaryTextColor), card_title.c_str());
          dl->AddText(g_medium_font, LayoutScale(14.0f),
                      ImVec2(std::floor(p.x + LayoutScale(64) + 0.5f), std::floor(p.y + LayoutScale(31) + 0.5f)),
                      Ink(UIDisabledColor), Metadata(*e).c_str());
          dl->PopClipRect();
          const auto seconds = std::max<std::time_t>(0, e->total_played_time);
          const std::string played = fmt::format("{:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60);
          const ImVec2 ps = g_medium_font->CalcTextSizeA(LayoutScale(15.0f), FLT_MAX, 0.0f, played.c_str());
          dl->AddText(g_medium_font, LayoutScale(15.0f),
                      ImVec2(std::floor(p.x + width - ps.x - LayoutScale(16) + 0.5f), std::floor(p.y + LayoutScale(19) + 0.5f)),
                      Ink(UIDisabledColor), played.c_str());
        }
        if (clicked) {
          s_focus_zone = FocusZone::LibGrid;
          if (IsGamepadInputSource() || was_selected)
            HandleGameListActivate(e);
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
  if (selected_entry) DrawGameDetails(*selected_entry);
}

#include "fullscreen_ui_trophies.inl"

void OpenSettingsResetDialog()
{
  ImGuiFullscreen::OpenConfirmMessageDialog(
    "Reset Settings to Default?",
    "Restore Display, Audio, Console, and Emulation settings to Switch defaults?\nYour game library paths, memory cards, and RetroAchievements login will be kept.",
    [](bool yes) {
      if (!yes) return;
      auto lock = Host::GetSettingsLock();
      SettingsInterface* bsi = Host::Internal::GetBaseSettingsLayer();
      bsi->SetStringValue("Console", "Region", Settings::GetConsoleRegionName(Settings::DEFAULT_CONSOLE_REGION));
      bsi->SetBoolValue("BIOS", "PatchFastBoot", false);
      bsi->SetUIntValue("GPU", "ResolutionScale", 1);
      bsi->SetStringValue("GPU", "TextureFilter", Settings::GetTextureFilterName(Settings::DEFAULT_GPU_TEXTURE_FILTER));
      bsi->SetBoolValue("GPU", "PGXPEnable", false);
      bsi->SetBoolValue("GPU", "WidescreenHack", false);
      bsi->SetBoolValue("GPU", "TrueColor", true);
      bsi->SetStringValue("Display", "AspectRatio", Settings::GetDisplayAspectRatioName(Settings::DEFAULT_DISPLAY_ASPECT_RATIO));
      bsi->SetStringValue("Display", "Scaling", Settings::GetDisplayScalingName(Settings::DEFAULT_DISPLAY_SCALING));
      bsi->SetBoolValue("Display", "PostProcessing", false);
      bsi->SetBoolValue("Main", "SaveStateOnExit", true);
      SetSettingsChanged(bsi);
      ShowToast("Settings", "Restored default settings.");
    });
}

void DrawNXQuickSettingsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface(false);
  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading("Quick Setup");
  if (ImGuiFullscreen::MenuButtonWithValue(ICON_FA_PAINT_BRUSH "  Theme",
        "Switch between Dark, Light Grey, and 30th Anniversary themes.",
        s_theme_names[static_cast<int>(s_theme)]))
  {
    const ImRect anchor(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGuiFullscreen::ChoiceDialogOptions choices;
    for (int i = 0; i < 3; i++)
      choices.emplace_back(s_theme_names[i], i == static_cast<int>(s_theme));
    OpenAnchoredChoiceDialog("Theme", anchor, false, std::move(choices), [](s32 i, const std::string&, bool) {
      CloseChoiceDialog();
      if (i < 0 || i > 2) return;
      s_theme = static_cast<NXTheme>(i);
      s_theme_fade = 0.0f;
      Host::SetBaseIntSettingValue("Main", "NXTheme", i);
      ImGuiFullscreen::SetTheme(s_theme != NXTheme::Dark, s_theme == NXTheme::Anniversary);
      SetSettingsChanged(nullptr);
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
    });
  }
  static constexpr const char* const res_options[] = {
    "Automatic", "1x (Native)", "2x", "3x (720p)", "4x", "5x (1080p)", "6x", "7x", "8x", "9x"};
  DrawIntListSetting(bsi, ICON_FA_SEARCH_PLUS "  Internal Resolution Scale",
                     "Higher scales sharpen 3D geometry. 1x-2x keeps stock Switch clocks smooth.",
                     "GPU", "ResolutionScale", 1, res_options, std::size(res_options), false, 0);
  DrawEnumSetting(bsi, ICON_FA_TV "  Aspect Ratio", "Display proportions for PlayStation games.",
                  "Display", "AspectRatio", Settings::DEFAULT_DISPLAY_ASPECT_RATIO,
                  &Settings::ParseDisplayAspectRatio, &Settings::GetDisplayAspectRatioName,
                  &Settings::GetDisplayAspectRatioDisplayName, DisplayAspectRatio::Count);
  DrawToggleSetting(bsi, ICON_FA_BOLT "  Fast Boot", "Skip the PS1 BIOS intro when launching games.",
                    "BIOS", "PatchFastBoot", Settings::DEFAULT_FAST_BOOT_VALUE);
  DrawToggleSetting(bsi, ICON_FA_SAVE "  Save State on Exit", "Automatically create a resume state when closing a game.",
                    "Main", "SaveStateOnExit", true);
  if (DrawToggleSetting(bsi, ICON_FA_HEADPHONES "  Dashboard Music", "Play 'Glass Horizon' ambient music on menus.",
                        "NXAudio", "MusicEnabled", true))
    ApplyNXAudioSettings(bsi);
  if (DrawToggleSetting(bsi, ICON_FA_MAGIC "  Reduce Animations", "Minimize fades, slides, and floating symbols.",
                        "Main", "NXReduceAnimations", false))
  {
    s_reduce_animations = bsi->GetBoolValue("Main", "NXReduceAnimations", false);
    ImGuiFullscreen::SetReduceAnimations(s_reduce_animations);
  }
  ImGuiFullscreen::EndMenuButtons();
}

void DrawNXModsAndCheatsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface(false);
  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading("Mods & Cheats");
  DrawToggleSetting(bsi, ICON_FA_WRENCH "  Enable Cheats",
                    "Load and apply GameShark/Action Replay codes when starting games.",
                    "Console", "EnableCheats", false);
  ImGuiFullscreen::MenuHeading("Compatibility & Integrity");
  if (ImGuiFullscreen::MenuButton(ICON_FA_EXCLAMATION_TRIANGLE "  Hardcore Mode & Cheats Warning",
        "Cheats disable RetroAchievements Hardcore mode and can cause crashes or corrupted saves."))
  {
    ImGuiFullscreen::OpenInfoMessageDialog("Mods & Cheats Notice",
      "DuckStation-NX supports GameShark/Action Replay codes (.cht) from the built-in database "
      "or imported files.\n\nCheats are automatically blocked while RetroAchievements Hardcore mode "
      "is active. Always keep backups in Save Manager before enabling game-modifying codes.");
  }
  ImGuiFullscreen::MenuHeading("Manage Library Game Cheats");
  const bool hardcore_cfg = bsi->GetBoolValue("Cheevos", "ChallengeMode", false);
  if (hardcore_cfg)
  {
    ImGuiFullscreen::MenuButton(ICON_FA_LOCK "  Hardcore Mode Active in Settings",
                                "Cheats you save here remain stored but will not run while Hardcore mode is enabled.");
  }
  {
    auto glock = GameList::GetLock();
    const u32 gcount = GameList::GetEntryCount();
    if (gcount == 0)
    {
      ImGuiFullscreen::MenuButton(ICON_FA_LIST "  No Scanned Games",
                                  "Add games in Manage Games to configure per-game cheat codes.", false);
    }
    else
    {
      for (u32 i = 0; i < gcount; i++)
      {
        const GameList::Entry* e = GameList::GetEntryByIndex(i);
        if (!e)
          continue;
        const std::string clean = CleanDisplayTitle(e->title);
        const std::string title_cht = Path::Combine(EmuFolders::Cheats, fmt::format("{}.cht", e->title));
        const std::string serial_cht = e->serial.empty() ? std::string()
                                                         : Path::Combine(EmuFolders::Cheats, fmt::format("{}.cht", e->serial));
        const bool has_custom = FileSystem::FileExists(title_cht.c_str()) ||
                                (!serial_cht.empty() && FileSystem::FileExists(serial_cht.c_str()));
        const std::string summary = fmt::format("{}  |  {}{}",
                                                e->serial.empty() ? "No Serial" : e->serial.c_str(),
                                                Settings::GetDiscRegionDisplayName(e->region),
                                                has_custom ? "  |  Custom file" : "");
        const std::string label = fmt::format(ICON_FA_WRENCH "  {}##cheat_{}", clean, i);
        if (ImGuiFullscreen::MenuButtonWithValue(label.c_str(), summary.c_str(),
                                                 has_custom ? "Custom" : "DB / Add"))
        {
          OpenNXCheatManagerModal(e->serial, e->title, clean, false);
        }
      }
    }
  }
  ImGuiFullscreen::EndMenuButtons();
}

void DrawDashboardSettings(bool achievements)
{
  if (achievements) {
    DrawTrophyCollection();
    return;
  }

  static constexpr struct {
    const char* name;
    const char* icon;
    const char* subtitle;
  } categories[] = {
    {"Quick Settings", ICON_FA_BOLT, "Frequently used emulator options for quick setup."},
    {"Graphics & Perf", ICON_FA_IMAGE, "Resolution, aspect ratio, PGXP, enhancements, and shaders."},
    {"Controllers", ICON_FA_GAMEPAD, "Pairing, mappings, profiles, vibration, and hotkeys."},
    {"Mods & Cheats", ICON_FA_WRENCH, "Cheat codes, imports, serial matching, and warnings."},
    {"Save Manager", ICON_FA_SD_CARD, "Memory cards, save slots, imports, exports, and backups."},
    {"Manage Games", ICON_FA_FOLDER_OPEN, "Library folders, scanning, artwork, and HOME forwarders."},
    {"Achievements", ICON_FA_TROPHY, "RetroAchievements account, offline sets, and compatibility."},
    {"Personalization", ICON_FA_PALETTE, "Themes, animations, dashboard music, and navigation sounds."},
    {"System", ICON_FA_TV, "Console region, BIOS, audio backend, startup, and about."},
    {"Advanced", ICON_FA_SLIDERS_H, "Specialist core options, logging, debug, and texture packs."},
  };

  if (!s_settings_caches_ready) {
    s_settings_caches_ready = true;
    auto lock = Host::GetSettingsLock();
    PopulateGraphicsAdapterList();
    PopulatePostProcessingChain(GetEditingSettingsInterface(false));
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }

  // Middle Category Rail (10 compact categories fit cleanly in 720p height)
  Panel(214, 70, 224, 580, 12.0f);
  auto SetSettingsCategory = [](int cat) {
    if (s_settings_category == cat)
      return;
    if (s_settings_category == 4)
      CloseNXCard();
    s_settings_category = cat;
    s_cat_fade = 0.25f;
  };
  if (s_focus_zone != FocusZone::Sidebar && s_focus_zone != FocusZone::SettingsCats &&
      s_focus_zone != FocusZone::SettingsContent)
    s_focus_zone = FocusZone::Sidebar;
  s_settings_category = std::clamp(s_settings_category, 0, static_cast<int>(std::size(categories)) - 1);
  if (s_focus_zone == FocusZone::SettingsCats) {
    int cat = s_settings_category;
    if (NavDown()) {
      cat = std::min(cat + 1, static_cast<int>(std::size(categories)) - 1);
      s_nav_consumed = true;
    } else if (NavUp()) {
      cat = std::max(cat - 1, 0);
      s_nav_consumed = true;
    }
    if (cat != s_settings_category) {
      SetSettingsCategory(cat);
      s_apply_zone_focus = true;
    } else if (NavLeft()) {
      s_was_in_settings_content = false;
      EnterZone(FocusZone::Sidebar);
    } else if (NavRight() || (!ModalActive() && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
                                                 ImGui::IsKeyPressed(ImGuiKey_Enter, false)))) {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      EnterZone(FocusZone::SettingsContent);
    }
  }

  auto* dl = ImGui::GetWindowDrawList();
  const bool anniversary = s_theme == NXTheme::Anniversary;
  constexpr float kCatTop = 82.0f;
  constexpr float kCatStep = 55.6f;
  constexpr float kCatH = 44.0f;
  const float cat_target_y = kCatTop + s_settings_category * kCatStep;
  if (s_cat_pill_y < 0.0f || s_reduce_animations)
    s_cat_pill_y = cat_target_y;
  else
    s_cat_pill_y += (cat_target_y - s_cat_pill_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);

  DrawActivePill(dl, Point(224, s_cat_pill_y), Point(428, s_cat_pill_y + kCatH), 8.0f,
                 s_focus_zone == FocusZone::SettingsCats);

  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < static_cast<int>(std::size(categories)); i++) {
    const float y = kCatTop + i * kCatStep;
    const ImVec2 a = Point(224, y), b = Point(428, y + kCatH);
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(i);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    const bool clicked = ImGui::Button("##cat", Point(204, kCatH));
    if (s_apply_zone_focus && s_focus_zone == FocusZone::SettingsCats && i == s_settings_category) {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
    const bool active = i == s_settings_category;
    const bool focused = (s_focus_zone == FocusZone::SettingsCats && active) || hovered;
    ImGui::PopStyleColor(3);
    ImGui::PopID();

    if (!active && hovered) {
      dl->AddRectFilled(a, b, Ink(UIPrimaryLightColor), LayoutScale(8));
      dl->AddRect(a, b, Ink(UITextHighlightColor), LayoutScale(8), 0, LayoutScale(2.0f));
    }

    const ImVec4 tcol = (active && !anniversary && (s_focus_zone == FocusZone::SettingsCats || s_theme != NXTheme::Light)) ? ImVec4(1, 1, 1, 1) : (active ? UIPrimaryTextColor : (focused ? UIBackgroundTextColor : UIDisabledColor));
    Label(240, y + 12, 26, 17.5f, categories[i].icon, tcol);
    Label(272, y + 13, 148, 16.5f, categories[i].name, tcol);
    if (clicked && !ModalActive()) {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      SetSettingsCategory(i);
      EnterZone(FocusZone::SettingsContent);
    }
  }
  ImGui::PopStyleColor();

  // Right Settings Content Panel
  Panel(452, 70, 802, 580, 12.0f);
  const auto& cat = categories[s_settings_category];
  Label(476, 86, 36, 28, cat.icon, UIPrimaryTextColor);
  Label(516, 82, 680, 24, cat.name, UIPrimaryTextColor);
  Label(516, 111, 700, 15.5f, cat.subtitle, UIDisabledColor);
  dl->AddLine(Point(472, 140), Point(1234, 140), Ink(UIPrimaryLineColor));

  static int s_prev_settings_category = -1;
  if (s_prev_settings_category != s_settings_category) {
    ImGui::SetNextWindowScroll(ImVec2(0.0f, s_settings_scroll[s_settings_category]));
    s_prev_settings_category = s_settings_category;
    s_reset_settings_nav = true;
    s_was_in_settings_content = false;
  }

  ImGui::SetCursorScreenPos(Point(466, 146));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  if (ImGui::BeginChild("settings-content", Point(774, 496), 0, 0)) {
    if (s_apply_zone_focus && s_focus_zone == FocusZone::SettingsContent) {
      s_apply_zone_focus = false;
      ImGuiWindow* win = ImGui::GetCurrentWindow();
      ImGui::FocusWindow(win);
      if (win->NavLastIds[0] == 0 || std::exchange(s_reset_settings_nav, false))
        ImGui::NavInitWindow(win, true);
      ImGuiFullscreen::ForceKeyNavEnabled();
      s_was_in_settings_content = true;
    }

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(0) && !ModalActive()) {
      s_focus_zone = FocusZone::SettingsContent;
      s_was_in_settings_content = true;
    }

    if (s_focus_zone == FocusZone::SettingsContent && !ModalActive()) {
      s_settings_scroll[s_settings_category] = ImGui::GetScrollY();
      if (NavLeft() && !ImGui::IsAnyItemActive()) {
        s_was_in_settings_content = false;
        EnterZone(FocusZone::SettingsCats);
      }
    }

    auto lock = Host::GetSettingsLock();
    switch (s_settings_category) {
      case 0:
        ImGui::PushID("nx_quick"); DrawNXQuickSettingsPage(); ImGui::PopID();
        break;
      case 1:
        ImGui::PushID("gfx_display"); DrawDisplaySettingsPage(); ImGui::PopID();
        ImGui::PushID("gfx_pp"); DrawPostProcessingSettingsPage(); ImGui::PopID();
        break;
      case 2:
        ImGui::PushID("ctrl"); DrawControllerSettingsPage(); ImGui::PopID();
        ImGui::PushID("hotkeys"); DrawHotkeySettingsPage(); ImGui::PopID();
        break;
      case 3:
        ImGui::PushID("nx_cheats"); DrawNXModsAndCheatsPage(); ImGui::PopID();
        break;
      case 4:
        ImGui::PushID("cards"); DrawMemoryCardSettingsPage(); ImGui::PopID();
        break;
      case 5:
        ImGui::PushID("gamelist"); DrawGameListSettingsContent(); ImGui::PopID();
        break;
      case 6:
        ImGui::PushID("cheevos"); DrawAchievementsSettingsPage(); ImGui::PopID();
        break;
      case 7:
        ImGui::PushID("sys_iface"); DrawInterfaceSettingsPage(); ImGui::PopID();
        break;
      case 8:
        ImGui::PushID("sys_console"); DrawConsoleSettingsPage(); ImGui::PopID();
        ImGui::PushID("sys_bios"); DrawBIOSSettingsPage(); ImGui::PopID();
        ImGui::PushID("sys_emu"); DrawEmulationSettingsPage(); ImGui::PopID();
        ImGui::PushID("audio"); DrawAudioSettingsPage(); ImGui::PopID();
        ImGuiFullscreen::BeginMenuButtons();
        ImGuiFullscreen::MenuHeading("DuckStation-NX");
        if (ImGuiFullscreen::MenuButton(ICON_FA_INFO_CIRCLE "  About DuckStation", "Version, build info, and attribution."))
          OpenAboutWindow();
        if (ImGuiFullscreen::MenuButton(ICON_FA_COG "  System Options", "Start Game / BIOS, Connect Controllers, Exit."))
          OpenDashboardOptions();
        ImGuiFullscreen::EndMenuButtons();
        break;
      case 9:
        ImGui::PushID("adv"); DrawAdvancedSettingsPage(); ImGui::PopID();
        break;
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  if (s_cat_fade < 1.0f) {
    s_cat_fade = s_reduce_animations ? 1.0f : std::min(1.0f, s_cat_fade + ImGui::GetIO().DeltaTime * 7.5f);
    ImVec4 veil = UIPrimaryColor;
    veil.w = (1.0f - s_cat_fade) * 0.72f;
    dl->AddRectFilled(Point(454, 141), Point(1252, 648), Ink(veil), LayoutScale(10));
  }
}
} // namespace

static bool RestoreDashboardPage()
{
  if (s_dashboard_page == DashboardPage::Home ||
      (s_current_main_window != MainWindowType::Settings && s_current_main_window != MainWindowType::GameListSettings))
    return false;
  DashboardPageTo(s_dashboard_page);
  if (s_dashboard_page == DashboardPage::Settings)
  {
    EnterZone(FocusZone::SettingsCats);
    s_settings_caches_ready = false;
  }
  return true;
}

static void ResetDashboardMedia()
{
  s_featured_path.clear();
  s_featured_serial.clear();
  s_featured_texture.reset();
  s_resume_available.clear();
  s_index_dirty = true;
}

void DrawSwitchShell(bool home)
{
  s_nav_consumed = false;
  float splash_overlay = 0.0f;
  bool splash_active = false;
  if (home && s_startup_presentation)
  {
    const double now = ImGui::GetTime();
    if (s_startup_time < 0)
      s_startup_time = now;
    const float elapsed = static_cast<float>(now - s_startup_time);
    const bool skip = ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
      ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
      ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false);
    if (elapsed < 1.95f && !skip)
    {
      splash_active = true;
      const float out_t = std::clamp((elapsed - 1.48f) / 0.47f, 0.0f, 1.0f);
      splash_overlay = out_t;
    }
    else
    {
      s_startup_presentation = false;
      ImGuiFullscreen::SetBackgroundProgressSuppressed(false);
      if (skip)
        return;
    }
  }
  ImGuiFullscreen::SetBackgroundProgressSuppressed(splash_active);

  if (!splash_active || splash_overlay > 0.0f)
  {
    if (!s_dashboard_initialized) {
      s_favorites = Host::GetBaseStringListSetting("GameList", "NXFavorites");
      s_dashboard_initialized = true;
    }
    if (home) s_dashboard_page = DashboardPage::Home;
    else if (s_dashboard_page == DashboardPage::Home) s_dashboard_page = DashboardPage::Library;
    const ImGuiWindowFlags dash_flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                        (ModalActive() ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0);
    if (BeginFullscreenWindow(ImVec2(0, 0), ImGui::GetIO().DisplaySize, "nx-dashboard", UIBackgroundColor, 0, 0,
       dash_flags)) {
      if (ResetFocusHere() && s_dashboard_page == DashboardPage::Settings && s_was_in_settings_content &&
          !ModalActive()) {
        EnterZone(FocusZone::SettingsContent);
      }
      ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, LayoutScale(8));
      ImGui::PushStyleColor(ImGuiCol_ChildBg, UIPrimaryColor);
      DrawChrome(true);
      const bool is_home = s_dashboard_page == DashboardPage::Home;
      if (s_dashboard_page == DashboardPage::Settings || s_dashboard_page == DashboardPage::Achievements) {
        DrawDashboardSettings(s_dashboard_page == DashboardPage::Achievements);
      } else {
        auto lock = GameList::GetLock();
        UpdateDashboardIndex();
        if (s_dashboard_page == DashboardPage::Home) DrawDashboardHome();
        else DrawDashboardLibrary(s_dashboard_page == DashboardPage::Recents);
      }
      if (s_page_fade < 1.0f) {
        s_page_fade = s_reduce_animations ? 1.0f : std::min(1.0f, s_page_fade + ImGui::GetIO().DeltaTime * 7.5f);
        ImVec4 veil = UIBackgroundColor;
        veil.w = (1.0f - s_page_fade) * 0.72f;
        ImGui::GetWindowDrawList()->AddRectFilled(Point(208, 60), Point(1272, 658), Ink(veil));
      }
      if (s_theme_fade < 1.0f) {
        s_theme_fade = s_reduce_animations ? 1.0f : std::min(1.0f, s_theme_fade + ImGui::GetIO().DeltaTime * 5.0f);
        ImVec4 tv = UIBackgroundColor;
        tv.w = (1.0f - s_theme_fade) * 0.65f;
        ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, Ink(tv));
      }
      ImGui::PopStyleColor();
      DrawDashboardFooter(is_home);
      ImGui::PopStyleVar();
      if (!splash_active && !ModalActive() &&
          s_current_main_window == (home ? MainWindowType::Landing : MainWindowType::GameList)) {
        if (WantsToCloseMenu()) {
          if (s_dashboard_page == DashboardPage::Achievements && s_trophy_game) {
            s_trophy_game = 0;
            EnterZone(FocusZone::TrophyList, true);
          } else if (s_dashboard_page == DashboardPage::Settings && s_nx_card) {
            CloseNXCard();
          } else if (s_focus_zone == FocusZone::LibInspector) {
            EnterZone(FocusZone::LibGrid, true);
          } else if (s_focus_zone == FocusZone::SettingsContent) {
            EnterZone(FocusZone::SettingsCats);
          } else if (s_focus_zone != FocusZone::Sidebar) {
            EnterZone(FocusZone::Sidebar);
          } else if (is_home) {
            s_current_main_window = MainWindowType::Exit;
            QueueResetFocus();
          } else {
            DashboardPageTo(DashboardPage::Home);
          }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) || ImGui::IsKeyPressed(ImGuiKey_F1, false)) OpenDashboardOptions();
        else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false)) {
          if (is_home || s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents) OpenDashboardSearch();
          else if (s_dashboard_page == DashboardPage::Achievements) OpenTrophySourceMenu();
          else if (s_dashboard_page == DashboardPage::Settings) OpenSettingsResetDialog();
        } else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false)) {
          if (s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents)
            s_game_list_view = s_game_list_view == GameListView::Grid ? GameListView::List : GameListView::Grid;
          else OpenDashboardOptions();
        } else if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) DoResume();
      }
    }
    EndFullscreenWindow();
  }

  if (splash_active)
  {
    const float elapsed = static_cast<float>(ImGui::GetTime() - s_startup_time);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float in_t = std::clamp(elapsed / 0.45f, 0.0f, 1.0f);
    const float ease_in = 1.0f - (1.0f - in_t) * (1.0f - in_t) * (1.0f - in_t);
    const float ease_out = splash_overlay * splash_overlay * (3.0f - 2.0f * splash_overlay);
    const float bg_alpha = 1.0f - ease_out;
    const float alpha = ease_in * bg_alpha;
    const float rise = (1.0f - ease_in) * 14.0f;

    const bool dark = s_theme == NXTheme::Dark;
    const bool anniversary = s_theme == NXTheme::Anniversary;
    const int ba = static_cast<int>(255 * bg_alpha);
    const ImU32 bg_top = dark ? IM_COL32(10, 15, 30, ba) : IM_COL32(226, 230, 237, ba);
    const ImU32 bg_bot = dark ? IM_COL32(18, 26, 48, ba) : IM_COL32(211, 217, 226, ba);
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), disp, bg_top, bg_top, bg_bot, bg_bot);

    // Smooth vertex-colored PlayStation radial glow (zero concentric banding)
    const ImVec2 halo_center = Point(640.0f, 272.0f);
    const float halo_r = LayoutScale(290.0f * (0.90f + 0.10f * ease_in));
    const ImU32 inner_col = dark ? IM_COL32(47, 107, 255, static_cast<int>(54 * alpha))
                                 : IM_COL32(39, 119, 217, static_cast<int>(36 * alpha));
    const ImU32 outer_col = dark ? IM_COL32(47, 107, 255, 0) : IM_COL32(39, 119, 217, 0);
    constexpr int segs = 64;
    dl->PrimReserve(segs * 3, segs + 1);
    const ImDrawIdx v_base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    const ImVec2 uv_white = ImGui::GetFontTexUvWhitePixel();
    dl->PrimWriteVtx(halo_center, uv_white, inner_col);
    for (int s = 0; s < segs; s++)
    {
      const float ang = static_cast<float>(s) * (6.2831853f / segs);
      dl->PrimWriteVtx(ImVec2(halo_center.x + std::cos(ang) * halo_r, halo_center.y + std::sin(ang) * halo_r),
                       uv_white, outer_col);
    }
    for (int s = 0; s < segs; s++)
    {
      dl->PrimWriteIdx(v_base);
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(v_base + 1 + s));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(v_base + 1 + ((s + 1) % segs)));
    }
    dl->AddCircle(halo_center, LayoutScale(74.0f + 56.0f * ease_in),
                  dark ? IM_COL32(112, 181, 255, static_cast<int>(48 * (1.0f - in_t * 0.65f) * bg_alpha))
                       : IM_COL32(39, 119, 217, static_cast<int>(36 * (1.0f - in_t * 0.65f) * bg_alpha)),
                  64, LayoutScale(1.4f));
    if (anniversary)
    {
      // Keep stripes blended by splash overlay fade when dissolving into Home
      if (bg_alpha > 0.05f)
        Stripes(dl, 1174, 0, 72);
    }

    // Centered DuckStation emblem
    const ImU32 tint = IM_COL32(255, 255, 255, static_cast<int>(255 * alpha));
    dl->AddImage(s_app_icon_texture.get(), Point(584, 214 + rise), Point(696, 326 + rise), {0, 0}, {1, 1}, tint);

    // Staggered 4-color PlayStation geometric symbols above title
    static constexpr ImU32 sym_rgb[4][3] = {{46, 204, 152}, {235, 95, 128}, {90, 165, 255}, {210, 125, 240}};
    for (int i = 0; i < 4; i++)
    {
      const float st = std::clamp((elapsed - 0.02f - i * 0.025f) / 0.28f, 0.0f, 1.0f);
      const float se = 1.0f - (1.0f - st) * (1.0f - st);
      const float sa = se * bg_alpha;
      const float sx = 571.0f + i * 46.0f;
      const float sy = 352.0f + (1.0f - se) * 10.0f;
      const ImU32 sc = IM_COL32(sym_rgb[i][0], sym_rgb[i][1], sym_rgb[i][2], static_cast<int>(245 * sa));
      Symbol(dl, i, sx, sy, 9.5f, sc, 2.3f);
    }

    const auto centered = [dl](ImFont* font, const char* label, float y, float size, ImU32 color) {
      const float px = LayoutScale(size);
      const ImVec2 sz = font->CalcTextSizeA(px, FLT_MAX, 0, label);
      const float tx = std::floor(Point(640, y).x - sz.x * 0.5f + 0.5f);
      const float ty = std::floor(Point(640, y).y + 0.5f);
      dl->AddText(font, px, ImVec2(tx, ty), color, label);
    };
    const ImU32 title_col = dark ? IM_COL32(244, 247, 255, static_cast<int>(255 * alpha))
                                 : IM_COL32(24, 28, 35, static_cast<int>(255 * alpha));
    const ImU32 sub_col = dark ? IM_COL32(158, 174, 206, static_cast<int>(255 * alpha))
                               : IM_COL32(85, 92, 106, static_cast<int>(255 * alpha));
    centered(g_large_font, "DuckStation-NX", 386.0f + rise * 0.75f, 38.0f, title_col);

    const float rule_w = 115.0f * ease_in;
    dl->AddLine(Point(640.0f - rule_w, 439.0f + rise * 0.5f), Point(640.0f + rule_w, 439.0f + rise * 0.5f),
                dark ? IM_COL32(112, 181, 255, static_cast<int>(150 * alpha))
                     : IM_COL32(39, 119, 217, static_cast<int>(140 * alpha)),
                LayoutScale(1.6f));

    centered(g_medium_font ? g_medium_font : g_large_font, "PlayStation\xC2\xAE Emulator", 452.0f + rise * 0.5f, 19.0f, sub_col);
  }
}
} // namespace FullscreenUI
