// SPDX-License-Identifier: GPL-3.0-or-later
// Redesigned Switch dashboard shell & views.
// Centered floating rounded top pill nav, full-screen ambient rotating PS symbols,
// circular PS1 disc Library/Home/Recents with spin-to-launch, compact contextual options
// panel beside selected disc, realistic Switch controllers, and Kenney Switch prompts.
namespace FullscreenUI {
namespace {

// Exact order from approved hand-drawn sketches: Home, Library, Recents, Achievements, Settings
enum class DashboardPage { Home, Library, Recents, Achievements, Settings };
DashboardPage s_dashboard_page = DashboardPage::Home;
constexpr const char* page_names[] = {"Home", "Library", "Recents", "Achievements", "Settings"};
constexpr const char* page_icons[] = {ICON_FA_HOME, ICON_FA_GAMEPAD, ICON_FA_CLOCK, ICON_FA_TROPHY, ICON_FA_COG};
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
  TopNav,
  HomeHero,
  HomeRecent,
  HomeFavorites,
  LibToolbar,
  LibGrid,
  SettingsCats,
  SettingsContent,
  TrophyToolbar,
  TrophyList
};
FocusZone s_focus_zone = FocusZone::HomeHero;
bool s_apply_zone_focus = true, s_scroll_to_zone_item = false, s_nav_consumed = false;
int s_filter = 0, s_previous_controller_count = -1;
bool s_index_dirty = true, s_dashboard_initialized = false;
int s_home_hero_idx = 0, s_home_recent_idx = 0, s_home_fav_idx = 0;
int s_lib_toolbar_idx = 0, s_lib_grid_idx = 0;
int s_settings_category = 0;
std::array<float, 10> s_settings_scroll{};
bool s_settings_caches_ready = false, s_was_in_settings_content = false, s_reset_settings_nav = false;
int s_trophy_toolbar_idx = 0, s_trophy_row_idx = 0, s_trophy_detail_idx = 0;
float s_top_pill_x = -1.0f, s_cat_pill_y = -1.0f;
float s_page_fade = 1.0f, s_cat_fade = 1.0f;

// Spin-to-launch state
std::string s_launching_path;
float s_launch_timer = 0.0f;
constexpr float kLaunchSpinDuration = 0.42f;

// Compact contextual game options tab opening beside selected disc
struct DiscContextState
{
  bool open = false;
  int open_frame = 0;
  std::string path;
  ImVec2 disc_center{}; // in 1280x720 virtual space
  float disc_radius = 68.0f;
  int focus_idx = 0;
  float open_t = 0.0f;
  FocusZone return_zone = FocusZone::LibGrid;
};
DiscContextState s_ctx;

// Disc artwork override cache (EmuFolders::Covers/discs/<title or serial>.{png,jpg,jpeg,webp})
std::unordered_map<std::string, std::string> s_disc_art_paths;
std::string s_featured_path, s_featured_serial;
std::unique_ptr<GPUTexture> s_featured_texture;
std::future<std::optional<ExtendedSaveStateInfo>> s_featured_read;
std::unordered_map<std::string, bool> s_resume_available;

extern bool s_trophy_refresh;
extern u32 s_trophy_game;
void OpenDashboardSearch();
void OpenTrophySourceMenu();
void OpenSettingsResetDialog();

std::string CleanDisplayTitle(const std::string& raw)
{
  std::string out = raw;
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

bool AnyOverlayActive()
{
  return ModalActive() || s_ctx.open || !s_launching_path.empty();
}

bool NavUp()
{
  const bool p = !s_nav_consumed && !AnyOverlayActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) ||
          ImGui::IsKeyPressed(ImGuiKey_UpArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
bool NavDown()
{
  const bool p = !s_nav_consumed && !AnyOverlayActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) ||
          ImGui::IsKeyPressed(ImGuiKey_DownArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
bool NavLeft()
{
  const bool p = !s_nav_consumed && !AnyOverlayActive() &&
         (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) ||
          ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
  if (p) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
  return p;
}
bool NavRight()
{
  const bool p = !s_nav_consumed && !AnyOverlayActive() &&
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

void CloseDiscContextMenu(bool restore_focus = true)
{
  if (!s_ctx.open)
    return;
  const FocusZone ret = s_ctx.return_zone;
  s_ctx.open = false;
  s_ctx.open_t = 0.0f;
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
  if (restore_focus)
    EnterZone(ret, false);
}

void OpenDiscContextMenu(const GameList::Entry& e, ImVec2 center_virtual, float radius_virtual, FocusZone ret_zone)
{
  s_selected_path = e.path;
  s_ctx.open = true;
  s_ctx.open_frame = ImGui::GetFrameCount();
  s_ctx.path = e.path;
  s_ctx.disc_center = center_virtual;
  s_ctx.disc_radius = radius_virtual;
  s_ctx.focus_idx = 0;
  s_ctx.open_t = s_reduce_animations ? 1.0f : 0.0f;
  s_ctx.return_zone = ret_zone;
  s_nav_consumed = true;
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
}

void StartDiscLaunch(const std::string& path)
{
  if (path.empty() || !s_launching_path.empty())
    return;
  CloseDiscContextMenu(false);
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
  if (s_reduce_animations)
  {
    DoStartPath(path);
    return;
  }
  s_launching_path = path;
  s_launch_timer = 0.0f;
}

std::string LookupDiscArtPath(const GameList::Entry& e)
{
  auto it = s_disc_art_paths.find(e.path);
  if (it != s_disc_art_paths.end())
    return it->second;

  std::string found;
  const std::string discs_dir = Path::Combine(EmuFolders::Covers, "discs");
  static constexpr const char* kExts[] = {".png", ".jpg", ".jpeg", ".webp"};
  const auto try_base = [&](const std::string& base) {
    if (!found.empty() || base.empty())
      return;
    std::string safe = base;
    for (char& c : safe)
    {
      if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
        c = '_';
    }
    for (const char* ext : kExts)
    {
      const std::string candidate = Path::Combine(discs_dir, safe + ext);
      if (FileSystem::FileExists(candidate.c_str()))
      {
        found = candidate;
        return;
      }
    }
  };
  try_base(e.title);
  try_base(e.serial);
  s_disc_art_paths.emplace(e.path, found);
  return found;
}

GPUTexture* GetDiscTexture(const GameList::Entry* e)
{
  if (!e)
    return nullptr;
  const std::string custom = LookupDiscArtPath(*e);
  if (!custom.empty())
  {
    if (GPUTexture* tex = GetCachedTextureAsync(custom.c_str()))
      return tex;
  }
  return GetGameListCover(e);
}

void DashboardPageTo(DashboardPage page, bool enter_content = false)
{
  CloseDiscContextMenu(false);
  if (s_dashboard_page == DashboardPage::Settings && page != DashboardPage::Settings)
    CloseNXCard();
  if (page == DashboardPage::Home)
    SwitchToLanding();
  else
    SwitchToGameList();
  if (page == DashboardPage::Achievements) s_trophy_refresh = true;
  if (page != DashboardPage::Settings) s_settings_caches_ready = false;
  if (s_dashboard_page != page)
    s_page_fade = s_reduce_animations ? 1.0f : 0.25f;
  s_dashboard_page = page;
  s_was_in_settings_content = false;
  s_index_dirty = true;
  if (page == DashboardPage::Library || page == DashboardPage::Recents)
  {
    auto lock = Host::GetSettingsLock();
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }
  if (!enter_content)
    EnterZone(FocusZone::TopNav);
  else if (page == DashboardPage::Home)
    EnterZone(FocusZone::HomeHero);
  else if (page == DashboardPage::Settings)
    EnterZone(FocusZone::SettingsCats);
  else if (page == DashboardPage::Achievements)
    EnterZone(FocusZone::TrophyList, true);
  else
    EnterZone(FocusZone::LibGrid, true);
}

void SelectDashboardPageKeepTopNav(DashboardPage page)
{
  if (s_dashboard_page == page)
    return;
  DashboardPageTo(page, false);
}

void OpenLibrarySetup()
{
  DashboardPageTo(DashboardPage::Settings, true);
  s_settings_category = 5; // Manage Games
}

void ManageCollections(const GameList::Entry* entry);
std::string Metadata(const GameList::Entry& e);

void OpenDashboardOptions()
{
  ImGuiFullscreen::ChoiceDialogOptions options = {
    {"Start Game / BIOS", false},
    {"Manage Games & Folders", false},
    {"Connect Controllers", false},
    {"Resume Last Session", false},
    {"About DuckStation", false},
    {"Exit DuckStation", false}};
  const std::string path = s_selected_path;
  if (!path.empty() && (s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents))
  {
    options.emplace_back("Selected game options...", false);
    options.emplace_back("Collections...", false);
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
              info += fmt::format("\nPlayers: {}-{}", std::max<unsigned>(1, game->min_players), game->max_players);
            if (!entry->disc_set_name.empty() && entry->disc_set_index >= 0)
              info += fmt::format("\n{} | Disc {}", entry->disc_set_name, entry->disc_set_index + 1);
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

// Virtual 1280 x 720 coordinate helpers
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

void CenteredLabelScreen(ImDrawList* dl, float cx_px, float y_px, float max_w_px, float font_size_virt,
                         const char* text, ImVec4 color, int max_lines = 2)
{
  ImFont* const font = SwitchFontForSize(font_size_virt);
  const float px = LayoutScale(font_size_virt);
  const float wrap_w = (max_lines > 1) ? max_w_px : 0.0f;
  const float max_h = px * (max_lines == 1 ? 1.38f : 2.38f);
  const ImVec2 ts = font->CalcTextSizeA(px, FLT_MAX, wrap_w, text);
  const float line_w = std::min(ts.x, max_w_px);
  const float tx = std::floor(cx_px - line_w * 0.5f + 0.5f);
  const float ty = std::floor(y_px + 0.5f);
  dl->PushClipRect(ImVec2(std::floor(cx_px - max_w_px * 0.5f - 2.0f), ty - 2.0f),
                   ImVec2(std::floor(cx_px + max_w_px * 0.5f + 2.0f), ty + max_h), true);
  if (max_lines <= 1)
  {
    dl->AddText(font, px, ImVec2(tx, ty), Ink(color), text);
  }
  else
  {
    // Draw up to 2 centered lines cleanly without clipping mid-word on shelf/grid titles
    const char* s = text;
    const char* end = text + std::strlen(text);
    const char* wrap_pt = font->CalcWordWrapPositionA(px / font->FontSize, s, end, max_w_px);
    if (wrap_pt == s)
      wrap_pt = end;
    while (wrap_pt > s && *(wrap_pt - 1) == ' ')
      wrap_pt--;
    const ImVec2 l1_sz = font->CalcTextSizeA(px, FLT_MAX, 0.0f, s, wrap_pt);
    dl->AddText(font, px, ImVec2(std::floor(cx_px - std::min(l1_sz.x, max_w_px) * 0.5f + 0.5f), ty),
                Ink(color), s, wrap_pt);
    while (wrap_pt < end && *wrap_pt == ' ')
      wrap_pt++;
    if (wrap_pt < end)
    {
      const float ty2 = std::floor(ty + px * 1.12f + 0.5f);
      const ImVec2 l2_sz = font->CalcTextSizeA(px, FLT_MAX, 0.0f, wrap_pt, end);
      if (l2_sz.x <= max_w_px)
      {
        dl->AddText(font, px, ImVec2(std::floor(cx_px - l2_sz.x * 0.5f + 0.5f), ty2), Ink(color), wrap_pt, end);
      }
      else
      {
        const float ell_w = font->CalcTextSizeA(px, FLT_MAX, 0.0f, "...").x;
        const char* e2 = font->CalcWordWrapPositionA(px / font->FontSize, wrap_pt, end, std::max(0.0f, max_w_px - ell_w));
        while (e2 > wrap_pt && *(e2 - 1) == ' ')
          e2--;
        std::string line2(wrap_pt, e2);
        line2 += "...";
        const ImVec2 e2_sz = font->CalcTextSizeA(px, FLT_MAX, 0.0f, line2.c_str());
        dl->AddText(font, px, ImVec2(std::floor(cx_px - std::min(e2_sz.x, max_w_px) * 0.5f + 0.5f), ty2),
                    Ink(color), line2.c_str());
      }
    }
  }
  dl->PopClipRect();
}

void Panel(float x, float y, float w, float h, float r = 16.0f, bool shadow = false)
{
  auto* dl = ImGui::GetWindowDrawList();
  const ImVec2 a = Point(x, y);
  const ImVec2 b = Point(x + w, y + h);
  const float rad = LayoutScale(r);
  if (shadow)
    dl->AddRectFilled(a + LayoutScale(0, 6), b + LayoutScale(0, 6),
                      IM_COL32(0, 0, 0, s_theme == NXTheme::Dark ? 88 : 26), rad);
  dl->AddRectFilled(a, b, Ink(UIPrimaryColor), rad);
  dl->AddRect(a, b, Ink(UIPrimaryLineColor), rad, 0, LayoutScale(1.0f));
}

void FocusDashboardItem()
{
  NXDashboardNavigation::FocusItem();
  ImGuiFullscreen::ForceKeyNavEnabled();
}

void DrawActivePill(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool focused)
{
  DrawSwitchActivePill(dl, a, b, rounding, focused);
}

bool Control(const char* id, const char* text, float x, float y, float w, float h, bool primary = false,
             bool enabled = true, bool centered = false, float font_size = 15.5f, float rounding = 10.0f,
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
                LayoutScale((focused || hovered) ? 1.8f : 1.0f));
  }

  const ImVec4 text_col = enabled
    ? ((primary && s_theme != NXTheme::Anniversary && (focused || hovered || s_theme != NXTheme::Light))
         ? ImVec4(1, 1, 1, 1)
         : UIPrimaryTextColor)
    : UIDisabledColor;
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
    Label(x + 13, y + (h - font_size) * 0.5f, w - 22, font_size, text, text_col);
  }
  return clicked;
}

void Stripes(ImDrawList* dl, float x, float top, float h)
{
  ImGuiFullscreen::DrawAnniversaryStripes(dl, Point(x, top), LayoutScale(h));
}

// Full-screen barely visible ambient floating & rotating PlayStation symbols (sketch #2).
void DrawFullScreenAmbientSymbols()
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  if (dark)
  {
    // Subtle deep OLED indigo wash
    const ImU32 glow_tr = IM_COL32(36, 78, 178, 22);
    const ImU32 glow_bl = IM_COL32(30, 62, 152, 20);
    const ImU32 zero = IM_COL32(10, 13, 20, 0);
    dl->AddRectFilledMultiColor(Point(580, 0), Point(1280, 420), zero, glow_tr, zero, zero);
    dl->AddRectFilledMultiColor(Point(0, 320), Point(600, 720), zero, zero, zero, glow_bl);
  }
  else if (s_theme == NXTheme::Light)
  {
    const ImU32 glow = IM_COL32(30, 100, 218, 12);
    const ImU32 zero = IM_COL32(216, 221, 229, 0);
    dl->AddRectFilledMultiColor(Point(580, 0), Point(1280, 420), zero, glow, zero, zero);
  }

  struct SymbolSpec { float bx, by, r, period, phase, rot_spd, sway_x, sway_y, alpha; int shape; };
  static constexpr SymbolSpec kField[22] = {
    { 72, 110, 18, 22.0f, 0.05f,  0.11f, 16, 18, 0.068f, 2},
    {185, 220, 23, 27.0f, 0.32f, -0.08f, 20, 15, 0.055f, 1},
    {112, 395, 21, 19.5f, 0.64f,  0.14f, 14, 22, 0.072f, 0},
    {228, 535, 19, 25.0f, 0.18f, -0.10f, 18, 16, 0.058f, 1},
    { 88, 610, 22, 31.0f, 0.77f,  0.09f, 16, 14, 0.062f, 2},
    {340, 155, 24, 28.0f, 0.44f,  0.07f, 22, 18, 0.048f, 3},
    {365, 360, 17, 23.0f, 0.88f, -0.13f, 15, 20, 0.060f, 0},
    {318, 612, 20, 26.5f, 0.25f,  0.10f, 18, 16, 0.054f, 3},
    {515, 210, 22, 29.0f, 0.53f, -0.09f, 16, 20, 0.046f, 0},
    {565, 445, 25, 33.0f, 0.12f,  0.06f, 20, 16, 0.044f, 1},
    {495, 590, 18, 21.0f, 0.71f,  0.12f, 14, 18, 0.052f, 2},
    {710, 185, 20, 24.5f, 0.37f, -0.11f, 18, 16, 0.048f, 1},
    {745, 365, 22, 27.5f, 0.81f,  0.08f, 16, 22, 0.046f, 3},
    {695, 540, 19, 22.5f, 0.48f, -0.12f, 15, 16, 0.052f, 0},
    {890, 140, 18, 26.0f, 0.09f,  0.13f, 20, 14, 0.064f, 2},
    {935, 320, 24, 30.5f, 0.59f, -0.07f, 18, 18, 0.052f, 0},
    {880, 505, 21, 24.0f, 0.29f,  0.11f, 16, 20, 0.058f, 3},
    {1085, 125, 22, 28.5f, 0.67f, -0.09f, 18, 16, 0.066f, 0},
    {1165, 265, 20, 21.5f, 0.22f,  0.14f, 14, 18, 0.060f, 1},
    {1045, 425, 23, 29.5f, 0.84f, -0.08f, 16, 20, 0.056f, 2},
    {1188, 520, 19, 25.5f, 0.41f,  0.12f, 14, 15, 0.064f, 3},
    {1125, 615, 21, 23.5f, 0.74f, -0.10f, 16, 14, 0.054f, 1},
  };

  const float t_now = static_cast<float>(ImGui::GetTime());
  const bool animate = s_animate_symbols && !s_reduce_animations;
  for (int i = 0; i < 22; i++)
  {
    const auto& s = kField[i];
    float px = s.bx;
    float py = s.by;
    float ang = i * 0.45f;
    float a = s.alpha * (dark ? 0.92f : 1.05f);
    if (animate)
    {
      const float phase = t_now / s.period + s.phase;
      const float u = std::fmod(phase, 1.0f);
      px += s.sway_x * std::sin(phase * 6.2831853f + i * 0.7f);
      py += s.sway_y * std::cos(phase * 4.7123890f + i * 1.1f);
      ang += t_now * s.rot_spd;
      // Gentle breathing fade without ever becoming distracting
      a *= 0.45f + 0.55f * (0.5f + 0.5f * std::sin(u * 6.2831853f));
    }
    ImVec4 col = UIBackgroundTextColor;
    col.w = a;
    NXUIAssets::DrawRotatedSymbol(dl, s.shape, Point(px, py), LayoutScale(s.r), ang, Ink(col),
                                  std::max(1.2f, LayoutScale(2.1f)));
  }

  if (s_theme == NXTheme::Anniversary)
  {
    Stripes(dl, 1174, 0, 56);
    ImVec4 wm = UIDisabledColor;
    wm.w = 0.24f;
    Label(1042, 608, 42, 34, ICON_PF_PLAYSTATION, wm);
    Label(1086, 606, 56, 35, "30", wm);
    Label(1126, 624, 24, 15, "th", wm);
  }
}

// Centered, stationary floating rounded Top Pill Nav (sketches #1, #2, #3).
void DrawTopNavBar()
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  const int active_page = static_cast<int>(s_dashboard_page);

  // Subtle corner wordmark (minimalist — never crowds the floating pill)
  dl->AddImage(s_app_icon_texture.get(), Point(28, 22), Point(58, 52));
  Label(66, 26, 175, 19.0f, "DuckStation-NX", UIBackgroundTextColor);

  // L / R global page switching when no modal or contextual tab is active
  if (!AnyOverlayActive())
  {
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false))
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>((active_page + 4) % 5), false);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false))
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>((active_page + 1) % 5), false);
    }
  }

  // TopNav keyboard / gamepad navigation
  if (s_focus_zone == FocusZone::TopNav && !AnyOverlayActive())
  {
    int target = active_page;
    if (NavLeft())
      target = (active_page + 4) % 5;
    else if (NavRight())
      target = (active_page + 1) % 5;
    if (target != active_page)
      SelectDashboardPageKeepTopNav(static_cast<DashboardPage>(target));
    else if (NavDown() || (!AnyOverlayActive() && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
                                                    ImGui::IsKeyPressed(ImGuiKey_Enter, false))))
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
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

  // Pill dimensions centered on 1280px canvas
  constexpr float kPillX = 430.0f;
  constexpr float kPillW = 420.0f;
  constexpr float kPillY = 14.0f;
  constexpr float kPillH = 50.0f;
  constexpr float kSlotW = 76.0f;
  constexpr float kStartX = kPillX + (kPillW - kSlotW * 5.0f) * 0.5f;

  const ImVec2 pa = Point(kPillX, kPillY);
  const ImVec2 pb = Point(kPillX + kPillW, kPillY + kPillH);
  const float rad = LayoutScale(kPillH * 0.5f);

  // Soft floating shadow + frosted surface + hairline border
  dl->AddRectFilled(pa + LayoutScale(0, 6), pb + LayoutScale(0, 6),
                    IM_COL32(0, 0, 0, dark ? 115 : 34), rad);
  dl->AddRectFilled(pa, pb, dark ? IM_COL32(20, 26, 38, 232) : Ink(UIPrimaryColor), rad);
  dl->AddRect(pa, pb,
              s_focus_zone == FocusZone::TopNav ? Ink(UITextHighlightColor) : Ink(UIPrimaryLineColor),
              rad, 0, LayoutScale(s_focus_zone == FocusZone::TopNav ? 1.8f : 1.1f));

  // Kenney L / R shoulder prompt icons flanking the pill (touch-interactive too)
  const ImU32 lr_tint = Ink(ImGuiFullscreen::ModAlpha(UIBackgroundTextColor, 0.80f));
  if (GPUTexture* l_tex = NXUIAssets::GetPromptTexture(NXUIAssets::PromptIcon::L, false))
  {
    const ImVec2 lp0 = Point(kPillX - 38.0f, kPillY + 13.0f);
    const ImVec2 lp1 = Point(kPillX - 14.0f, kPillY + 37.0f);
    dl->AddImage(l_tex, lp0, lp1, {0, 0}, {1, 1}, lr_tint);
    ImGui::SetCursorScreenPos(Point(kPillX - 44.0f, kPillY + 6.0f));
    if (ImGui::InvisibleButton("##nav_l", Point(34.0f, 38.0f)) && !AnyOverlayActive())
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>((active_page + 4) % 5), false);
    }
  }
  if (GPUTexture* r_tex = NXUIAssets::GetPromptTexture(NXUIAssets::PromptIcon::R, false))
  {
    const ImVec2 rp0 = Point(kPillX + kPillW + 14.0f, kPillY + 13.0f);
    const ImVec2 rp1 = Point(kPillX + kPillW + 38.0f, kPillY + 37.0f);
    dl->AddImage(r_tex, rp0, rp1, {0, 0}, {1, 1}, lr_tint);
    ImGui::SetCursorScreenPos(Point(kPillX + kPillW + 10.0f, kPillY + 6.0f));
    if (ImGui::InvisibleButton("##nav_r", Point(34.0f, 38.0f)) && !AnyOverlayActive())
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>((active_page + 1) % 5), false);
    }
  }

  // Gliding active highlight capsule
  const float target_x = kStartX + active_page * kSlotW + 6.0f;
  if (s_top_pill_x < 0.0f || s_reduce_animations)
    s_top_pill_x = target_x;
  else
    s_top_pill_x += (target_x - s_top_pill_x) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);

  const ImVec2 ha = Point(s_top_pill_x, kPillY + 6.0f);
  const ImVec2 hb = Point(s_top_pill_x + kSlotW - 12.0f, kPillY + kPillH - 6.0f);
  const float hrad = LayoutScale((kPillH - 12.0f) * 0.5f);
  if (anniversary)
  {
    dl->AddRectFilled(ha, hb, Ink(UIPrimaryLightColor), hrad);
    const float sw = (hb.x - ha.x - LayoutScale(20.0f)) * 0.25f;
    for (int j = 0; j < 4; j++)
      dl->AddRectFilled(ImVec2(ha.x + LayoutScale(10.0f) + j * sw, hb.y - LayoutScale(3.5f)),
                        ImVec2(ha.x + LayoutScale(10.0f) + (j + 1) * sw, hb.y - LayoutScale(1.0f)),
                        ImGuiFullscreen::AnniversaryColors[j]);
  }
  else
  {
    const ImU32 pill_fill = s_focus_zone == FocusZone::TopNav
                              ? Ink(UISecondaryStrongColor)
                              : Ink(ImGuiFullscreen::ModAlpha(UISecondaryStrongColor, dark ? 0.85f : 0.90f));
    if (s_focus_zone == FocusZone::TopNav)
      dl->AddRectFilled(ha - LayoutScale(2, 2), hb + LayoutScale(2, 2),
                        IM_COL32(59, 130, 246, 56), hrad + LayoutScale(2));
    dl->AddRectFilled(ha, hb, pill_fill, hrad);
  }

  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < 5; i++)
  {
    const float sx = kStartX + i * kSlotW;
    const bool active = (i == active_page);
    ImGui::SetCursorScreenPos(Point(sx, kPillY + 3.0f));
    ImGui::PushID(i + 500);
    const bool clicked = ImGui::InvisibleButton("##topnav_slot", Point(kSlotW, kPillH - 6.0f));
    if (s_apply_zone_focus && s_focus_zone == FocusZone::TopNav && active)
    {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
    ImGui::PopID();

    if (!active && hovered)
      dl->AddRectFilled(Point(sx + 6, kPillY + 6), Point(sx + kSlotW - 6, kPillY + kPillH - 6),
                        Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLightColor, 0.72f)), hrad);

    const ImVec4 ic_col = active
      ? (anniversary ? UIPrimaryTextColor : ImVec4(1, 1, 1, 1))
      : (hovered ? UIBackgroundTextColor : UIDisabledColor);
    const float ic_px = LayoutScale(20.0f);
    ImFont* const f = g_large_font;
    const ImVec2 isz = f->CalcTextSizeA(ic_px, FLT_MAX, 0.0f, page_icons[i]);
    const float cx = LayoutScale(sx + kSlotW * 0.5f);
    const float cy = LayoutScale(kPillY + kPillH * 0.5f);
    dl->AddText(f, ic_px, ImVec2(std::floor(cx - isz.x * 0.5f + 0.5f), std::floor(cy - isz.y * 0.5f + 0.5f)),
                Ink(ic_col), page_icons[i]);

    if (clicked && !AnyOverlayActive())
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      DashboardPageTo(static_cast<DashboardPage>(i), false);
    }
  }
  ImGui::PopStyleColor();

  // Subtle top-right active destination label (helps first-time users immediately recognize each icon)
  const char* dest_name = page_names[active_page];
  const float r_px = LayoutScale(16.0f);
  ImFont* const rf = g_medium_font ? g_medium_font : g_large_font;
  const ImVec2 rsz = rf->CalcTextSizeA(r_px, FLT_MAX, 0.0f, dest_name);
  const float rx = LayoutScale(anniversary ? 1152.0f : 1246.0f) - rsz.x;
  dl->AddText(rf, r_px, ImVec2(std::floor(rx + 0.5f), std::floor(LayoutScale(30.0f) + 0.5f)),
              Ink(UIDisabledColor), dest_name);
}

