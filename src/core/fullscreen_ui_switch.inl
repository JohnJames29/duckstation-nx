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
int s_filter = 0, s_previous_controller_count = -1;
bool s_index_dirty = true, s_dashboard_initialized = false;
bool s_focus_sidebar = true, s_enter_content = false;
int s_settings_category = 0;
bool s_focus_category = false, s_enter_settings_panel = false, s_settings_caches_ready = false;
bool s_was_in_settings_content = false, s_reset_settings_nav = false;
std::string s_featured_path, s_featured_serial;
std::unique_ptr<GPUTexture> s_featured_texture;
std::future<std::optional<ExtendedSaveStateInfo>> s_featured_read;
std::unordered_map<std::string, bool> s_resume_available;

extern bool s_trophy_refresh;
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
  s_dashboard_page = page;
  s_focus_sidebar = true;
  s_enter_content = false;
  s_focus_category = false;
  s_enter_settings_panel = false;
  s_was_in_settings_content = false;
  s_index_dirty = true;
}

void SelectDashboardPageFromSidebar(DashboardPage page)
{
  if (s_dashboard_page == page)
    return;
  if (s_dashboard_page == DashboardPage::Settings)
  {
    s_settings_caches_ready = false;
    CloseNXCard();
  }
  s_dashboard_page = page;
  s_current_main_window = (page == DashboardPage::Home) ? MainWindowType::Landing : MainWindowType::GameList;
  if (page == DashboardPage::Library || page == DashboardPage::Recents)
  {
    auto lock = Host::GetSettingsLock();
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }
  if (page == DashboardPage::Achievements) s_trophy_refresh = true;
  s_focus_sidebar = false;
  s_enter_content = false;
  s_focus_category = false;
  s_enter_settings_panel = false;
  s_was_in_settings_content = false;
  s_index_dirty = true;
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
    const ImU32 glow = IM_COL32(39, 119, 217, 18);
    const ImU32 zero = IM_COL32(237, 240, 245, 0);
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
}

bool Control(const char* id, const char* text, float x, float y, float w, float h, bool primary = false,
             bool enabled = true, bool centered = false, float font_size = 17.0f, float rounding = 8.0f)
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
  if (s_enter_content && enabled &&
      s_dashboard_page != DashboardPage::Library &&
      s_dashboard_page != DashboardPage::Recents &&
      s_dashboard_page != DashboardPage::Achievements)
  {
    FocusDashboardItem();
    s_enter_content = false;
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
                LayoutScale((focused || hovered) ? 2.0f : 1.0f));
  }

  const ImVec4 text_col = enabled ? ((primary && s_theme != NXTheme::Anniversary) ? ImVec4(1, 1, 1, 1) : UIPrimaryTextColor) : UIDisabledColor;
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