void DrawDashboardFooter(bool home)
{
  if (ModalActive())
    return;
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  dl->AddLine(Point(28, 661), Point(1252, 661), Ink(ImGuiFullscreen::ModAlpha(UIBackgroundLineColor, 0.65f)),
              LayoutScale(1.0f));

  // Bottom-left realistic Nintendo Switch hardware controllers + player numbers
  NXUIAssets::DrawRealisticControllersBar(dl, LayoutScale(32.0f), LayoutScale(690.5f),
                                          Ink(UIBackgroundTextColor), Ink(UIDisabledColor), dark);
  if (anniversary)
    Stripes(dl, 1174, 662, 58);

  const bool library = s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents;
  const bool achievements = s_dashboard_page == DashboardPage::Achievements;
  const bool settings = s_dashboard_page == DashboardPage::Settings;
  const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
  const NXUIAssets::PromptIcon confirm_ic = swapped ? NXUIAssets::PromptIcon::B : NXUIAssets::PromptIcon::A;
  const NXUIAssets::PromptIcon cancel_ic = swapped ? NXUIAssets::PromptIcon::A : NXUIAssets::PromptIcon::B;

  std::vector<NXUIAssets::PromptItem> items;
  if (s_ctx.open)
  {
    items = {
      {cancel_ic, "Close"},
      {confirm_ic, "Select"},
    };
  }
  else if (home)
  {
    items = {
      {NXUIAssets::PromptIcon::Y, "Search"},
      {NXUIAssets::PromptIcon::X, "Options"},
      {NXUIAssets::PromptIcon::Plus, "Menu"},
      {cancel_ic, "Back"},
      {confirm_ic, "Play"},
    };
  }
  else if (library)
  {
    items = {
      {NXUIAssets::PromptIcon::Y, "Search"},
      {NXUIAssets::PromptIcon::X, "Options"},
      {NXUIAssets::PromptIcon::Plus, "Menu"},
      {cancel_ic, "Back"},
      {confirm_ic, "Play"},
    };
  }
  else if (achievements)
  {
    items = {
      {NXUIAssets::PromptIcon::Y, "Source"},
      {NXUIAssets::PromptIcon::Plus, "Menu"},
      {cancel_ic, "Back"},
      {confirm_ic, "Select"},
    };
  }
  else if (settings)
  {
    items = {
      {NXUIAssets::PromptIcon::Y, "Reset"},
      {NXUIAssets::PromptIcon::Plus, "Menu"},
      {cancel_ic, "Back"},
      {confirm_ic, "Select"},
    };
  }

  const float right_x = LayoutScale(anniversary ? 1154.0f : 1248.0f);
  const ImU32 prompt_fg = Ink(UIBackgroundTextColor);
  const int clicked = NXUIAssets::DrawPromptBar(items, right_x, LayoutScale(690.5f), 14.5f, 22.0f,
                                                false, prompt_fg, prompt_fg);
  if (clicked >= 0)
  {
    const char* lbl = items[clicked].label;
    if (std::strcmp(lbl, "Search") == 0) OpenDashboardSearch();
    else if (std::strcmp(lbl, "Menu") == 0) OpenDashboardOptions();
    else if (std::strcmp(lbl, "Source") == 0) OpenTrophySourceMenu();
    else if (std::strcmp(lbl, "Reset") == 0) OpenSettingsResetDialog();
    else if (std::strcmp(lbl, "Close") == 0) CloseDiscContextMenu(true);
    else if (std::strcmp(lbl, "Options") == 0 && !s_selected_path.empty())
    {
      auto lock = GameList::GetLock();
      if (const auto* e = GameList::GetEntryForPath(s_selected_path.c_str()))
        OpenDiscContextMenu(*e, ImVec2(640, 360), 68.0f, s_focus_zone);
    }
    else if (std::strcmp(lbl, "Back") == 0)
    {
      if (achievements && s_trophy_game) { s_trophy_game = 0; EnterZone(FocusZone::TrophyList, true); }
      else if (settings && s_nx_card) CloseNXCard();
      else if (s_focus_zone != FocusZone::TopNav) EnterZone(FocusZone::TopNav);
      else if (home) { s_current_main_window = MainWindowType::Exit; QueueResetFocus(); }
      else DashboardPageTo(DashboardPage::Home, false);
    }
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
    DashboardPageTo(DashboardPage::Library, true);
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
  OpenAnchoredChoiceDialog("Filter", ImRect(Point(946, 114), Point(1086, 148)), false, std::move(choices), [](s32 i, const std::string&, bool) {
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
  OpenAnchoredChoiceDialog("Sort", ImRect(Point(784, 114), Point(934, 148)), false, std::move(choices), [reverse](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    if (i < 0) return;
    if (i == 8) Host::SetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", !reverse);
    else Host::SetBaseIntSettingValue("Main", "FullscreenUIGameSort", i);
    SetSettingsChanged(nullptr);
    s_index_dirty = true;
  });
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
  const float fsize = LayoutScale(13.5f);
  const ImVec2 ts = font->CalcTextSizeA(fsize, FLT_MAX, 0.0f, text);
  const float pad_x = LayoutScale(8.0f);
  const float bw = ts.x + pad_x * 2.0f;
  const float bh = LayoutScale(22.0f);
  const ImVec2 a = SnapPoint(x, y);
  const ImVec2 b(std::floor(a.x + bw + 0.5f), std::floor(a.y + bh + 0.5f));
  dl->AddRectFilled(a, b, Ink(UIPrimaryDarkColor), LayoutScale(6));
  dl->AddRect(a, b, Ink(UIPrimaryLineColor), LayoutScale(6));
  dl->AddText(font, fsize, ImVec2(std::floor(a.x + pad_x + 0.5f), std::floor(a.y + (bh - ts.y) * 0.5f + 0.5f)),
              Ink(UIPrimaryTextColor), text);
  if (out_width)
    *out_width = (b.x - a.x) / LayoutScale(1.0f);
}

void DrawGameStatusRow(float x, float y, const GameList::Entry& entry)
{
  auto* dl = ImGui::GetWindowDrawList();
  const auto seconds = std::max<std::time_t>(0, entry.total_played_time);
  const std::string time_str = fmt::format(ICON_FA_CLOCK "  {:02}:{:02}:{:02}",
                                           seconds / 3600, seconds / 60 % 60, seconds % 60);
  Label(x, y + 2, 74, 15.0f, ICON_FA_COMPACT_DISC "  PS1", UIPrimaryTextColor);
  float rw = 0.0f;
  DrawRegionBadge(dl, x + 76.0f, y, Settings::GetDiscRegionName(entry.region), &rw);
  Label(x + 92.0f + rw, y + 2, 160, 15.0f, time_str.c_str(), UIDisabledColor);
}

float DiscLaunchAngle(const std::string& path)
{
  if (s_launching_path != path)
    return 0.0f;
  // Smooth accelerating spin (~2.5 revolutions in 0.42s)
  const float u = std::clamp(s_launch_timer / kLaunchSpinDuration, 0.0f, 1.0f);
  return u * u * 16.0f;
}

float DiscLaunchScale(const std::string& path)
{
  if (s_launching_path != path)
    return 1.0f;
  const float u = std::clamp(s_launch_timer / kLaunchSpinDuration, 0.0f, 1.0f);
  return 1.0f + 0.14f * std::sin(u * 1.5707963f);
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
  const ImVec2 a = Point(680, 82), b = Point(1220, 306);
  const float ratio = ((b.x - a.x) / (b.y - a.y)) * image->GetHeight() / image->GetWidth();
  const ImVec2 uv_span(std::min(1.0f, ratio), std::min(1.0f, 1.0f / ratio));
  const ImVec2 uv0(0.5f - uv_span.x * 0.5f, 0.5f - uv_span.y * 0.5f);
  const ImVec2 uv1(0.5f + uv_span.x * 0.5f, 0.5f + uv_span.y * 0.5f);
  auto* dl = ImGui::GetWindowDrawList();
  // Smooth vertex-alpha image fade (zero seam against translucent UIPrimaryColor on ALL 3 themes)
  const float r = LayoutScale(20.0f);
  const ImVec2 pa = a;
  const ImVec2 pb = b;
  const int v0_idx = dl->VtxBuffer.Size;
  dl->AddImageRounded(image, pa, pb, uv0, uv1, IM_COL32(255, 255, 255, 200), r, ImDrawFlags_RoundCornersRight);
  const int v1_idx = dl->VtxBuffer.Size;
  const float span_x = std::max(1.0f, pb.x - pa.x);
  for (int vi = v0_idx; vi < v1_idx; vi++)
  {
    ImDrawVert& v = dl->VtxBuffer[vi];
    const float t = std::clamp((v.pos.x - pa.x) / (span_x * 0.72f), 0.0f, 1.0f);
    const float ease = t * t * (3.0f - 2.0f * t);
    const u32 alpha = static_cast<u32>(ease * (s_theme == NXTheme::Dark ? 195.0f : 175.0f));
    v.col = (v.col & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
  }
}

// Compact animated contextual Game Options tab rendered beside selected disc (sketch #1).
void DrawDiscContextMenu()
{
  if (!s_ctx.open)
    return;

  if (s_reduce_animations)
    s_ctx.open_t = 1.0f;
  else
    s_ctx.open_t = std::min(1.0f, s_ctx.open_t + ImGui::GetIO().DeltaTime * 11.0f);
  const float ease = 1.0f - (1.0f - s_ctx.open_t) * (1.0f - s_ctx.open_t) * (1.0f - s_ctx.open_t);

  GameList::Entry e_copy;
  bool found_entry = false;
  {
    const auto lock = GameList::GetLock();
    if (const GameList::Entry* entry = GameList::GetEntryForPath(s_ctx.path.c_str()))
    {
      e_copy = *entry;
      found_entry = true;
    }
  }
  if (!found_entry)
  {
    CloseDiscContextMenu(true);
    return;
  }

  const bool can_resume = CanResume(e_copy);
  const bool has_serial = !e_copy.serial.empty();
  const bool is_fav = InList(s_favorites, e_copy.path);
  const std::string clean_title = CleanDisplayTitle(e_copy.title);

  struct CtxAction { const char* icon; const char* label; int id; bool enabled; };
  std::vector<CtxAction> actions;
  actions.push_back({ICON_FA_PLAY, "Play", 0, true});
  if (can_resume)
    actions.push_back({ICON_FA_PLAY, "Resume State", 1, true});
  actions.push_back({ICON_FA_SAVE, "Save States / More...", 2, true});
  actions.push_back({ICON_FA_COG, "Per-Game Settings", 3, has_serial});
  actions.push_back({ICON_FA_WRENCH, "Mods & Cheats", 4, true});
  actions.push_back({ICON_FA_TROPHY, "Achievements", 5, true});
  actions.push_back({ICON_FA_STAR, is_fav ? "Remove Favorite" : "Add to Favorites", 6, true});
  actions.push_back({ICON_FA_IMAGE, "Artwork & Disc Art", 7, true});
  actions.push_back({ICON_FA_HOME, "HOME Forwarder", 8, true});
  actions.push_back({ICON_FA_INFO_CIRCLE, "Game Info", 9, true});

  const int n = static_cast<int>(actions.size());
  s_ctx.focus_idx = std::clamp(s_ctx.focus_idx, 0, n - 1);

  const float w = 274.0f;
  const float header_h = 46.0f;
  const float item_h = 34.0f;
  const float h = header_h + n * (item_h + 2.0f) + 14.0f;

  // Place cleanly beside selected disc (prefer right side, flip left if near right edge)
  float px = s_ctx.disc_center.x + s_ctx.disc_radius + 18.0f;
  if (px + w > 1236.0f)
    px = s_ctx.disc_center.x - s_ctx.disc_radius - 18.0f - w;
  px = std::clamp(px, 44.0f, 1236.0f - w);
  float py = s_ctx.disc_center.y - h * 0.45f;
  py = std::clamp(py, 118.0f, 648.0f - h);
  const float slide_x = (1.0f - ease) * (px >= s_ctx.disc_center.x ? -12.0f : 12.0f);

  const bool can_input = !ModalActive() && ImGui::GetFrameCount() > s_ctx.open_frame;
  int invoke_id = -1;
  if (can_input)
  {
    if (WantsToCloseMenu() || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
    {
      CloseDiscContextMenu(true);
      return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) ||
        ImGui::IsKeyPressed(ImGuiKey_UpArrow))
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      s_ctx.focus_idx = (s_ctx.focus_idx + n - 1) % n;
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) ||
             ImGui::IsKeyPressed(ImGuiKey_DownArrow))
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      s_ctx.focus_idx = (s_ctx.focus_idx + 1) % n;
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false))
    {
      if (actions[s_ctx.focus_idx].enabled)
        invoke_id = actions[s_ctx.focus_idx].id;
    }
  }

  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const ImVec2 a = Point(px + slide_x, py);
  const ImVec2 b = Point(px + slide_x + w, py + h);
  const float rad = LayoutScale(16.0f);

  // Tap outside to dismiss
  if (can_input && ImGui::IsMouseClicked(0))
  {
    const ImVec2 mp = ImGui::GetIO().MousePos;
    if (mp.x < a.x || mp.x > b.x || mp.y < a.y || mp.y > b.y)
    {
      CloseDiscContextMenu(true);
      return;
    }
  }

  // Soft shadow + frosted contextual tab surface
  dl->AddRectFilled(a + LayoutScale(0, 10), b + LayoutScale(0, 10),
                    IM_COL32(0, 0, 0, static_cast<int>((dark ? 155 : 54) * ease)), rad);
  ImVec4 bg = ImGuiFullscreen::UIPopupBackgroundColor;
  bg.w *= ease;
  dl->AddRectFilled(a, b, Ink(bg), rad);
  ImVec4 bd = UITextHighlightColor;
  bd.w = 0.50f * ease;
  dl->AddRect(a, b, Ink(bd), rad, 0, LayoutScale(1.4f));

  // Header
  ImFont* const hf = g_medium_font ? g_medium_font : g_large_font;
  const float hfs = LayoutScale(16.0f);
  dl->PushClipRect(Point(px + slide_x + 14, py + 10), Point(px + slide_x + w - 14, py + 38), true);
  dl->AddText(hf, hfs, Point(px + slide_x + 16, py + 13), Ink(ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, ease)),
              clean_title.c_str());
  dl->PopClipRect();
  dl->AddLine(Point(px + slide_x + 14, py + header_h - 4), Point(px + slide_x + w - 14, py + header_h - 4),
              Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLineColor, ease)));

  // Action rows (full touch + controller support)
  for (int i = 0; i < n; i++)
  {
    const float ry = py + header_h + 4 + i * (item_h + 2.0f);
    const ImVec2 ra = Point(px + slide_x + 8, ry);
    const ImVec2 rb = Point(px + slide_x + w - 8, ry + item_h);
    const bool hovered = can_input && ImGui::IsMouseHoveringRect(ra, rb, false);
    if (hovered)
      s_ctx.focus_idx = i;
    const bool sel = (s_ctx.focus_idx == i) && actions[i].enabled;
    if (sel)
    {
      dl->AddRectFilled(ra, rb, Ink(ImGuiFullscreen::ModAlpha(UISecondaryStrongColor, (s_theme == NXTheme::Anniversary ? 0.25f : 0.92f) * ease)),
                        LayoutScale(9.0f));
    }
    const ImVec4 tcol = !actions[i].enabled ? UIDisabledColor
      : (sel && s_theme != NXTheme::Anniversary ? ImVec4(1, 1, 1, ease)
                                                : ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, ease));
    dl->AddText(hf, LayoutScale(14.5f), Point(px + slide_x + 18, ry + 8), Ink(tcol), actions[i].icon);
    dl->AddText(hf, LayoutScale(14.5f), Point(px + slide_x + 44, ry + 8), Ink(tcol), actions[i].label);

    if (can_input && hovered && ImGui::IsMouseReleased(0) && actions[i].enabled)
      invoke_id = actions[i].id;
  }

  if (invoke_id >= 0)
  {
    CloseDiscContextMenu(false);
    switch (invoke_id)
    {
      case 0: StartDiscLaunch(e_copy.path); break;
      case 1: ResumeEntry(e_copy); break;
      case 2: HandleGameListOptions(&e_copy); break;
      case 3: SwitchToGameSettings(&e_copy); break;
      case 4: OpenNXCheatManagerModal(e_copy.serial, e_copy.title, clean_title, false); break;
      case 5: DashboardPageTo(DashboardPage::Achievements, true); break;
      case 6:
        ToggleMembership("GameList", "NXFavorites", e_copy.path, s_favorites);
        EnterZone(s_ctx.return_zone, false);
        break;
      case 7: OpenNXArtworkModal(e_copy); break;
      case 8: OpenNXForwarderModal(e_copy.path, e_copy.serial, clean_title, GameList::GetCoverImagePathForEntry(&e_copy)); break;
      case 9:
      {
        std::string info = Metadata(e_copy);
        if (!e_copy.serial.empty()) info += "\nSerial: " + e_copy.serial;
        if (const auto* game = GameDatabase::GetEntryForSerial(e_copy.serial); game && game->max_players)
          info += fmt::format("\nPlayers: {}-{}", std::max<unsigned>(1, game->min_players), game->max_players);
        if (!e_copy.disc_set_name.empty() && e_copy.disc_set_index >= 0)
          info += fmt::format("\n{} | Disc {}", e_copy.disc_set_name, e_copy.disc_set_index + 1);
        info += "\n" + e_copy.path;
        ImGuiFullscreen::OpenInfoMessageDialog(clean_title, std::move(info));
        break;
      }
    }
  }
}