void DrawChrome()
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

  dl->PushClipRect(Point(0, 390), Point(204, 658), true);
  constexpr struct {
    float x_base;
    float sway_amp;
    float y_start;
    float rise;
    float period;
    float phase;
    float radius;
    float peak_alpha;
  } lava[] = {
    {52.0f,  11.0f, 654.0f, 205.0f, 11.4f, 0.00f, 20.0f, 0.110f},
    {142.0f, 13.0f, 662.0f, 228.0f, 14.3f, 0.27f, 22.0f, 0.095f},
    {86.0f,  10.0f, 650.0f, 182.0f, 12.7f, 0.54f, 17.5f, 0.125f},
    {154.0f,  9.5f, 658.0f, 214.0f, 15.8f, 0.79f, 20.5f, 0.100f},
  };
  constexpr float static_coords[][2] = {{64, 492}, {132, 540}, {64, 594}, {136, 610}};
  const float t_now = static_cast<float>(ImGui::GetTime());
  for (int i = 0; i < 4; i++) {
    ImVec4 color = UIBackgroundTextColor;
    if (s_animate_symbols) {
      const float u = std::fmod(t_now / lava[i].period + lava[i].phase, 1.0f);
      const float ease = u * u * (3.0f - 2.0f * u);
      const float sx = lava[i].x_base + lava[i].sway_amp * std::sin(u * 6.2831853f * 1.5f + i * 1.3f);
      const float sy = lava[i].y_start - lava[i].rise * ease;
      const float fade = std::pow(std::max(0.0f, std::sin(u * 3.14159265f)), 1.35f);
      const float rad = lava[i].radius * (0.94f + 0.06f * std::sin(u * 6.2831853f + i));
      color.w = lava[i].peak_alpha * fade;
      Symbol(dl, i, sx, sy, rad, Ink(color), 4.2f);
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

  static std::array<ImGuiID, 5> nav_ids{};
  int sidebar_target = -1;
  if (!AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) && !s_focus_sidebar) {
    const auto focus = ImGui::GetCurrentContext()->NavId;
    for (int i = 0; i < 5; i++) {
      if (!nav_ids[i] || focus != nav_ids[i]) continue;
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        sidebar_target = std::min(i + 1, 4);
      else if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        sidebar_target = std::max(i - 1, 0);
      break;
    }
  }
  if (sidebar_target >= 0)
    SelectDashboardPageFromSidebar(static_cast<DashboardPage>(sidebar_target));

  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < 5; i++) {
    const float y = 94.f + i * 54.f;
    const float sidebar_width = 186.f;
    const bool active = i == static_cast<int>(s_dashboard_page);
    ImGui::SetCursorScreenPos(Point(14, y));
    ImGui::PushID(i);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    const bool clicked = ImGui::Button("##nav", Point(sidebar_width, 42));
    nav_ids[i] = ImGui::GetItemID();
    ImGui::PopStyleColor(3);
    if ((active && s_focus_sidebar) || i == sidebar_target) {
      FocusDashboardItem();
      s_focus_sidebar = false;
    }
    if (ImGui::IsItemFocused()) {
      if (sidebar_target < 0 && !s_focus_sidebar && !AreAnyDialogsOpen() &&
          !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) && !active) {
        SelectDashboardPageFromSidebar(static_cast<DashboardPage>(i));
      }
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false) ||
          ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
        SelectDashboardPageFromSidebar(static_cast<DashboardPage>(i));
        s_enter_content = true;
      }
    }
    const bool focus = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
    ImGui::PopID();
    const ImVec2 a = Point(14, y), b = Point(14 + sidebar_width, y + 42);
    if (active) {
      DrawActivePill(dl, a, b, 9.0f, focus);
    } else if (focus) {
      dl->AddRectFilled(a, b, Ink(UIPrimaryLightColor), LayoutScale(9));
      dl->AddRect(a, b, Ink(UITextHighlightColor), LayoutScale(9), 0, LayoutScale(2));
    }
    const ImVec4 text_color = (active && !anniversary) ? ImVec4(1, 1, 1, 1) : (active ? UIPrimaryTextColor : (focus ? UIBackgroundTextColor : UIDisabledColor));
    Label(32, y + 10, 28, 19.0f, page_icons[i], text_color);
    Label(68, y + 11, 124, 18.5f, page_names[i], text_color);
    if (clicked) {
      SelectDashboardPageFromSidebar(static_cast<DashboardPage>(i));
      s_enter_content = true;
    }
  }
  ImGui::PopStyleColor();
}

void DrawDashboardFooter(bool home)
{
  if (AreAnyDialogsOpen() || ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup))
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

  struct Hint { const char* key; const char* text; };
  std::vector<Hint> hints;
  if (home)
    hints = {{"Y", "Search"}, {"+", "Options"}, {cancel_key, "Back"}, {confirm_key, "Confirm"}};
  else if (library || recents)
    hints = {{"Y", "Search"}, {"X", "View"}, {cancel_key, "Back"}, {confirm_key, "Confirm"}};
  else if (achievements)
    hints = {{"Y", "Source"}, {"+", "Options"}, {cancel_key, "Back"}, {confirm_key, "Confirm"}};
  else if (settings)
    hints = {{"Y", "Reset to Default"}, {"+", "Options"}, {cancel_key, "Back"}, {confirm_key, "Confirm"}};

  const float right_x = s_theme == NXTheme::Anniversary ? 1154.0f : 1252.0f;
  float total_w = -24.0f;
  for (const auto& h : hints)
    total_w += MeasureSwitchButtonHint(h.key, h.text);
  float hx = right_x - total_w;
  for (const auto& h : hints)
    hx += DrawSwitchButtonHint(dl, hx, 678.0f, h.key, h.text);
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
  OpenChoiceDialog("Filter", false, std::move(choices), [](s32 i, const std::string&, bool) {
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
  OpenChoiceDialog("Sort", false, std::move(choices), [reverse](s32 i, const std::string&, bool) {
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
  const ImVec2 a = Point(816, 75), b = Point(1253, 311);
  const float ratio = ((b.x - a.x) / (b.y - a.y)) * image->GetHeight() / image->GetWidth();
  const ImVec2 uv(std::min(1.0f, ratio), std::min(1.0f, 1.0f / ratio));
  const ImVec2 center(0.5f, 0.5f);
  auto* dl = ImGui::GetWindowDrawList();
  dl->AddImageRounded(image, a, b, center - uv * 0.5f, center + uv * 0.5f, IM_COL32_WHITE, LayoutScale(11));
  ImVec4 mid = UIPrimaryColor;
  mid.w = 0.58f;
  ImVec4 end = UIPrimaryColor;
  end.w = 0.12f;
  dl->AddRectFilledMultiColor(a, Point(936, 311), Ink(UIPrimaryColor), Ink(mid), Ink(mid), Ink(UIPrimaryColor));
  dl->AddRectFilledMultiColor(Point(936, 75), b, Ink(mid), Ink(end), Ink(end), Ink(mid));
}

void DrawShelf(const char* id, const std::vector<const GameList::Entry*>& entries, float y, const char* empty)
{
  ImGui::GetWindowDrawList()->AddRectFilled(Point(224, y + 3), Point(229, y + 21), Ink(UISecondaryStrongColor), LayoutScale(2));
  Label(238, y, 900, 21, id, UIBackgroundTextColor);
  if (entries.empty()) { Label(238, y + 52, 940, 17, empty, UIDisabledColor); return; }
  ImGui::SetCursorScreenPos(Point(224, y + 30));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::BeginChild(id, Point(1034, 130), 0, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NavFlattened);
  const float stride = LayoutScale(171);
  const size_t first = static_cast<size_t>(std::max(0.f, ImGui::GetScrollX() / stride - 2));
  const size_t end = std::min(entries.size(), static_cast<size_t>((ImGui::GetScrollX() + ImGui::GetWindowWidth()) / stride) + 2);
  for (size_t i = first; i < end; i++) {
    const float offset = i * stride;
    ImGui::SetCursorPos({offset, LayoutScale(3)});
    const auto* e = entries[i];
    ImGui::PushID(e->path.c_str());
    const ImVec2 p = ImGui::GetCursorScreenPos(), size = Point(157, 116);
    if (ImGui::Button("##game", size)) {
      s_selected_path = e->path;
      DashboardPageTo(DashboardPage::Library);
      s_search.clear(); s_filter = 0; s_collection.clear();
    }
    DrawCover(e, p, p + size, 8.0f);
    if (ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered()))
      ImGui::GetWindowDrawList()->AddRect(p, p + size, Ink(UITextHighlightColor), LayoutScale(8), 0, LayoutScale(2.8f));
    ImGui::PopID();
  }
  ImGui::SetCursorPosX(std::max(0.f, entries.size() * stride - LayoutScale(10)));
  ImGui::Dummy({1, 1});
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

void DrawDashboardHome()
{
  Panel(224, 74, 1030, 238, 12.0f);
  if (!s_recent.empty()) {
    auto& e = *s_recent.front();
    DrawFeaturedBackdrop(e);
    DrawCover(&e, Point(246, 94), Point(442, 290), 8.0f);
    Label(468, 102, 740, 32, e.title.c_str(), UIPrimaryTextColor);
    Label(468, 145, 740, 16, Metadata(e).c_str(), UIDisabledColor);
    const bool can_resume = CanResume(e);
    if (Control("resume", ICON_FA_PLAY "   Resume", 468, 190, 162, 42, can_resume, can_resume, true, 17.0f, 8.0f)) ResumeEntry(e);
    if (Control("play", ICON_FA_PLAY "   Play", 646, 190, 162, 42, !can_resume, true, true, 17.0f, 8.0f)) DoStartPath(e.path);
    ImGui::GetWindowDrawList()->AddLine(Point(468, 248), Point(808, 248), Ink(UIPrimaryLineColor));
    DrawGameStatusRow(468, 262, e, false);
  } else {
    Label(256, 108, 940, 31, "Welcome to DuckStation-NX", UIPrimaryTextColor);
    Label(257, 158, 922, 19, "Your most recently played game will appear here.", UIDisabledColor);
    if (Control("library", "Open Library", 256, 218, 186, 44, true, true, true)) DashboardPageTo(DashboardPage::Library);
    if (Control("add", "Library Settings", 458, 218, 196, 44, false, true, true)) OpenLibrarySetup();
  }
  DrawShelf("Recently Played", s_recent, 332, "Play a game to start your history.");
  DrawShelf("Favorites", s_starred, 502, "Choose Add to Favorites in the library.");
}

void DrawGameDetails(const GameList::Entry& e)
{
  DrawCover(&e, Point(1016, 86), Point(1226, 268), 8.0f);
  Label(1004, 278, 234, e.title.size() > 34 ? 18.0f : 21.0f, e.title.c_str(), UIPrimaryTextColor, true);
  Label(1004, 326, 234, 13.5f, Metadata(e).c_str(), UIDisabledColor, true);
  DrawGameStatusRow(1004, 360, e, true);
  ImGui::GetWindowDrawList()->AddLine(Point(1004, 390), Point(1238, 390), Ink(UIPrimaryLineColor));
  if (Control("play", ICON_FA_PLAY "    Play", 1004, 398, 234, 38, true, true, false, 16.0f, 8.0f)) DoStartPath(e.path);
  if (Control("resume", ICON_FA_PLAY "    Resume", 1004, 444, 234, 38, false, CanResume(e), false, 16.0f, 8.0f)) ResumeEntry(e);
  if (Control("settings", ICON_FA_COG "    Game Settings", 1004, 490, 234, 38, false, !e.serial.empty(), false, 16.0f, 8.0f)) SwitchToGameSettings(&e);
  if (Control("favorite", InList(s_favorites, e.path) ? ICON_FA_STAR "    Remove Favorite" : ICON_FA_STAR "    Add to Favorites",
              1004, 536, 234, 38, false, true, false, 16.0f, 8.0f)) ToggleMembership("GameList", "NXFavorites", e.path, s_favorites);
  if (Control("shortcut", ICON_FA_HOME "    Create HOME Shortcut", 1004, 582, 234, 38, false, true, false, 15.5f, 8.0f))
    OpenSwitchShortcut(e.path, e.serial, e.title, GameList::GetCoverImagePathForEntry(&e));
}

void DrawDashboardLibrary(bool recents)
{
  Panel(214, 68, 760, 582, 12.0f);
  Panel(986, 68, 270, 582, 12.0f);
  Label(232, 81, 520, 26, recents ? "Recents" : "Library", UIPrimaryTextColor);

  const bool grid = s_game_list_view == GameListView::Grid;
  ImGui::GetWindowDrawList()->AddRectFilled(Point(232, 120), Point(318, 154), Ink(UIPrimaryDarkColor), LayoutScale(7));
  ImGui::GetWindowDrawList()->AddRect(Point(232, 120), Point(318, 154), Ink(UIPrimaryLineColor), LayoutScale(7));
  if (Control("grid", ICON_FA_BORDER_ALL, 233, 121, 42, 32, grid, true, true, 16.0f, 6.0f)) s_game_list_view = GameListView::Grid;
  if (Control("list", ICON_FA_LIST, 275, 121, 42, 32, !grid, true, true, 16.0f, 6.0f)) s_game_list_view = GameListView::List;
  ImGui::GetWindowDrawList()->AddLine(Point(330, 124), Point(330, 150), Ink(UIPrimaryLineColor));

  if (!recents) {
    const int sort = std::clamp(Host::GetBaseIntSettingValue("Main", "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT), 0, 7);
    const bool reversed = Host::GetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", false);
    Label(342, 128, 44, 16, "Sort:", UIDisabledColor);
    const char* sort_name = sort == 2 ? (reversed ? "Title (Z - A)" : "Title (A - Z)") : sort_names[sort];
    if (Control("sort", sort_name, 384, 120, 148, 34, false, true, false, 15.0f, 7.0f)) OpenDashboardSort();
    Label(512, 128, 16, 14, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    Label(544, 128, 46, 16, "Filter:", UIDisabledColor);
    if (Control("filter", s_collection.empty() ? filter_names[s_filter] : s_collection.c_str(),
                590, 120, 134, 34, false, true, false, 15.0f, 7.0f)) OpenDashboardFilter();
    Label(704, 128, 16, 14, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    if (Control("search", s_search.empty() ? ICON_FA_SEARCH "  Search Library..." : s_search.c_str(),
                736, 120, 222, 34, false, true, false, 15.0f, 7.0f)) OpenDashboardSearch();
  } else {
    Label(344, 128, 340, 16, fmt::format("{} recently played", s_recent.size()).c_str(), UIDisabledColor);
    if (Control("filter_recents", ICON_FA_SEARCH "  Open in Library", 736, 120, 222, 34, false, true, true, 15.0f, 7.0f))
      DashboardPageTo(DashboardPage::Library);
  }

  const auto& entries = recents ? s_recent : s_visible;
  if (entries.empty()) {
    Label(236, 215, 710, 22, recents ? "No recently played games" : "No games to display", UIPrimaryTextColor);
    if (Control("manage", "Library Settings", 236, 268, 195, 40, true, true, true)) OpenLibrarySetup();
    if (!recents && Control("reset", "Clear search and filters", 446, 268, 247, 40, false, true, true)) {
      s_search.clear(); s_filter = 0; s_collection.clear(); s_index_dirty = true;
    }
    return;
  }

  ImGui::SetCursorScreenPos(Point(230, 170));
  ImGui::BeginChild(recents ? "recent-games" : "library-games", Point(730, 466), 0, ImGuiWindowFlags_NavFlattened);
  const int cols = grid ? 5 : 1;
  const float gap = LayoutScale(12);
  const float width = grid ? (ImGui::GetContentRegionAvail().x - gap * (cols - 1)) / cols : ImGui::GetContentRegionAvail().x;
  const float h = LayoutScale(grid ? 151 : 56);
  const float row_height = h + ImGui::GetStyle().ItemSpacing.y;
  ImGuiListClipper clip;
  clip.Begin(static_cast<int>((entries.size() + cols - 1) / cols), row_height);
  while (clip.Step()) {
    for (int row = clip.DisplayStart; row < clip.DisplayEnd; row++) {
      for (int c = 0; c < cols; c++) {
        const size_t index = static_cast<size_t>(row) * cols + c;
        if (index >= entries.size()) break;
        if (c) ImGui::SameLine(0, gap);
        const auto* e = entries[index];
        ImGui::PushID(e->path.c_str());
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Button("##game", {width, h});
        if (s_enter_content) { FocusDashboardItem(); s_enter_content = false; }
        if (ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered()) || clicked)
          s_selected_path = e->path;
        auto* dl = ImGui::GetWindowDrawList();
        const bool selected = e->path == s_selected_path;
        if (grid) {
          dl->AddRectFilled(p, p + ImVec2(width, h), Ink(UIPrimaryColor));
          const ImVec2 art(width, LayoutScale(112));
          DrawCover(e, p, p + art, 8.0f);
          if (selected)
            dl->AddRect(p, p + art, Ink(UITextHighlightColor), LayoutScale(8), 0, LayoutScale(2.8f));
          const float fsize = LayoutScale(14.0f);
          const float tw = g_medium_font->CalcTextSizeA(fsize, width, 0.0f, e->title.c_str()).x;
          ImVec2 title_pos(std::floor(p.x + std::max(0.0f, (width - tw) * 0.5f) + 0.5f),
                           std::floor(p.y + LayoutScale(116) + 0.5f));
          const float max_title_h = std::floor(fsize * 2.0f - LayoutScale(1.0f));
          dl->PushClipRect(ImVec2(p.x, title_pos.y - LayoutScale(1.0f)),
                           ImVec2(p.x + width, title_pos.y + max_title_h), true);
          dl->AddText(g_medium_font, fsize, title_pos, Ink(selected ? UIPrimaryTextColor : UIDisabledColor),
                      e->title.c_str(), nullptr, width);
          dl->PopClipRect();
        } else {
          dl->AddRectFilled(p, p + ImVec2(width, h), Ink(selected ? UIPrimaryLightColor : UIPrimaryDarkColor), LayoutScale(8));
          dl->AddRect(p, p + ImVec2(width, h), Ink(selected ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(8), 0,
                      LayoutScale(selected ? 2.0f : 1.0f));
          DrawCover(e, p + Point(6, 5), p + Point(52, 51), 6.0f);
          dl->PushClipRect(p + Point(64, 4), p + ImVec2(width - LayoutScale(150), h - LayoutScale(4)), true);
          dl->AddText(g_medium_font, LayoutScale(17.5f),
                      ImVec2(std::floor(p.x + LayoutScale(64) + 0.5f), std::floor(p.y + LayoutScale(8) + 0.5f)),
                      Ink(UIPrimaryTextColor), e->title.c_str());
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
        if (clicked) HandleGameListActivate(e);
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
  const auto* selected = GameList::GetEntryForPath(s_selected_path.c_str());
  if (selected) DrawGameDetails(*selected);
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
    {"System", ICON_FA_TV, "General emulator behavior, console, BIOS, and theme settings."},
    {"Graphics", ICON_FA_IMAGE, "Display scaling, resolution, PGXP, and post-processing shaders."},
    {"Audio", ICON_FA_VOLUME_UP, "Audio backend, latency, volume, and synchronization settings."},
    {"Controls", ICON_FA_GAMEPAD, "Controller ports, button mappings, and emulator hotkeys."},
    {"Memory Cards", ICON_FA_SD_CARD, "PlayStation memory cards, save slots, and backup manager."},
    {"Game List", ICON_FA_LIST, "Game directories, CUE files, covers, and library sorting."},
    {"Achievements", ICON_FA_TROPHY, "RetroAchievements account, offline sets, and compatibility."},
    {"Advanced", ICON_FA_SLIDERS_H, "Core hacks, logging, debug overlays, and texture replacement."},
  };

  if (!s_settings_caches_ready) {
    s_settings_caches_ready = true;
    auto lock = Host::GetSettingsLock();
    PopulateGraphicsAdapterList();
    PopulatePostProcessingChain(GetEditingSettingsInterface(false));
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }

  if (s_enter_content) {
    s_enter_content = false;
    s_focus_category = true;
  }

  // Middle Category Rail (Mockup 4)
  Panel(214, 70, 224, 580, 12.0f);
  auto SetSettingsCategory = [](int cat) {
    if (s_settings_category == cat)
      return;
    if (s_settings_category == 4)
      CloseNXCard();
    s_settings_category = cat;
  };
  static std::array<ImGuiID, std::size(categories)> cat_ids{};
  int cat_target = -1;
  if (!AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) &&
      !s_focus_sidebar && !s_focus_category && !s_enter_settings_panel) {
    const ImGuiID nav = ImGui::GetCurrentContext()->NavId;
    for (int i = 0; i < static_cast<int>(std::size(categories)); i++) {
      if (nav != cat_ids[i]) continue;
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
        cat_target = std::min(i + 1, static_cast<int>(std::size(categories)) - 1);
        SetSettingsCategory(cat_target);
      } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
        cat_target = std::max(i - 1, 0);
        SetSettingsCategory(cat_target);
      } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, false) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) {
        s_focus_sidebar = true;
        ImGui::NavMoveRequestCancel();
      } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false) || ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
        s_enter_settings_panel = true;
        ImGui::NavMoveRequestCancel();
      }
      break;
    }
  }

  auto* dl = ImGui::GetWindowDrawList();
  const bool anniversary = s_theme == NXTheme::Anniversary;
  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < static_cast<int>(std::size(categories)); i++) {
    const float y = 86.0f + i * 67.0f;
    const ImVec2 a = Point(226, y), b = Point(426, y + 48);
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(i);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    const bool clicked = ImGui::Button("##cat", Point(200, 48));
    cat_ids[i] = ImGui::GetItemID();
    if ((s_focus_category && i == s_settings_category) || i == cat_target) {
      FocusDashboardItem();
      s_focus_category = false;
    }
    if (ImGui::IsItemFocused() && !s_focus_category && cat_target < 0 && !s_focus_sidebar &&
        !AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) && s_settings_category != i) {
      SetSettingsCategory(i);
    }
    const bool focused = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
    ImGui::PopStyleColor(3);
    ImGui::PopID();

    const bool active = i == s_settings_category;
    if (active)
      DrawActivePill(dl, a, b, 8.0f, focused);
    else if (focused) {
      dl->AddRectFilled(a, b, Ink(UIPrimaryLightColor), LayoutScale(8));
      dl->AddRect(a, b, Ink(UITextHighlightColor), LayoutScale(8), 0, LayoutScale(2.0f));
    }

    const ImVec4 tcol = (active && !anniversary) ? ImVec4(1, 1, 1, 1) : (active ? UIPrimaryTextColor : (focused ? UIBackgroundTextColor : UIDisabledColor));
    Label(244, y + 14, 28, 19.0f, categories[i].icon, tcol);
    Label(280, y + 14, 138, 18.0f, categories[i].name, tcol);
    if (clicked) {
      SetSettingsCategory(i);
      s_enter_settings_panel = true;
    }
  }
  ImGui::PopStyleColor();

  // Right Settings Content Panel (Mockup 4)
  Panel(452, 70, 802, 580, 12.0f);
  const auto& cat = categories[std::clamp(s_settings_category, 0, static_cast<int>(std::size(categories)) - 1)];
  Label(476, 86, 36, 28, cat.icon, UIPrimaryTextColor);
  Label(516, 82, 680, 24, cat.name, UIPrimaryTextColor);
  Label(516, 111, 700, 15.5f, cat.subtitle, UIDisabledColor);
  dl->AddLine(Point(472, 140), Point(1234, 140), Ink(UIPrimaryLineColor));

  static int s_prev_settings_category = -1;
  if (s_prev_settings_category != s_settings_category) {
    ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
    s_prev_settings_category = s_settings_category;
    s_reset_settings_nav = true;
    s_was_in_settings_content = false;
  }

  ImGui::SetCursorScreenPos(Point(466, 146));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  if (ImGui::BeginChild("settings-content", Point(774, 496), 0, 0)) {
    if (s_enter_settings_panel) {
      s_enter_settings_panel = false;
      ImGuiWindow* win = ImGui::GetCurrentWindow();
      ImGui::FocusWindow(win);
      if (win->NavLastIds[0] == 0 || std::exchange(s_reset_settings_nav, false))
        ImGui::NavInitWindow(win, true);
      ImGuiFullscreen::ForceKeyNavEnabled();
      s_was_in_settings_content = true;
    }

    if (ImGui::IsWindowFocused())
      s_was_in_settings_content = true;

    if (ImGui::IsWindowFocused() &&
        !AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) &&
        (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, false) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false))) {
      s_focus_category = true;
      s_was_in_settings_content = false;
      ImGui::NavMoveRequestCancel();
    }

    auto lock = Host::GetSettingsLock();
    switch (s_settings_category) {
      case 0:
        ImGui::PushID("sys_console"); DrawConsoleSettingsPage(); ImGui::PopID();
        ImGui::PushID("sys_bios"); DrawBIOSSettingsPage(); ImGui::PopID();
        ImGui::PushID("sys_emu"); DrawEmulationSettingsPage(); ImGui::PopID();
        ImGui::PushID("sys_iface"); DrawInterfaceSettingsPage(); ImGui::PopID();
        ImGuiFullscreen::BeginMenuButtons();
        ImGuiFullscreen::MenuHeading("DuckStation-NX");
        if (ImGuiFullscreen::MenuButton(ICON_FA_INFO_CIRCLE "  About DuckStation", "Version, build info, and attribution."))
          OpenAboutWindow();
        if (ImGuiFullscreen::MenuButton(ICON_FA_COG "  System Options", "Start Game / BIOS, Connect Controllers, Exit."))
          OpenDashboardOptions();
        ImGuiFullscreen::EndMenuButtons();
        break;
      case 1:
        ImGui::PushID("gfx_display"); DrawDisplaySettingsPage(); ImGui::PopID();
        ImGui::PushID("gfx_pp"); DrawPostProcessingSettingsPage(); ImGui::PopID();
        break;
      case 2:
        ImGui::PushID("audio"); DrawAudioSettingsPage(); ImGui::PopID();
        break;
      case 3:
        ImGui::PushID("ctrl"); DrawControllerSettingsPage(); ImGui::PopID();
        ImGui::PushID("hotkeys"); DrawHotkeySettingsPage(); ImGui::PopID();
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
        ImGui::PushID("adv"); DrawAdvancedSettingsPage(); ImGui::PopID();
        break;
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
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
    s_focus_sidebar = false;
    s_focus_category = true;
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
  if (home && s_startup_presentation)
  {
    const double now = ImGui::GetTime();
    if (s_startup_time < 0)
      s_startup_time = now;
    const float elapsed = static_cast<float>(now - s_startup_time);
    const bool skip = ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
      ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
      ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false);
    if (elapsed < 1.90f && !skip)
    {
      ImDrawList* dl = ImGui::GetForegroundDrawList();
      const float in_t = std::clamp(elapsed / 0.45f, 0.0f, 1.0f);
      const float ease_in = 1.0f - (1.0f - in_t) * (1.0f - in_t) * (1.0f - in_t);
      const float out_t = std::clamp((elapsed - 1.50f) / 0.40f, 0.0f, 1.0f);
      const float ease_out = out_t * out_t * (3.0f - 2.0f * out_t);
      const float alpha = ease_in * (1.0f - ease_out);
      const float rise = (1.0f - ease_in) * 14.0f;

      const bool dark = s_theme == NXTheme::Dark;
      const bool anniversary = s_theme == NXTheme::Anniversary;
      const ImU32 bg_top = dark ? IM_COL32(10, 15, 30, 255) : IM_COL32(236, 240, 246, 255);
      const ImU32 bg_bot = dark ? IM_COL32(18, 26, 48, 255) : IM_COL32(223, 229, 240, 255);
      const ImVec2 disp = ImGui::GetIO().DisplaySize;
      dl->AddRectFilledMultiColor(ImVec2(0, 0), disp, bg_top, bg_top, bg_bot, bg_bot);

      // Soft layered PlayStation radial glow behind emblem (zero hard outer circle edge)
      const ImVec2 halo_center = Point(640.0f, 272.0f);
      for (int g = 6; g >= 1; g--)
      {
        const float gr = LayoutScale((72.0f + g * 34.0f) * (0.92f + 0.08f * ease_in));
        const int ga = static_cast<int>((dark ? 9.0f : 6.0f) * alpha);
        const ImU32 gcol = dark ? IM_COL32(47, 107, 255, ga) : IM_COL32(39, 119, 217, ga);
        dl->AddCircleFilled(halo_center, gr, gcol, 48);
      }
      dl->AddCircle(halo_center, LayoutScale(74.0f + 52.0f * ease_in),
                    dark ? IM_COL32(112, 181, 255, static_cast<int>(52 * (1.0f - in_t * 0.65f) * (1.0f - ease_out)))
                         : IM_COL32(39, 119, 217, static_cast<int>(40 * (1.0f - in_t * 0.65f) * (1.0f - ease_out))),
                    48, LayoutScale(1.6f));
      if (anniversary)
        Stripes(dl, 1174, 0, 72);

      // Centered DuckStation emblem
      const ImU32 tint = IM_COL32(255, 255, 255, static_cast<int>(255 * alpha));
      dl->AddImage(s_app_icon_texture.get(), Point(584, 214 + rise), Point(696, 326 + rise), {0, 0}, {1, 1}, tint);

      // Staggered 4-color PlayStation geometric symbols above title
      static constexpr ImU32 sym_rgb[4][3] = {{46, 204, 152}, {235, 95, 128}, {90, 165, 255}, {210, 125, 240}};
      for (int i = 0; i < 4; i++)
      {
        const float st = std::clamp((elapsed - 0.02f - i * 0.025f) / 0.28f, 0.0f, 1.0f);
        const float se = 1.0f - (1.0f - st) * (1.0f - st);
        const float sa = se * (1.0f - ease_out);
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
      return;
    }
    s_startup_presentation = false;
    if (skip)
      return;
  }
  if (!s_dashboard_initialized) {
    s_favorites = Host::GetBaseStringListSetting("GameList", "NXFavorites");
    s_dashboard_initialized = true;
  }
  if (home) s_dashboard_page = DashboardPage::Home;
  else if (s_dashboard_page == DashboardPage::Home) s_dashboard_page = DashboardPage::Library;
  if (BeginFullscreenWindow(ImVec2(0, 0), ImGui::GetIO().DisplaySize, "nx-dashboard", UIBackgroundColor, 0, 0,
     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    if (ResetFocusHere() && s_dashboard_page == DashboardPage::Settings && s_was_in_settings_content &&
        !AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup)) {
      s_enter_settings_panel = true;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, LayoutScale(8));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, UIPrimaryColor);
    DrawChrome();
    const bool is_home = s_dashboard_page == DashboardPage::Home;
    if (s_dashboard_page == DashboardPage::Settings || s_dashboard_page == DashboardPage::Achievements) {
      DrawDashboardSettings(s_dashboard_page == DashboardPage::Achievements);
    } else {
      auto lock = GameList::GetLock();
      UpdateDashboardIndex();
      if (s_dashboard_page == DashboardPage::Home) DrawDashboardHome();
      else DrawDashboardLibrary(s_dashboard_page == DashboardPage::Recents);
    }
    ImGui::PopStyleColor();
    DrawDashboardFooter(is_home);
    ImGui::PopStyleVar();
    if (!AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) && !s_save_state_selector_open &&
        s_current_main_window == (home ? MainWindowType::Landing : MainWindowType::GameList)) {
      if (WantsToCloseMenu()) {
        if (s_dashboard_page == DashboardPage::Achievements && s_trophy_game) s_trophy_game = 0;
        else if (s_dashboard_page == DashboardPage::Settings && s_nx_card) CloseNXCard();
        else if (is_home) { s_current_main_window = MainWindowType::Exit; QueueResetFocus(); }
        else DashboardPageTo(DashboardPage::Home);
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
} // namespace FullscreenUI