void DrawDiscShelf(const char* id, const std::vector<const GameList::Entry*>& entries, float y, const char* empty,
                   FocusZone zone, int& zone_idx)
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const ImU32 glow = Ink(UITextHighlightColor);
  dl->AddRectFilled(Point(64, y + 4), Point(68, y + 20), Ink(UISecondaryStrongColor), LayoutScale(2));
  Label(78, y, 900, 20, id, UIBackgroundTextColor);
  if (entries.empty()) { Label(78, y + 44, 940, 15.5f, empty, UIDisabledColor); return; }

  const int n = static_cast<int>(entries.size());
  zone_idx = std::clamp(zone_idx, 0, n - 1);

  ImGui::SetCursorScreenPos(Point(60, y + 24));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(5.0f));
  ImGui::BeginChild(id, Point(1160, 146), 0, ImGuiWindowFlags_HorizontalScrollbar);
  const float stride = LayoutScale(142.0f);
  if (s_scroll_to_zone_item && s_focus_zone == zone)
  {
    const float item_l = zone_idx * stride;
    const float item_r = item_l + LayoutScale(132.0f);
    const float sx = ImGui::GetScrollX();
    const float ww = ImGui::GetWindowWidth();
    if (item_l < sx)
      ImGui::SetScrollX(std::max(0.0f, item_l - LayoutScale(12)));
    else if (item_r > sx + ww)
      ImGui::SetScrollX(std::min(ImGui::GetScrollMaxX(), item_r - ww + LayoutScale(12)));
    s_scroll_to_zone_item = false;
  }

  const size_t first = static_cast<size_t>(std::max(0.f, ImGui::GetScrollX() / stride - 2));
  const size_t end = std::min(entries.size(), static_cast<size_t>((ImGui::GetScrollX() + ImGui::GetWindowWidth()) / stride) + 2);
  auto* cdl = ImGui::GetWindowDrawList();
  for (size_t i = first; i < end; i++)
  {
    const auto* e = entries[i];
    ImGui::SetCursorPos({i * stride + LayoutScale(6), LayoutScale(2)});
    ImGui::PushID(e->path.c_str());
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 sz = Point(126, 136);
    const bool clicked = ImGui::InvisibleButton("##disc_shelf", sz);
    if (s_apply_zone_focus && s_focus_zone == zone && static_cast<int>(i) == zone_idx)
    {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
    const bool sel = (s_focus_zone == zone && static_cast<int>(i) == zone_idx) || hovered;
    const float r_base = 42.0f;
    const float r_draw = (sel ? 47.0f : r_base) * DiscLaunchScale(e->path);
    const ImVec2 center(p.x + sz.x * 0.5f, p.y + LayoutScale(49.0f));
    NXUIAssets::DrawTexturedDisc(cdl, GetDiscTexture(e), center, LayoutScale(r_draw), DiscLaunchAngle(e->path),
                                 IM_COL32_WHITE, sel, dark, glow, InList(s_favorites, e->path));

    const std::string ct = CleanDisplayTitle(e->title);
    CenteredLabelScreen(cdl, center.x, p.y + LayoutScale(101.0f), sz.x - LayoutScale(6.0f), 11.8f, ct.c_str(),
                        sel ? UIPrimaryTextColor : UIDisabledColor, 2);

    if (sel && !AnyOverlayActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
      OpenDiscContextMenu(*e, ImGuiFullscreen::LayoutUnscale(center), r_draw, zone);
    if (clicked && !AnyOverlayActive())
    {
      const bool was_sel = (s_focus_zone == zone && static_cast<int>(i) == zone_idx);
      s_focus_zone = zone;
      zone_idx = static_cast<int>(i);
      s_selected_path = e->path;
      if (IsGamepadInputSource() || was_sel)
        StartDiscLaunch(e->path);
    }
    ImGui::PopID();
  }
  ImGui::SetCursorPosX(std::max(0.f, entries.size() * stride - LayoutScale(10)));
  ImGui::Dummy({1, 1});
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

void DrawDashboardHome()
{
  const bool dark = s_theme == NXTheme::Dark;
  const bool has_recent = !s_recent.empty();
  const bool can_resume = has_recent && CanResume(*s_recent.front());
  if (has_recent)
    s_home_hero_idx = std::clamp(s_home_hero_idx, can_resume ? 0 : 1, 2);
  else
    s_home_hero_idx = std::clamp(s_home_hero_idx, 0, 1);

  if (s_focus_zone == FocusZone::HomeHero)
  {
    const int min_idx = (has_recent && !can_resume) ? 1 : 0;
    const int max_idx = has_recent ? 2 : 1;
    if (NavLeft() && s_home_hero_idx > min_idx) { s_home_hero_idx--; s_apply_zone_focus = true; }
    else if (NavRight() && s_home_hero_idx < max_idx) { s_home_hero_idx++; s_apply_zone_focus = true; }
    else if (NavUp()) EnterZone(FocusZone::TopNav);
    else if (NavDown())
    {
      if (!s_recent.empty()) EnterZone(FocusZone::HomeRecent, true);
      else if (!s_starred.empty()) EnterZone(FocusZone::HomeFavorites, true);
    }
  }
  else if (s_focus_zone == FocusZone::HomeRecent)
  {
    if (s_recent.empty()) EnterZone(FocusZone::HomeHero);
    else if (NavLeft() && s_home_recent_idx > 0) { s_home_recent_idx--; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavRight() && s_home_recent_idx + 1 < static_cast<int>(s_recent.size())) { s_home_recent_idx++; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavUp()) EnterZone(FocusZone::HomeHero);
    else if (NavDown() && !s_starred.empty()) EnterZone(FocusZone::HomeFavorites, true);
  }
  else if (s_focus_zone == FocusZone::HomeFavorites)
  {
    if (s_starred.empty()) EnterZone(!s_recent.empty() ? FocusZone::HomeRecent : FocusZone::HomeHero, true);
    else if (NavLeft() && s_home_fav_idx > 0) { s_home_fav_idx--; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavRight() && s_home_fav_idx + 1 < static_cast<int>(s_starred.size())) { s_home_fav_idx++; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavUp()) EnterZone(!s_recent.empty() ? FocusZone::HomeRecent : FocusZone::HomeHero, true);
  }

  Panel(60, 82, 1160, 224, 20.0f, true);
  if (has_recent)
  {
    const auto& e = *s_recent.front();
    DrawFeaturedBackdrop(e);
    const ImVec2 hcenter = Point(182, 194);
    const float hr = 82.0f * DiscLaunchScale(e.path);
    NXUIAssets::DrawTexturedDisc(ImGui::GetWindowDrawList(), GetDiscTexture(&e), hcenter, LayoutScale(hr),
                                 DiscLaunchAngle(e.path), IM_COL32_WHITE,
                                 s_focus_zone == FocusZone::HomeHero, dark, Ink(UITextHighlightColor),
                                 InList(s_favorites, e.path));

    const std::string ct = CleanDisplayTitle(e.title);
    Label(298, 112, 740, 30, ct.c_str(), UIPrimaryTextColor);
    Label(298, 150, 740, 15.5f, Metadata(e).c_str(), UIDisabledColor);
    DrawGameStatusRow(298, 182, e);

    if (Control("hero_resume", ICON_FA_PLAY "   Resume", 298, 224, 156, 40, can_resume, can_resume, true, 15.5f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 0))
    { s_focus_zone = FocusZone::HomeHero; s_home_hero_idx = 0; ResumeEntry(e); }
    if (Control("hero_play", ICON_FA_PLAY "   Play", 468, 224, 148, 40, !can_resume, true, true, 15.5f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 1))
    { s_focus_zone = FocusZone::HomeHero; s_home_hero_idx = 1; StartDiscLaunch(e.path); }
    if (Control("hero_opts", ICON_FA_SLIDERS_H "   Options", 630, 224, 142, 40, false, true, true, 15.5f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 2))
    { OpenDiscContextMenu(e, ImVec2(182, 194), 82.0f, FocusZone::HomeHero); }

    if (s_focus_zone == FocusZone::HomeHero && !AnyOverlayActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
      OpenDiscContextMenu(e, ImVec2(182, 194), 82.0f, FocusZone::HomeHero);
  }
  else
  {
    const ImVec2 hcenter = Point(182, 194);
    NXUIAssets::DrawTexturedDisc(ImGui::GetWindowDrawList(), nullptr, hcenter, LayoutScale(78.0f), 0.0f,
                                 IM_COL32_WHITE, false, dark, Ink(UITextHighlightColor), false);
    Label(298, 128, 860, 30, "Welcome to DuckStation-NX", UIPrimaryTextColor);
    Label(298, 168, 840, 17, "Scan your PlayStation discs in Manage Games to begin.", UIDisabledColor);
    if (Control("open_lib", "Open Library", 298, 222, 176, 42, true, true, true, 15.5f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 0))
      DashboardPageTo(DashboardPage::Library, true);
    if (Control("open_setup", "Manage Games", 488, 222, 180, 42, false, true, true, 15.5f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 1))
      OpenLibrarySetup();
  }

  DrawDiscShelf("Recently Played", s_recent, 326, "Play a game to populate your recent discs.", FocusZone::HomeRecent, s_home_recent_idx);
  DrawDiscShelf("Favorites", s_starred, 492, "Open a disc's Options (X) to add it to Favorites.", FocusZone::HomeFavorites, s_home_fav_idx);
}

// Disc-based full-width Library & Recents (sketches #1 & #3) — NO permanent right inspector panel!
void DrawDashboardLibrary(bool recents)
{
  const bool dark = s_theme == NXTheme::Dark;
  const auto& entries = recents ? s_recent : s_visible;
  constexpr int cols = 5;
  const int n = static_cast<int>(entries.size());
  const int max_tb = recents ? 0 : 2;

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

  if (s_focus_zone == FocusZone::LibToolbar)
  {
    s_lib_toolbar_idx = std::clamp(s_lib_toolbar_idx, 0, max_tb);
    if (NavLeft() && s_lib_toolbar_idx > 0) { s_lib_toolbar_idx--; s_apply_zone_focus = true; }
    else if (NavRight() && s_lib_toolbar_idx < max_tb) { s_lib_toolbar_idx++; s_apply_zone_focus = true; }
    else if (NavUp()) EnterZone(FocusZone::TopNav);
    else if (NavDown()) EnterZone(FocusZone::LibGrid, true);
  }
  else if (s_focus_zone == FocusZone::LibGrid)
  {
    if (entries.empty())
    {
      if (NavLeft() && s_lib_grid_idx > 0) { s_lib_grid_idx--; s_apply_zone_focus = true; }
      else if (NavRight() && !recents && s_lib_grid_idx == 0) { s_lib_grid_idx = 1; s_apply_zone_focus = true; }
      else if (NavUp()) EnterZone(FocusZone::LibToolbar);
    }
    else
    {
      if (NavUp())
      {
        if (s_lib_grid_idx >= cols) { s_lib_grid_idx -= cols; s_selected_path = entries[s_lib_grid_idx]->path; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
        else EnterZone(FocusZone::LibToolbar);
      }
      else if (NavDown())
      {
        if (s_lib_grid_idx + cols < n) { s_lib_grid_idx += cols; s_selected_path = entries[s_lib_grid_idx]->path; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
        else if ((s_lib_grid_idx / cols) < ((n - 1) / cols)) { s_lib_grid_idx = n - 1; s_selected_path = entries[s_lib_grid_idx]->path; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
      }
      else if (NavLeft() && (s_lib_grid_idx % cols) > 0)
      {
        s_lib_grid_idx--; s_selected_path = entries[s_lib_grid_idx]->path; s_scroll_to_zone_item = true; s_apply_zone_focus = true;
      }
      else if (NavRight() && (s_lib_grid_idx % cols) < (cols - 1) && (s_lib_grid_idx + 1 < n))
      {
        s_lib_grid_idx++; s_selected_path = entries[s_lib_grid_idx]->path; s_scroll_to_zone_item = true; s_apply_zone_focus = true;
      }
    }
  }

  // Minimalist slim top header row (y=78..114)
  Label(62, 82, 340, 25, recents ? "Recents" : "Library", UIBackgroundTextColor);
  const std::string cnt_str = fmt::format("{} {}", n, n == 1 ? "disc" : "discs");
  Label(recents ? 174.0f : 168.0f, 89, 200, 15, cnt_str.c_str(), UIDisabledColor);

  const auto tb_focus = [](int idx) {
    return s_apply_zone_focus && s_focus_zone == FocusZone::LibToolbar && s_lib_toolbar_idx == idx;
  };
  if (!recents)
  {
    const int sort = std::clamp(Host::GetBaseIntSettingValue("Main", "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT), 0, 7);
    const bool reversed = Host::GetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", false);
    const char* sort_name = sort == 2 ? (reversed ? "Title (Z-A)" : "Title (A-Z)") : sort_names[sort];
    if (Control("sort", sort_name, 784, 80, 150, 34, false, true, false, 14.0f, 17.0f, tb_focus(0)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 0; OpenDashboardSort(); }
    Label(914, 88, 14, 13, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    if (Control("filter", s_collection.empty() ? filter_names[s_filter] : s_collection.c_str(),
                946, 80, 140, 34, false, true, false, 14.0f, 17.0f, tb_focus(1)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 1; OpenDashboardFilter(); }
    Label(1066, 88, 14, 13, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    if (Control("search", s_search.empty() ? ICON_FA_SEARCH "  Search..." : s_search.c_str(),
                1098, 80, 124, 34, false, true, false, 14.0f, 17.0f, tb_focus(2)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 2; OpenDashboardSearch(); }
  }
  else
  {
    if (Control("open_all", ICON_FA_GAMEPAD "  All Discs", 1072, 80, 150, 34, false, true, true, 14.0f, 17.0f, tb_focus(0)))
      DashboardPageTo(DashboardPage::Library, true);
  }

  if (entries.empty())
  {
    Panel(60, 134, 1160, 180, 18.0f);
    Label(92, 166, 900, 22, recents ? "No recently played discs yet" : "No PlayStation discs match your filter", UIPrimaryTextColor);
    if (Control("manage", "Manage Games", 92, 222, 182, 40, true, true, true, 15.5f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && s_lib_grid_idx == 0))
      OpenLibrarySetup();
    if (!recents && Control("reset", "Clear Search & Filters", 288, 222, 212, 40, false, true, true, 15.5f, 10.0f,
                            s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && s_lib_grid_idx == 1))
    { s_search.clear(); s_filter = 0; s_collection.clear(); s_index_dirty = true; }
    return;
  }

  // Full-width transparent disc canvas (NO boxy card around the grid — clean floating discs!)
  ImGui::SetCursorScreenPos(Point(44, 124));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
  ImGui::BeginChild(recents ? "recent-discs" : "library-discs", Point(1192, 526), 0, ImGuiWindowFlags_NoBackground);
  const float cell_w = ImGui::GetContentRegionAvail().x / cols;
  const float cell_h = LayoutScale(216.0f);
  const float row_stride = cell_h + LayoutScale(8.0f);

  if (s_scroll_to_zone_item && s_focus_zone == FocusZone::LibGrid)
  {
    const int target_row = s_lib_grid_idx / cols;
    const float item_top = target_row * row_stride;
    const float item_bot = item_top + cell_h;
    const float sy = ImGui::GetScrollY();
    const float wh = ImGui::GetWindowHeight();
    if (item_top < sy)
      ImGui::SetScrollY(std::max(0.0f, item_top - LayoutScale(6)));
    else if (item_bot > sy + wh)
      ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), item_bot - wh + LayoutScale(6)));
    s_scroll_to_zone_item = false;
  }

  auto* cdl = ImGui::GetWindowDrawList();
  const ImU32 glow = Ink(UITextHighlightColor);
  ImGuiListClipper clip;
  clip.Begin((n + cols - 1) / cols, row_stride);
  while (clip.Step())
  {
    for (int row = clip.DisplayStart; row < clip.DisplayEnd; row++)
    {
      for (int c = 0; c < cols; c++)
      {
        const int idx = row * cols + c;
        if (idx >= n) break;
        if (c) ImGui::SameLine(0, 0);
        const auto* e = entries[idx];
        const bool was_selected = (e->path == s_selected_path);
        ImGui::PushID(e->path.c_str());
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton("##disc_btn", ImVec2(cell_w, cell_h));
        if (s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && idx == s_lib_grid_idx)
        {
          FocusDashboardItem();
          s_apply_zone_focus = false;
        }
        const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
        const bool focused_disc = (s_focus_zone == FocusZone::LibGrid && was_selected) || hovered;
        const bool launching = (s_launching_path == e->path);

        const float r_draw = (focused_disc ? 74.0f : 65.0f) * DiscLaunchScale(e->path);
        const ImVec2 center(p.x + cell_w * 0.5f, p.y + LayoutScale(92.0f));
        NXUIAssets::DrawTexturedDisc(cdl, GetDiscTexture(e), center, LayoutScale(r_draw), DiscLaunchAngle(e->path),
                                     IM_COL32_WHITE, focused_disc || launching, dark, glow,
                                     InList(s_favorites, e->path));

        const std::string ct = CleanDisplayTitle(e->title);
        CenteredLabelScreen(cdl, center.x, p.y + LayoutScale(174.0f), cell_w - LayoutScale(18.0f), 14.0f, ct.c_str(),
                            (focused_disc || was_selected) ? UIPrimaryTextColor : UIDisabledColor, 2);

        // Open compact contextual panel directly beside selected disc on X
        if (!AnyOverlayActive() && was_selected && s_focus_zone == FocusZone::LibGrid &&
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
        {
          OpenDiscContextMenu(*e, ImGuiFullscreen::LayoutUnscale(center), r_draw, FocusZone::LibGrid);
        }

        if (clicked && !AnyOverlayActive())
        {
          s_focus_zone = FocusZone::LibGrid;
          s_lib_grid_idx = idx;
          s_selected_path = e->path;
          if (IsGamepadInputSource() || was_selected)
            StartDiscLaunch(e->path);
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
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
        "Switch between Dark (OLED), Light Grey, and 30th Anniversary.",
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
  if (DrawToggleSetting(bsi, ICON_FA_MAGIC "  Reduce Animations", "Minimize fades, spinning, and floating symbols.",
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

  // Left frosted category rail beneath centered Top Pill Nav (x=54..294)
  Panel(54, 78, 240, 570, 18.0f, true);
  auto SetSettingsCategory = [](int cat) {
    if (s_settings_category == cat)
      return;
    if (s_settings_category == 4)
      CloseNXCard();
    s_settings_category = cat;
    s_cat_fade = s_reduce_animations ? 1.0f : 0.25f;
  };
  if (s_focus_zone != FocusZone::TopNav && s_focus_zone != FocusZone::SettingsCats &&
      s_focus_zone != FocusZone::SettingsContent)
    s_focus_zone = FocusZone::SettingsCats;
  s_settings_category = std::clamp(s_settings_category, 0, static_cast<int>(std::size(categories)) - 1);
  if (s_focus_zone == FocusZone::SettingsCats) {
    int cat = s_settings_category;
    if (NavDown()) {
      cat = std::min(cat + 1, static_cast<int>(std::size(categories)) - 1);
      s_nav_consumed = true;
    } else if (NavUp()) {
      if (cat > 0) { cat--; s_nav_consumed = true; }
      else { EnterZone(FocusZone::TopNav); }
    }
    if (cat != s_settings_category) {
      SetSettingsCategory(cat);
      s_apply_zone_focus = true;
    } else if (NavRight() || (!AnyOverlayActive() && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
                                                      ImGui::IsKeyPressed(ImGuiKey_Enter, false)))) {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      EnterZone(FocusZone::SettingsContent);
    }
  }

  auto* dl = ImGui::GetWindowDrawList();
  const bool anniversary = s_theme == NXTheme::Anniversary;
  constexpr float kCatTop = 90.0f;
  constexpr float kCatStep = 54.6f;
  constexpr float kCatH = 44.0f;
  const float cat_target_y = kCatTop + s_settings_category * kCatStep;
  if (s_cat_pill_y < 0.0f || s_reduce_animations)
    s_cat_pill_y = cat_target_y;
  else
    s_cat_pill_y += (cat_target_y - s_cat_pill_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);

  DrawActivePill(dl, Point(64, s_cat_pill_y), Point(284, s_cat_pill_y + kCatH), 10.0f,
                 s_focus_zone == FocusZone::SettingsCats);

  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < static_cast<int>(std::size(categories)); i++) {
    const float y = kCatTop + i * kCatStep;
    const ImVec2 a = Point(64, y), b = Point(284, y + kCatH);
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(i);
    const bool clicked = ImGui::InvisibleButton("##cat", Point(220, kCatH));
    if (s_apply_zone_focus && s_focus_zone == FocusZone::SettingsCats && i == s_settings_category) {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
    const bool active = i == s_settings_category;
    const bool focused = (s_focus_zone == FocusZone::SettingsCats && active) || hovered;
    ImGui::PopID();

    if (!active && hovered) {
      dl->AddRectFilled(a, b, Ink(UIPrimaryLightColor), LayoutScale(10));
      dl->AddRect(a, b, Ink(UITextHighlightColor), LayoutScale(10), 0, LayoutScale(1.6f));
    }

    const ImVec4 tcol = (active && !anniversary && (s_focus_zone == FocusZone::SettingsCats || s_theme != NXTheme::Light))
      ? ImVec4(1, 1, 1, 1)
      : (active ? UIPrimaryTextColor : (focused ? UIBackgroundTextColor : UIDisabledColor));
    Label(82, y + 12, 26, 17.0f, categories[i].icon, tcol);
    Label(114, y + 13, 160, 16.0f, categories[i].name, tcol);
    if (clicked && !AnyOverlayActive()) {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      SetSettingsCategory(i);
      EnterZone(FocusZone::SettingsContent);
    }
  }
  ImGui::PopStyleColor();

  // Airy right Settings content panel with anchored dropdowns (sketch #2)
  Panel(310, 78, 916, 570, 18.0f, true);
  const auto& cat = categories[s_settings_category];
  Label(336, 94, 36, 26, cat.icon, UIPrimaryTextColor);
  Label(374, 90, 760, 23, cat.name, UIPrimaryTextColor);
  Label(374, 118, 800, 14.5f, cat.subtitle, UIDisabledColor);
  dl->AddLine(Point(332, 146), Point(1204, 146), Ink(UIPrimaryLineColor));

  static int s_prev_settings_category = -1;
  if (s_prev_settings_category != s_settings_category) {
    ImGui::SetNextWindowScroll(ImVec2(0.0f, s_settings_scroll[s_settings_category]));
    s_prev_settings_category = s_settings_category;
    s_reset_settings_nav = true;
    s_was_in_settings_content = false;
  }

  ImGui::SetCursorScreenPos(Point(324, 152));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  if (ImGui::BeginChild("settings-content", Point(888, 484), 0, 0)) {
    if (s_apply_zone_focus && s_focus_zone == FocusZone::SettingsContent) {
      s_apply_zone_focus = false;
      ImGuiWindow* win = ImGui::GetCurrentWindow();
      ImGui::FocusWindow(win);
      if (win->NavLastIds[0] == 0 || std::exchange(s_reset_settings_nav, false))
        ImGui::NavInitWindow(win, true);
      ImGuiFullscreen::ForceKeyNavEnabled();
      s_was_in_settings_content = true;
    }

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(0) && !AnyOverlayActive()) {
      s_focus_zone = FocusZone::SettingsContent;
      s_was_in_settings_content = true;
    }

    if (s_focus_zone == FocusZone::SettingsContent && !AnyOverlayActive()) {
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
    dl->AddRectFilled(Point(312, 148), Point(1224, 646), Ink(veil), LayoutScale(16));
  }
}

} // namespace

static bool RestoreDashboardPage()
{
  if (s_dashboard_page == DashboardPage::Home ||
      (s_current_main_window != MainWindowType::Settings && s_current_main_window != MainWindowType::GameListSettings))
    return false;
  DashboardPageTo(s_dashboard_page, s_dashboard_page == DashboardPage::Settings);
  if (s_dashboard_page == DashboardPage::Settings)
    s_settings_caches_ready = false;
  return true;
}

static void ResetDashboardMedia()
{
  s_featured_path.clear();
  s_featured_serial.clear();
  s_featured_texture.reset();
  s_resume_available.clear();
  s_disc_art_paths.clear();
  s_index_dirty = true;
}

void DrawSwitchShell(bool home)
{
  s_nav_consumed = false;

  // Advance spinning disc launch transition before booting authentic PS1 BIOS
  if (!s_launching_path.empty())
  {
    s_launch_timer += std::min(ImGui::GetIO().DeltaTime, 0.05f);
    if (s_launch_timer >= kLaunchSpinDuration)
    {
      const std::string target = std::move(s_launching_path);
      s_launching_path.clear();
      s_launch_timer = 0.0f;
      DoStartPath(target);
      return;
    }
  }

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
    if (elapsed < 1.65f && !skip)
    {
      splash_active = true;
      splash_overlay = std::clamp((elapsed - 1.25f) / 0.40f, 0.0f, 1.0f);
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
                                        (AnyOverlayActive() ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0);
    if (BeginFullscreenWindow(ImVec2(0, 0), ImGui::GetIO().DisplaySize, "nx-dashboard", UIBackgroundColor, 0, 0,
       dash_flags)) {
      if (ResetFocusHere() && s_dashboard_page == DashboardPage::Settings && s_was_in_settings_content &&
          !AnyOverlayActive()) {
        EnterZone(FocusZone::SettingsContent);
      }
      ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, LayoutScale(10));
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));

      DrawFullScreenAmbientSymbols();
      DrawTopNavBar();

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
        ImGui::GetWindowDrawList()->AddRectFilled(Point(0, 68), Point(1280, 658), Ink(veil));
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

      // Spin-to-launch subtle fade into authentic PS1 BIOS
      if (!s_launching_path.empty())
      {
        const float u = std::clamp(s_launch_timer / kLaunchSpinDuration, 0.0f, 1.0f);
        const int a = static_cast<int>(u * u * 230.0f);
        ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize,
                                                      IM_COL32(4, 6, 12, a));
      }

      if (!splash_active && !AnyOverlayActive() &&
          s_current_main_window == (home ? MainWindowType::Landing : MainWindowType::GameList)) {
        if (WantsToCloseMenu()) {
          if (s_dashboard_page == DashboardPage::Achievements && s_trophy_game) {
            s_trophy_game = 0;
            EnterZone(FocusZone::TrophyList, true);
          } else if (s_dashboard_page == DashboardPage::Settings && s_nx_card) {
            CloseNXCard();
          } else if (s_focus_zone == FocusZone::SettingsContent) {
            EnterZone(FocusZone::SettingsCats);
          } else if (s_focus_zone != FocusZone::TopNav) {
            EnterZone(FocusZone::TopNav);
          } else if (is_home) {
            s_current_main_window = MainWindowType::Exit;
            QueueResetFocus();
          } else {
            DashboardPageTo(DashboardPage::Home, false);
          }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) || ImGui::IsKeyPressed(ImGuiKey_F1, false))
          OpenDashboardOptions();
        else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false)) {
          if (is_home || s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents)
            OpenDashboardSearch();
          else if (s_dashboard_page == DashboardPage::Achievements) OpenTrophySourceMenu();
          else if (s_dashboard_page == DashboardPage::Settings) OpenSettingsResetDialog();
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) DoResume();
      }
    }
    EndFullscreenWindow();

    // Render compact contextual Game Options tab above dashboard layer
    DrawDiscContextMenu();
  }

  // Minimalistic disc-glow startup splash (skippable; authentic PS1 BIOS preserved on game launch)
  if (splash_active)
  {
    const float elapsed = static_cast<float>(ImGui::GetTime() - s_startup_time);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float in_t = std::clamp(elapsed / 0.40f, 0.0f, 1.0f);
    const float ease_in = 1.0f - (1.0f - in_t) * (1.0f - in_t) * (1.0f - in_t);
    const float ease_out = splash_overlay * splash_overlay * (3.0f - 2.0f * splash_overlay);
    const float bg_alpha = 1.0f - ease_out;
    const float alpha = ease_in * bg_alpha;
    const bool dark = s_theme == NXTheme::Dark;
    const int ba = static_cast<int>(255 * bg_alpha);
    const ImU32 bg_col = dark ? IM_COL32(10, 13, 20, ba)
                              : (s_theme == NXTheme::Anniversary ? IM_COL32(201, 202, 196, ba)
                                                                 : IM_COL32(216, 221, 229, ba));
    dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, bg_col);

    const ImVec2 center = Point(640.0f, 300.0f);
    const float disc_r = LayoutScale(62.0f + 16.0f * ease_in);
    const ImU32 glow_col = dark ? IM_COL32(59, 130, 246, static_cast<int>(210 * alpha))
                                : IM_COL32(30, 100, 218, static_cast<int>(190 * alpha));
    // Soft expanding circular disc ring
    dl->AddCircle(center, disc_r * 1.45f,
                  dark ? IM_COL32(96, 165, 250, static_cast<int>(38 * (1.0f - in_t * 0.5f) * bg_alpha))
                       : IM_COL32(30, 100, 218, static_cast<int>(34 * (1.0f - in_t * 0.5f) * bg_alpha)),
                  64, LayoutScale(1.4f));
    dl->AddCircle(center, disc_r, glow_col, 64, LayoutScale(2.2f));
    dl->AddCircle(center, disc_r * 0.28f, glow_col, 48, LayoutScale(1.4f));

    // Centered DuckStation emblem
    const float logo_r = LayoutScale(42.0f);
    dl->AddImage(s_app_icon_texture.get(), ImVec2(center.x - logo_r, center.y - logo_r),
                 ImVec2(center.x + logo_r, center.y + logo_r), {0, 0}, {1, 1},
                 IM_COL32(255, 255, 255, static_cast<int>(255 * alpha)));

    // Minimal wordmark
    const float px = LayoutScale(32.0f);
    const char* title = "DuckStation-NX";
    const ImVec2 tsz = g_large_font->CalcTextSizeA(px, FLT_MAX, 0.0f, title);
    dl->AddText(g_large_font, px,
                ImVec2(std::floor(center.x - tsz.x * 0.5f + 0.5f), std::floor(LayoutScale(402.0f) + 0.5f)),
                dark ? IM_COL32(243, 246, 252, static_cast<int>(255 * alpha))
                     : IM_COL32(22, 28, 38, static_cast<int>(255 * alpha)),
                title);
    const float spx = LayoutScale(15.5f);
    const char* sub = "PlayStation\xC2\xAE Emulator";
    ImFont* const sf = g_medium_font ? g_medium_font : g_large_font;
    const ImVec2 ssz = sf->CalcTextSizeA(spx, FLT_MAX, 0.0f, sub);
    dl->AddText(sf, spx,
                ImVec2(std::floor(center.x - ssz.x * 0.5f + 0.5f), std::floor(LayoutScale(446.0f) + 0.5f)),
                dark ? IM_COL32(142, 155, 181, static_cast<int>(230 * alpha))
                     : IM_COL32(88, 101, 120, static_cast<int>(230 * alpha)),
                sub);
  }
}

} // namespace FullscreenUI
