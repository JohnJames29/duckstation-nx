// SPDX-License-Identifier: GPL-3.0-or-later
// Polished Switch dashboard shell & views (from checkpoint 52b2250):
//   - L/R-only (or touch) enlarged floating rounded Top Pill Nav (D-pad never enters it)
//   - Unified ModalGuard exclusive input lockout & exact focus restoration
//   - Genuine continuous upward-drifting lava-lamp PlayStation symbol background
//   - Circular PS1 disc Library/Home/Recents with spin-to-launch & strong selection ring
//   - Compact contextual Game Options panel anchored beside selected disc (auto-flipping)
//   - Anchored + Menu popup above bottom-right prompt
//   - Enlarged typography, realistic Switch controllers, and official Kenney Switch prompts
namespace FullscreenUI {
namespace {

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

// Top Pill Nav is controlled strictly via L/R shoulder buttons or direct touch — never D-pad.
enum class FocusZone
{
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
NXDashboardNavigation::ModalGuard s_modal_guard;
NXDashboardNavigation::ModalGuard s_ctx_guard;
bool s_modal_blocked = false;
bool s_ctx_blocked = false;
NXLavaBackground s_lava_bg;
bool s_lp_available = false;
float s_lp_x = 0.0f, s_lp_y = 0.0f;
int s_filter = 0, s_previous_controller_count = -1;
bool s_index_dirty = true, s_dashboard_initialized = false;
bool s_post_game_reset = false;
int s_home_hero_idx = 0, s_home_recent_idx = 0, s_home_fav_idx = 0;
int s_lib_toolbar_idx = 0, s_lib_grid_idx = 0;
int s_settings_category = 0;
std::array<float, 11> s_settings_scroll{};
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
  ImVec2 disc_center{}; // virtual 1280x720
  float disc_radius = 68.0f;
  int focus_idx = 0;
  float open_t = 0.0f;
  FocusZone return_zone = FocusZone::LibGrid;
  std::string saved_selected_path;
  int saved_grid_idx = 0;
  float saved_scroll_y = -1.0f;
  bool restore_scroll = false;
};
DiscContextState s_ctx;

NXDashboardNavigation::HomeShowcaseState s_home_showcase;
std::unordered_map<std::string, std::string> s_disc_art_paths;
std::string s_featured_path, s_featured_serial, s_prev_featured_path;
std::unique_ptr<GPUTexture> s_featured_texture, s_prev_featured_texture;
float s_featured_tex_fade = 1.0f;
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
  return AreAnyDialogsOpen() || ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) || s_save_state_selector_open ||
         s_about_window_open || (s_input_binding_type != InputBindingInfo::Type::Unknown) ||
         IsNXCheatManagerOpen() || IsNXArtworkOrForwarderModalOpen() || Host::IsSwitchSoftwareKeyboardOpen();
}

bool AnyOverlayActive()
{
  return s_modal_blocked || s_ctx_blocked || s_ctx.open || !s_launching_path.empty();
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
  {
    s_selected_path = s_ctx.saved_selected_path;
    s_lib_grid_idx = s_ctx.saved_grid_idx;
    if (s_ctx.saved_scroll_y >= 0.0f)
      s_ctx.restore_scroll = true;
    EnterZone(ret, false);
  }
}

void OpenDiscContextMenu(const GameList::Entry& e, ImVec2 center_virtual, float radius_virtual, FocusZone ret_zone)
{
  s_ctx.saved_selected_path = s_selected_path;
  s_ctx.saved_grid_idx = s_lib_grid_idx;
  s_ctx.saved_scroll_y = -1.0f;
  s_ctx.restore_scroll = false;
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
  ImGui::NavMoveRequestCancel();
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

void FocusDefaultZoneForPage(DashboardPage page)
{
  if (page == DashboardPage::Home) EnterZone(FocusZone::HomeHero);
  else if (page == DashboardPage::Settings) EnterZone(FocusZone::SettingsCats);
  else if (page == DashboardPage::Achievements) EnterZone(FocusZone::TrophyList, true);
  else EnterZone(FocusZone::LibGrid, true);
}

void DashboardPageTo(DashboardPage page)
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
  FocusDefaultZoneForPage(page);
}

void OpenLibrarySetup()
{
  DashboardPageTo(DashboardPage::Settings);
  s_settings_category = 3; // Manage Games
}

void ManageCollections(const GameList::Entry* entry);
std::string Metadata(const GameList::Entry& e);

// Contextual "+ Menu" anchored right above the bottom-right "+ Menu" prompt (never a giant centered popup).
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
  OpenAnchoredChoiceDialog("Menu", ImRect(LayoutScale(930, 646), LayoutScale(1248, 654)), false, std::move(options),
                           [path](s32 i, const std::string&, bool) {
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
        GameList::Entry e_copy;
        bool ok = false;
        {
          const auto lock = GameList::GetLock();
          if (const auto* entry = GameList::GetEntryForPath(path.c_str()))
          {
            e_copy = *entry;
            ok = true;
          }
        }
        if (ok)
        {
          if (i == 6) HandleGameListOptions(&e_copy);
          else if (i == 7) ManageCollections(&e_copy);
          else
          {
            std::string info = Metadata(e_copy);
            if (!e_copy.serial.empty()) info += "\n" + e_copy.serial;
            if (const auto* game = GameDatabase::GetEntryForSerial(e_copy.serial); game && game->max_players)
              info += fmt::format("\nPlayers: {}-{}", std::max<unsigned>(1, game->min_players), game->max_players);
            if (!e_copy.disc_set_name.empty() && e_copy.disc_set_index >= 0)
              info += fmt::format("\n{} | Disc {}", e_copy.disc_set_name, e_copy.disc_set_index + 1);
            info += "\n" + e_copy.path;
            ImGuiFullscreen::OpenInfoMessageDialog(CleanDisplayTitle(e_copy.title), std::move(info));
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

ImFont* SwitchFontForSize(float size)
{
  return (size <= 20.5f && g_medium_font) ? g_medium_font : g_large_font;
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
  const float max_h = px * (max_lines == 1 ? 1.38f : 2.38f);
  const float ty = std::floor(y_px + 0.5f);
  dl->PushClipRect(ImVec2(std::floor(cx_px - max_w_px * 0.5f - 2.0f), ty - 2.0f),
                   ImVec2(std::floor(cx_px + max_w_px * 0.5f + 2.0f), ty + max_h), true);
  if (max_lines <= 1)
  {
    const ImVec2 ts = font->CalcTextSizeA(px, FLT_MAX, 0.0f, text);
    const float tx = std::floor(cx_px - std::min(ts.x, max_w_px) * 0.5f + 0.5f);
    dl->AddText(font, px, ImVec2(tx, ty), Ink(color), text);
  }
  else
  {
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

void Panel(float x, float y, float w, float h, float r = 18.0f, bool shadow = false)
{
  auto* dl = ImGui::GetWindowDrawList();
  const ImVec2 a = Point(x, y);
  const ImVec2 b = Point(x + w, y + h);
  const float rad = LayoutScale(r);
  if (shadow)
    dl->AddRectFilled(a + LayoutScale(0, 6), b + LayoutScale(0, 6),
                      IM_COL32(0, 0, 0, s_theme == NXTheme::Dark ? 92 : 28), rad);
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
             bool enabled = true, bool centered = false, float font_size = 17.0f, float rounding = 10.0f,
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
    const float rad = LayoutScale(rounding);
    if (focused || hovered)
      dl->AddRect(a - LayoutScale(1.5f, 1.5f), b + LayoutScale(1.5f, 1.5f),
                  Ink(ImGuiFullscreen::ModAlpha(UITextHighlightColor, 0.30f)), rad + LayoutScale(1.5f), 0,
                  LayoutScale(3.0f));
    dl->AddRectFilled(a, b, Ink(fill), rad);
    dl->AddRect(a, b, Ink((focused || hovered) ? UITextHighlightColor : UIPrimaryLineColor), rad, 0,
                LayoutScale((focused || hovered) ? 2.4f : 1.0f));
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
    Label(x + 14, y + (h - font_size) * 0.5f - 0.5f, w - 24, font_size, text, text_col);
  }
  return clicked;
}

void Stripes(ImDrawList* dl, float x, float top, float h)
{
  ImGuiFullscreen::DrawAnniversaryStripes(dl, Point(x, top), LayoutScale(h));
}

// Genuine continuous dynamic lava-lamp particle system (26 particles across 8 sectors).
// Calm, ultra-subtle multidirectional PlayStation symbol ambient background.
void DrawFullScreenAmbientSymbols()
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  if (dark)
  {
    const ImU32 glow_tr = IM_COL32(36, 78, 178, 16);
    const ImU32 glow_bl = IM_COL32(30, 62, 152, 14);
    const ImU32 zero = IM_COL32(10, 13, 20, 0);
    dl->AddRectFilledMultiColor(Point(580, 0), Point(1280, 420), zero, glow_tr, zero, zero);
    dl->AddRectFilledMultiColor(Point(0, 320), Point(600, 720), zero, zero, zero, glow_bl);
  }
  else if (s_theme == NXTheme::Light)
  {
    const ImU32 glow = IM_COL32(30, 100, 218, 10);
    const ImU32 zero = IM_COL32(216, 221, 229, 0);
    dl->AddRectFilledMultiColor(Point(580, 0), Point(1280, 420), zero, glow, zero, zero);
  }

  if (!s_lava_bg.IsInitialized())
    s_lava_bg.Init(static_cast<u32>(Common::Timer::GetCurrentValue() ^ 0xA5C39127u));
  if (s_animate_symbols && !s_reduce_animations)
    s_lava_bg.Update(ImGui::GetIO().DeltaTime);

  float theme_mult = 0.92f;
  ImVec4 base_col(0.76f, 0.83f, 0.95f, 1.0f);
  if (s_theme == NXTheme::Light)
  {
    theme_mult = 1.18f;
    base_col = ImVec4(0.14f, 0.20f, 0.30f, 1.0f);
  }
  else if (s_theme == NXTheme::Anniversary)
  {
    theme_mult = 1.32f;
    base_col = ImVec4(0.16f, 0.17f, 0.19f, 1.0f);
  }
  const float stroke = std::max(1.25f, LayoutScale(1.75f));
  for (const auto& p : s_lava_bg.Particles())
  {
    const float alpha = NXLavaBackground::ComputeAlpha(p, theme_mult);
    if (alpha < 0.002f)
      continue;
    ImVec4 col = base_col;
    col.w = alpha;
    NXUIAssets::DrawRotatedSymbol(dl, p.shape, Point(NXLavaBackground::DrawX(p), NXLavaBackground::DrawY(p)),
                                  LayoutScale(NXLavaBackground::DrawRadius(p)), p.angle, Ink(col), stroke);
  }

  if (s_theme == NXTheme::Anniversary)
  {
    Stripes(dl, 1174, 0, 56);
    ImVec4 wm = UIDisabledColor;
    wm.w = 0.24f;
    Label(1038, 600, 42, 34, ICON_PF_PLAYSTATION, wm);
    Label(1082, 598, 56, 35, "30", wm);
    Label(1122, 616, 24, 15, "th", wm);
  }
}

// Enlarged centered floating rounded Top Pill Nav — controlled ONLY by L/R or direct touch.
void DrawTopNavBar()
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  const int active_page = static_cast<int>(s_dashboard_page);

  // Corner brand mark (enlarged for handheld & TV legibility)
  dl->AddImage(s_app_icon_texture.get(), Point(26, 20), Point(62, 56));
  Label(72, 26, 200, 21.5f, "DuckStation-NX", UIBackgroundTextColor);

  // L / R global switching (exclusively shoulder buttons or touch taps)
  if (!AnyOverlayActive())
  {
    const int next_page = NXDashboardNavigation::StepTopTabLR(
      active_page, 5, ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false),
      ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false), AnyOverlayActive());
    if (next_page != active_page)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>(next_page));
    }
  }

  constexpr float kPillX = 394.0f;
  constexpr float kPillW = 492.0f;
  constexpr float kPillY = 10.0f;
  constexpr float kPillH = 58.0f;
  constexpr float kSlotW = 90.0f;
  constexpr float kStartX = kPillX + (kPillW - kSlotW * 5.0f) * 0.5f;

  // Direct touch tap handling for Top Pill Nav + flanking L/R icons (covers top bezel y=0..76).
  if (!AnyOverlayActive())
  {
    float tap_x = 0.0f, tap_y = 0.0f;
    if (SwitchInputSource::ConsumeTouchTap(&tap_x, &tap_y))
    {
      const ImVec2 lt = ImGuiFullscreen::LayoutUnscale(ImVec2(tap_x, tap_y));
      if (lt.y >= 0.0f && lt.y <= 76.0f)
      {
        int touched_page = -1;
        bool is_shoulder = false;
        if (lt.x >= kPillX - 58.0f && lt.x <= kPillX - 6.0f)
        {
          touched_page = (active_page + 4) % 5;
          is_shoulder = true;
        }
        else if (lt.x >= kPillX + kPillW + 6.0f && lt.x <= kPillX + kPillW + 58.0f)
        {
          touched_page = (active_page + 1) % 5;
          is_shoulder = true;
        }
        else if (lt.x >= kStartX && lt.x < kStartX + kSlotW * 5.0f)
        {
          touched_page = std::clamp(static_cast<int>((lt.x - kStartX) / kSlotW), 0, 4);
        }
        if (touched_page >= 0)
        {
          SwitchUIAudio::PlaySfx(is_shoulder ? SwitchUIAudio::Sfx::Move : SwitchUIAudio::Sfx::Confirm);
          DashboardPageTo(static_cast<DashboardPage>(touched_page));
          ImGuiManager::UpdateMousePosition(-FLT_MAX, -FLT_MAX);
        }
      }
    }
  }

  const ImVec2 pa = Point(kPillX, kPillY);
  const ImVec2 pb = Point(kPillX + kPillW, kPillY + kPillH);
  const float rad = LayoutScale(kPillH * 0.5f);

  dl->AddRectFilled(pa + LayoutScale(0, 6), pb + LayoutScale(0, 6),
                    IM_COL32(0, 0, 0, dark ? 120 : 34), rad);
  dl->AddRectFilled(pa, pb, dark ? IM_COL32(20, 26, 38, 236) : Ink(UIPrimaryColor), rad);
  dl->AddRect(pa, pb, Ink(UIPrimaryLineColor), rad, 0, LayoutScale(1.2f));

  // Enlarged Kenney L / R shoulder prompt icons flanking the pill (touch-interactive)
  const ImU32 lr_tint = Ink(ImGuiFullscreen::ModAlpha(UIBackgroundTextColor, 0.88f));
  if (GPUTexture* l_tex = NXUIAssets::GetPromptTexture(NXUIAssets::PromptIcon::L, false))
  {
    const ImVec2 lp0 = Point(kPillX - 46.0f, kPillY + 14.0f);
    const ImVec2 lp1 = Point(kPillX - 16.0f, kPillY + 44.0f);
    dl->AddImage(l_tex, lp0, lp1, {0, 0}, {1, 1}, lr_tint);
    ImGui::SetCursorScreenPos(Point(kPillX - 58.0f, 0.0f));
    if (ImGui::InvisibleButton("##nav_l", Point(52.0f, 76.0f)) && !AnyOverlayActive())
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>((active_page + 4) % 5));
    }
  }
  if (GPUTexture* r_tex = NXUIAssets::GetPromptTexture(NXUIAssets::PromptIcon::R, false))
  {
    const ImVec2 rp0 = Point(kPillX + kPillW + 16.0f, kPillY + 14.0f);
    const ImVec2 rp1 = Point(kPillX + kPillW + 46.0f, kPillY + 44.0f);
    dl->AddImage(r_tex, rp0, rp1, {0, 0}, {1, 1}, lr_tint);
    ImGui::SetCursorScreenPos(Point(kPillX + kPillW + 6.0f, 0.0f));
    if (ImGui::InvisibleButton("##nav_r", Point(52.0f, 76.0f)) && !AnyOverlayActive())
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      DashboardPageTo(static_cast<DashboardPage>((active_page + 1) % 5));
    }
  }

  // Bold gliding active capsule highlight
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
      dl->AddRectFilled(ImVec2(ha.x + LayoutScale(10.0f) + j * sw, hb.y - LayoutScale(4.5f)),
                        ImVec2(ha.x + LayoutScale(10.0f) + (j + 1) * sw, hb.y - LayoutScale(1.0f)),
                        ImGuiFullscreen::AnniversaryColors[j]);
  }
  else
  {
    dl->AddRectFilled(ha - LayoutScale(2, 2), hb + LayoutScale(2, 2),
                      IM_COL32(59, 130, 246, dark ? 72 : 42), hrad + LayoutScale(2));
    dl->AddRectFilled(ha, hb, Ink(UISecondaryStrongColor), hrad);
  }

  for (int i = 0; i < 5; i++)
  {
    const float sx = kStartX + i * kSlotW;
    const bool active = (i == active_page);
    ImGui::SetCursorScreenPos(Point(sx, 0.0f));
    ImGui::PushID(i + 500);
    const bool clicked = ImGui::InvisibleButton("##topnav_slot", Point(kSlotW, 76.0f));
    const bool hovered = !IsGamepadInputSource() && ImGui::IsItemHovered();
    ImGui::PopID();

    if (!active && hovered)
      dl->AddRectFilled(Point(sx + 6, kPillY + 6), Point(sx + kSlotW - 6, kPillY + kPillH - 6),
                        Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLightColor, 0.72f)), hrad);

    const ImVec4 ic_col = active
      ? (anniversary ? UIPrimaryTextColor : ImVec4(1, 1, 1, 1))
      : (hovered ? UIBackgroundTextColor : UIDisabledColor);
    const float ic_px = LayoutScale(24.0f);
    const ImVec2 isz = g_large_font->CalcTextSizeA(ic_px, FLT_MAX, 0.0f, page_icons[i]);
    const float cx = LayoutScale(sx + kSlotW * 0.5f);
    const float cy = LayoutScale(kPillY + kPillH * 0.5f);
    dl->AddText(g_large_font, ic_px, ImVec2(std::floor(cx - isz.x * 0.5f + 0.5f), std::floor(cy - isz.y * 0.5f + 0.5f)),
                Ink(ic_col), page_icons[i]);

    if (clicked && !AnyOverlayActive())
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      DashboardPageTo(static_cast<DashboardPage>(i));
    }
  }

  // Right active tab label (enlarged for TV readability)
  const char* dest_name = page_names[active_page];
  const float r_px = LayoutScale(18.5f);
  ImFont* const rf = g_medium_font ? g_medium_font : g_large_font;
  const ImVec2 rsz = rf->CalcTextSizeA(r_px, FLT_MAX, 0.0f, dest_name);
  const float rx = LayoutScale(anniversary ? 1152.0f : 1248.0f) - rsz.x;
  dl->AddText(rf, r_px, ImVec2(std::floor(rx + 0.5f), std::floor(LayoutScale(28.0f) + 0.5f)),
              Ink(UIDisabledColor), dest_name);
}

struct OwnedPromptItem
{
  NXUIAssets::PromptIcon icon;
  std::string label;
};

NXDashboardNavigation::PromptFadeState s_prompt_fade;
std::vector<OwnedPromptItem> s_prev_prompts;
std::vector<OwnedPromptItem> s_cur_prompts;

uint64_t HashPromptItems(std::span<const NXUIAssets::PromptItem> items)
{
  const bool single_jc = NXUIAssets::IsSingleJoyConPromptsActive();
  uint64_t h = 14695981039346656037ULL;
  for (const auto& it : items)
  {
    const auto resolved = NXUIAssets::ResolvePromptIcon(it.icon, single_jc);
    h ^= static_cast<uint64_t>(resolved) + 1ULL;
    h *= 1099511628211ULL;
    if (it.label)
    {
      for (const unsigned char* p = reinterpret_cast<const unsigned char*>(it.label); *p; ++p)
      {
        h ^= *p;
        h *= 1099511628211ULL;
      }
    }
    h ^= 0xFFULL;
    h *= 1099511628211ULL;
  }
  return h;
}

int DrawAnimatedPrompts(ImDrawList* dl, std::span<const NXUIAssets::PromptItem> items, float right_x, float center_y,
                        bool interactive)
{
  const uint64_t key = HashPromptItems(items);
  const bool capture_prev = s_prompt_fade.Update(key, ImGui::GetIO().DeltaTime, s_reduce_animations);
  if (capture_prev)
    s_prev_prompts = s_cur_prompts;
  if (s_cur_prompts.size() != items.size() || !s_prompt_fade.initialized || s_prompt_fade.progress == 0.0f ||
      s_reduce_animations)
  {
    s_cur_prompts.clear();
    s_cur_prompts.reserve(items.size());
    for (const auto& it : items)
      s_cur_prompts.push_back({it.icon, it.label ? std::string(it.label) : std::string()});
  }
  else
  {
    for (size_t i = 0; i < items.size(); i++)
    {
      if (s_cur_prompts[i].icon != items[i].icon || s_cur_prompts[i].label != (items[i].label ? items[i].label : ""))
      {
        s_cur_prompts[i].icon = items[i].icon;
        s_cur_prompts[i].label = items[i].label ? items[i].label : "";
      }
    }
  }

  const auto rs = s_prompt_fade.GetRenderState();
  const ImU32 fg = Ink(ImGuiFullscreen::ModAlpha(UIBackgroundTextColor, rs.alpha));
  const float cy = center_y + LayoutScale(rs.y_offset);
  if (rs.show_prev && !s_prev_prompts.empty())
  {
    constexpr float kFontPx = 17.5f;
    constexpr float kIconPx = 29.0f;
    const float gap = LayoutScale(24.0f);
    float total_w = 0.0f;
    for (size_t i = 0; i < s_prev_prompts.size(); i++)
    {
      if (i > 0) total_w += gap;
      total_w += NXUIAssets::MeasurePromptItem(s_prev_prompts[i].icon, s_prev_prompts[i].label.c_str(), kFontPx, kIconPx);
    }
    float x = right_x - total_w;
    for (size_t i = 0; i < s_prev_prompts.size(); i++)
    {
      const float w = NXUIAssets::MeasurePromptItem(s_prev_prompts[i].icon, s_prev_prompts[i].label.c_str(), kFontPx, kIconPx);
      NXUIAssets::DrawPromptItem(dl, s_prev_prompts[i].icon, s_prev_prompts[i].label.c_str(), ImVec2(x, cy),
                                 kFontPx, kIconPx, false, fg, fg);
      x += w + gap;
    }
    return -1;
  }
  if (items.empty())
    return -1;
  if (interactive && !rs.show_prev && rs.alpha > 0.5f)
    return NXUIAssets::DrawPromptBar(items, right_x, cy, 17.5f, 29.0f, false, fg, fg);

  const float gap = LayoutScale(24.0f);
  float total_w = 0.0f;
  for (size_t i = 0; i < items.size(); i++)
  {
    if (i > 0) total_w += gap;
    total_w += NXUIAssets::MeasurePromptItem(items[i].icon, items[i].label, 17.5f, 29.0f);
  }
  float x = right_x - total_w;
  for (size_t i = 0; i < items.size(); i++)
  {
    const float w = NXUIAssets::MeasurePromptItem(items[i].icon, items[i].label, 17.5f, 29.0f);
    NXUIAssets::DrawPromptItem(dl, items[i].icon, items[i].label, ImVec2(x, cy), 17.5f, 29.0f, false, fg, fg);
    x += w + gap;
  }
  return -1;
}

void DrawSwitchQuickFooterImpl(ImDrawList* dl, std::span<const NXUIAssets::PromptItem> items)
{
  const bool anniversary = s_theme == NXTheme::Anniversary;
  const float right_x = LayoutScale(anniversary ? 1152.0f : 1248.0f);
  DrawAnimatedPrompts(dl, items, right_x, LayoutScale(687.0f), false);
}

void RenderSwitchOverlayFooterImpl(const char* raw)
{
  if (!raw || !*raw)
    return;
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  const float bar_top = LayoutScale(655.0f);
  dl->AddRectFilled(ImVec2(0.0f, bar_top), display, Ink(ImGuiFullscreen::ModAlpha(UIBackgroundColor, 1.0f)));
  dl->AddLine(Point(28, 655), Point(1252, 655), Ink(ImGuiFullscreen::ModAlpha(UIBackgroundLineColor, 0.65f)),
              LayoutScale(1.0f));
  NXUIAssets::DrawRealisticControllersBar(dl, LayoutScale(32.0f), LayoutScale(687.0f),
                                          Ink(UIBackgroundTextColor), Ink(UIDisabledColor), dark);
  if (anniversary)
    Stripes(dl, 1174, 656, 64);

  std::string_view sv(raw);
  std::vector<std::string> labels;
  std::vector<NXUIAssets::PromptIcon> icons;
  size_t start = 0;
  while (start <= sv.size())
  {
    const size_t sep = sv.find('|', start);
    std::string_view part = (sep == std::string_view::npos) ? sv.substr(start) : sv.substr(start, sep - start);
    while (!part.empty() && part.front() == ' ') part.remove_prefix(1);
    while (!part.empty() && part.back() == ' ') part.remove_suffix(1);
    const size_t colon = part.find(':');
    if (colon != std::string_view::npos)
    {
      std::string_view k = part.substr(0, colon);
      std::string_view v = part.substr(colon + 1);
      while (!k.empty() && k.back() == ' ') k.remove_suffix(1);
      while (!v.empty() && v.front() == ' ') v.remove_prefix(1);
      std::optional<NXUIAssets::PromptIcon> ic;
      if (k == "D-Pad") ic = NXUIAssets::PromptIcon::DPad;
      else if (k == "A") ic = NXUIAssets::PromptIcon::A;
      else if (k == "B") ic = NXUIAssets::PromptIcon::B;
      else if (k == "X") ic = NXUIAssets::PromptIcon::X;
      else if (k == "Y") ic = NXUIAssets::PromptIcon::Y;
      else if (k == "+") ic = NXUIAssets::PromptIcon::Plus;
      else if (k == "-") ic = NXUIAssets::PromptIcon::Minus;
      else if (k == "L") ic = NXUIAssets::PromptIcon::L;
      else if (k == "R") ic = NXUIAssets::PromptIcon::R;
      if (ic && !v.empty())
      {
        icons.push_back(*ic);
        labels.emplace_back(v);
      }
    }
    if (sep == std::string_view::npos) break;
    start = sep + 1;
  }
  if (!icons.empty())
  {
    std::vector<NXUIAssets::PromptItem> pitems;
    pitems.reserve(icons.size());
    for (size_t i = 0; i < icons.size(); i++)
      pitems.push_back({icons[i], labels[i].c_str()});
    const float right_x = LayoutScale(anniversary ? 1152.0f : 1248.0f);
    DrawAnimatedPrompts(dl, pitems, right_x, LayoutScale(687.0f), false);
  }
}

void DrawDashboardFooter(bool home)
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  // Always keep the 64px footer chrome & bottom-left controller bar rock-steady (zero 1-frame blink on modal edges).
  dl->AddLine(Point(28, 655), Point(1252, 655), Ink(ImGuiFullscreen::ModAlpha(UIBackgroundLineColor, 0.65f)),
              LayoutScale(1.0f));
  NXUIAssets::DrawRealisticControllersBar(dl, LayoutScale(32.0f), LayoutScale(687.0f),
                                          Ink(UIBackgroundTextColor), Ink(UIDisabledColor), dark);
  if (anniversary)
    Stripes(dl, 1174, 656, 64);

  const bool overlay_owns_footer = ImGuiFullscreen::IsChoiceDialogOpen() || ImGuiFullscreen::IsFileSelectorOpen() ||
                                   ImGuiFullscreen::IsInputDialogOpen() || ImGuiFullscreen::IsMessageBoxDialogOpen() ||
                                   s_save_state_selector_open || IsNXArtworkOrForwarderModalOpen() ||
                                   IsNXCheatManagerOpen();
  if (overlay_owns_footer)
    return;

  const bool library = s_dashboard_page == DashboardPage::Library || s_dashboard_page == DashboardPage::Recents;
  const bool achievements = s_dashboard_page == DashboardPage::Achievements;
  const bool settings = s_dashboard_page == DashboardPage::Settings;
  const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
  const NXUIAssets::PromptIcon confirm_ic = swapped ? NXUIAssets::PromptIcon::B : NXUIAssets::PromptIcon::A;
  const NXUIAssets::PromptIcon cancel_ic = swapped ? NXUIAssets::PromptIcon::A : NXUIAssets::PromptIcon::B;

  std::vector<NXUIAssets::PromptItem> items;
  if (s_ctx.open)
  {
    items = {{cancel_ic, "Close"}, {confirm_ic, "Select"}};
  }
  else if (home || library)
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

  const float right_x = LayoutScale(anniversary ? 1152.0f : 1248.0f);
  const int clicked = DrawAnimatedPrompts(dl, items, right_x, LayoutScale(687.0f), !s_modal_blocked);
  if (clicked >= 0 && !s_modal_blocked)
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
      else if (s_focus_zone == FocusZone::SettingsContent) EnterZone(FocusZone::SettingsCats);
      else if (home) { s_current_main_window = MainWindowType::Exit; QueueResetFocus(); }
      else DashboardPageTo(DashboardPage::Home);
    }
  }
}

void OpenDashboardSearch()
{
  // Run Horizon OS software keyboard on main thread (never block CPU thread inside GameList::GetLock).
  Host::ShowSwitchSoftwareKeyboard(
    "Search Library", "Enter a title or serial. Clear the field to show all games.", s_search, 95, true, false,
    [](bool ok, std::string value) {
      if (ok)
      {
        s_search = std::move(value);
        s_index_dirty = true;
        DashboardPageTo(DashboardPage::Library);
      }
      else
      {
        s_apply_zone_focus = true;
      }
    });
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
        Host::ShowSwitchSoftwareKeyboard(
          "Collection name", "Enter a name without INI punctuation.", {}, 48, false, false,
          [path](bool ok, std::string entered) {
            if (!ok || entered.empty()) return;
            if (entered.find_first_of("[]=;#\r\n") != std::string::npos) {
              ShowToast("Collection name", "Choose a name without INI punctuation.");
              return;
            }
            Host::AddValueToBaseStringListSetting("GameList", "NXCollections", entered.c_str());
            auto paths = Host::GetBaseStringListSetting("NXCollections", entered.c_str());
            ToggleMembership("NXCollections", entered.c_str(), path, paths);
            if (s_collection == entered) s_collection_paths = paths;
            ShowToast(entered, InList(paths, path) ? "Game added" : "Game removed");
            s_index_dirty = true;
          });
        return;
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
  OpenAnchoredChoiceDialog("Filter", ImRect(Point(928, 118), Point(1080, 154)), false, std::move(choices), [](s32 i, const std::string&, bool) {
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
  OpenAnchoredChoiceDialog("Sort", ImRect(Point(752, 118), Point(916, 154)), false, std::move(choices), [reverse](s32 i, const std::string&, bool) {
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

void DrawRegionBadge(ImDrawList* dl, float x, float y, const char* text, float* out_width = nullptr, float alpha = 1.0f)
{
  ImFont* const font = g_medium_font ? g_medium_font : g_large_font;
  const float fsize = LayoutScale(14.5f);
  const ImVec2 ts = font->CalcTextSizeA(fsize, FLT_MAX, 0.0f, text);
  const float pad_x = LayoutScale(9.0f);
  const float bw = ts.x + pad_x * 2.0f;
  const float bh = LayoutScale(24.0f);
  const ImVec2 a = SnapPoint(x, y);
  const ImVec2 b(std::floor(a.x + bw + 0.5f), std::floor(a.y + bh + 0.5f));
  dl->AddRectFilled(a, b, Ink(ImGuiFullscreen::ModAlpha(UIPrimaryDarkColor, alpha)), LayoutScale(6));
  dl->AddRect(a, b, Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLineColor, alpha)), LayoutScale(6));
  dl->AddText(font, fsize, ImVec2(std::floor(a.x + pad_x + 0.5f), std::floor(a.y + (bh - ts.y) * 0.5f + 0.5f)),
              Ink(ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, alpha)), text);
  if (out_width)
    *out_width = (b.x - a.x) / LayoutScale(1.0f);
}

void DrawGameStatusRow(float x, float y, const GameList::Entry& entry, float alpha = 1.0f)
{
  auto* dl = ImGui::GetWindowDrawList();
  const auto seconds = std::max<std::time_t>(0, entry.total_played_time);
  const std::string time_str = fmt::format(ICON_FA_CLOCK "  {:02}:{:02}:{:02}",
                                           seconds / 3600, seconds / 60 % 60, seconds % 60);
  Label(x, y + 2, 82, 16.5f, ICON_FA_COMPACT_DISC "  PS1", ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, alpha));
  float rw = 0.0f;
  DrawRegionBadge(dl, x + 84.0f, y, Settings::GetDiscRegionName(entry.region), &rw, alpha);
  Label(x + 102.0f + rw, y + 2, 180, 16.5f, time_str.c_str(), ImGuiFullscreen::ModAlpha(UIDisabledColor, alpha));
}

float DiscLaunchAngle(const std::string& path)
{
  if (s_launching_path != path)
    return 0.0f;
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

void DrawFeaturedBackdrop(const GameList::Entry& entry, const GameList::Entry* prev_entry, float blend)
{
  if (s_featured_read.valid() && s_featured_read.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
  {
    const auto info = s_featured_read.get();
    if (info && entry.path == s_featured_path && info->serial == s_featured_serial && !info->screenshot_data.empty())
    {
      s_featured_texture = g_gpu_device->FetchTexture(info->screenshot_width, info->screenshot_height, 1, 1, 1,
        GPUTexture::Type::Texture, GPUTexture::Format::RGBA8, info->screenshot_data.data(), sizeof(u32) * info->screenshot_width);
      s_featured_tex_fade = s_reduce_animations ? 1.0f : 0.0f;
    }
  }
  if (entry.path != s_featured_path && s_home_showcase.ReadyForAsyncBackdrop() && !s_featured_read.valid())
  {
    if (s_featured_texture)
    {
      s_prev_featured_texture = std::move(s_featured_texture);
      s_prev_featured_path = s_featured_path;
    }
    s_featured_texture.reset();
    s_featured_path = entry.path;
    s_featured_serial = entry.serial;
    s_featured_tex_fade = 1.0f;
    if (!entry.serial.empty() && FileSystem::FileExists(System::GetGameSaveStateFileName(entry.serial, -1).c_str()))
    {
      s_featured_read = std::async(std::launch::async, [path = System::GetGameSaveStateFileName(entry.serial, -1)] {
        return System::GetExtendedSaveStateInfo(path.c_str());
      });
    }
  }
  if (s_featured_tex_fade < 1.0f)
    s_featured_tex_fade = s_reduce_animations ? 1.0f : std::min(1.0f, s_featured_tex_fade + ImGui::GetIO().DeltaTime / 0.18f);

  const auto draw_backdrop_tex = [&](GPUTexture* img, float alpha_mult) {
    if (!img || alpha_mult <= 0.01f || img->GetWidth() == 0 || img->GetHeight() == 0)
      return;
    const ImVec2 a = Point(680, 84), b = Point(1224, 306);
    const float ratio = ((b.x - a.x) / (b.y - a.y)) * img->GetHeight() / img->GetWidth();
    const ImVec2 uv_span(std::min(1.0f, ratio), std::min(1.0f, 1.0f / ratio));
    const ImVec2 uv0(0.5f - uv_span.x * 0.5f, 0.5f - uv_span.y * 0.5f);
    const ImVec2 uv1(0.5f + uv_span.x * 0.5f, 0.5f + uv_span.y * 0.5f);
    auto* dl = ImGui::GetWindowDrawList();
    const int v0_idx = dl->VtxBuffer.Size;
    dl->AddImageRounded(img, a, b, uv0, uv1, IM_COL32(255, 255, 255, 200), LayoutScale(20.0f), ImDrawFlags_RoundCornersRight);
    const int v1_idx = dl->VtxBuffer.Size;
    const float span_x = std::max(1.0f, b.x - a.x);
    const float max_a = (s_theme == NXTheme::Dark ? 195.0f : 175.0f) * std::clamp(alpha_mult, 0.0f, 1.0f);
    for (int vi = v0_idx; vi < v1_idx; vi++)
    {
      ImDrawVert& v = dl->VtxBuffer[vi];
      const float t = std::clamp((v.pos.x - a.x) / (span_x * 0.72f), 0.0f, 1.0f);
      const float ease = t * t * (3.0f - 2.0f * t);
      const u32 alpha = static_cast<u32>(ease * max_a);
      v.col = (v.col & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
    }
  };

  auto resolve_cover = [](const GameList::Entry* e) -> GPUTexture* {
    if (!e) return nullptr;
    GPUTexture* cov = GetGameListCover(e);
    if (!cov) return nullptr;
    const auto it = s_cover_image_map.find(e->path);
    return (it != s_cover_image_map.end() && !it->second.empty()) ? cov : nullptr;
  };

  if (prev_entry && blend < 1.0f)
  {
    GPUTexture* prev_img = (s_prev_featured_path == prev_entry->path && s_prev_featured_texture)
                             ? s_prev_featured_texture.get()
                             : ((s_featured_path == prev_entry->path && s_featured_texture)
                                  ? s_featured_texture.get()
                                  : resolve_cover(prev_entry));
    draw_backdrop_tex(prev_img, 1.0f - blend);
  }

  GPUTexture* cur_cover = resolve_cover(&entry);
  GPUTexture* cur_shot = (s_featured_path == entry.path) ? s_featured_texture.get() : nullptr;
  if (cur_shot)
  {
    if (s_featured_tex_fade < 1.0f && cur_cover)
      draw_backdrop_tex(cur_cover, blend * (1.0f - s_featured_tex_fade));
    draw_backdrop_tex(cur_shot, blend * s_featured_tex_fade);
  }
  else
  {
    draw_backdrop_tex(cur_cover, blend);
  }
}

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

  const float w = 302.0f;
  const float header_h = 50.0f;
  const float item_h = 38.0f;
  const float h = header_h + n * (item_h + 2.0f) + 14.0f;

  const ImVec2 panel_pos = NXDashboardNavigation::PlaceContextualPanel(
    s_ctx.disc_center, s_ctx.disc_radius, w, h, 40.0f, 1240.0f, 126.0f, 644.0f);
  const float slide_x = (1.0f - ease) * (panel_pos.x >= s_ctx.disc_center.x ? -12.0f : 12.0f);

  const bool can_input = !s_modal_blocked && ImGui::GetFrameCount() > s_ctx.open_frame;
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

  // Real topmost ImGui window physically captures NavWindow away from underlying Library/Home BeginChild!
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
  ImGui::SetNextWindowSize(disp, ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  const ImGuiWindowFlags ctx_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground |
                                     ImGuiWindowFlags_NoNav |
                                     (s_modal_blocked ? ImGuiWindowFlags_NoInputs : 0);
  if (!ImGui::Begin("##nx-disc-context", nullptr, ctx_flags))
  {
    ImGui::End();
    ImGui::PopStyleVar(2);
    return;
  }
  if (!s_modal_blocked)
  {
    ImGui::FocusWindow(ImGui::GetCurrentWindow());
    ImGui::NavMoveRequestCancel();
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const bool dark = s_theme == NXTheme::Dark;
  const ImVec2 a = Point(panel_pos.x + slide_x, panel_pos.y);
  const ImVec2 b = Point(panel_pos.x + slide_x + w, panel_pos.y + h);
  const float rad = LayoutScale(18.0f);

  // Subtle backdrop dimmer isolates the contextual tab from underlying discs
  dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, static_cast<int>((dark ? 96 : 36) * ease)));

  // Fullscreen click-catcher outside the panel closes safely without passing click underneath
  if (can_input && ImGui::IsMouseClicked(0))
  {
    const ImVec2 mp = ImGui::GetIO().MousePos;
    if (mp.x < a.x || mp.x > b.x || mp.y < a.y || mp.y > b.y)
    {
      ImGui::End();
      ImGui::PopStyleVar(2);
      CloseDiscContextMenu(true);
      return;
    }
  }

  dl->AddRectFilled(a + LayoutScale(0, 10), b + LayoutScale(0, 10),
                    IM_COL32(0, 0, 0, static_cast<int>((dark ? 175 : 64) * ease)), rad);
  ImVec4 bg = ImGuiFullscreen::UIPopupBackgroundColor;
  bg.w *= ease;
  dl->AddRectFilled(a, b, Ink(bg), rad);
  ImVec4 bd = UITextHighlightColor;
  bd.w = 0.62f * ease;
  dl->AddRect(a, b, Ink(bd), rad, 0, LayoutScale(1.8f));

  ImFont* const hf = g_medium_font ? g_medium_font : g_large_font;
  dl->PushClipRect(Point(panel_pos.x + slide_x + 16, panel_pos.y + 10),
                   Point(panel_pos.x + slide_x + w - 16, panel_pos.y + 42), true);
  dl->AddText(hf, LayoutScale(18.0f), Point(panel_pos.x + slide_x + 18, panel_pos.y + 14),
              Ink(ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, ease)), clean_title.c_str());
  dl->PopClipRect();
  dl->AddLine(Point(panel_pos.x + slide_x + 16, panel_pos.y + header_h - 4),
              Point(panel_pos.x + slide_x + w - 16, panel_pos.y + header_h - 4),
              Ink(ImGuiFullscreen::ModAlpha(UIPrimaryLineColor, ease)));

  for (int i = 0; i < n; i++)
  {
    const float ry = panel_pos.y + header_h + 4 + i * (item_h + 2.0f);
    const ImVec2 ra = Point(panel_pos.x + slide_x + 10, ry);
    const ImVec2 rb = Point(panel_pos.x + slide_x + w - 10, ry + item_h);
    ImGui::SetCursorScreenPos(ra);
    ImGui::PushID(i + 9800);
    const bool clicked = ImGui::InvisibleButton("##ctx_row", rb - ra);
    const bool hovered = can_input && !SwitchInputSource::IsTouchDragging() && ImGui::IsItemHovered();
    ImGui::PopID();
    if (hovered)
      s_ctx.focus_idx = i;
    const bool sel = (s_ctx.focus_idx == i) && actions[i].enabled;
    if (sel)
    {
      dl->AddRectFilled(ra, rb, Ink(ImGuiFullscreen::ModAlpha(UISecondaryStrongColor,
                        (s_theme == NXTheme::Anniversary ? 0.28f : 0.94f) * ease)), LayoutScale(10.0f));
    }
    const ImVec4 tcol = !actions[i].enabled ? UIDisabledColor
      : (sel && s_theme != NXTheme::Anniversary ? ImVec4(1, 1, 1, ease)
                                                : ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, ease));
    dl->AddText(hf, LayoutScale(16.5f), Point(panel_pos.x + slide_x + 20, ry + 9), Ink(tcol), actions[i].icon);
    dl->AddText(hf, LayoutScale(16.5f), Point(panel_pos.x + slide_x + 50, ry + 9), Ink(tcol), actions[i].label);

    if (can_input && clicked && actions[i].enabled)
      invoke_id = actions[i].id;
  }

  ImGui::End();
  ImGui::PopStyleVar(2);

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
      case 5: DashboardPageTo(DashboardPage::Achievements); break;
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
  dl->AddRectFilled(Point(60, y + 4), Point(65, y + 22), Ink(UISecondaryStrongColor), LayoutScale(2.5f));
  Label(75, y, 900, 22, id, UIBackgroundTextColor);
  if (entries.empty()) { Label(75, y + 44, 940, 17, empty, UIDisabledColor); return; }

  const int n = static_cast<int>(entries.size());
  zone_idx = std::clamp(zone_idx, 0, n - 1);

  ImGui::SetCursorScreenPos(Point(56, y + 26));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(5.0f));
  const ImGuiWindowFlags shelf_flags = ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNavFocus |
    (AnyOverlayActive() ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0);
  ImGui::BeginChild(id, Point(1168, 148), 0, shelf_flags);
  const float stride = LayoutScale(148.0f);
  if (s_scroll_to_zone_item && s_focus_zone == zone)
  {
    const float item_l = zone_idx * stride;
    const float item_r = item_l + LayoutScale(136.0f);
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
    const ImVec2 sz = Point(132, 138);
    const bool clicked = ImGui::InvisibleButton("##disc_shelf", sz);
    if (s_apply_zone_focus && s_focus_zone == zone && static_cast<int>(i) == zone_idx)
    {
      FocusDashboardItem();
      s_apply_zone_focus = false;
    }
    const bool hovered = !IsGamepadInputSource() && !SwitchInputSource::IsTouchDragging() && !AnyOverlayActive() &&
                         ImGui::IsItemHovered();
    const bool sel = (s_focus_zone == zone && static_cast<int>(i) == zone_idx) || hovered;
    const float r_draw = (sel ? 47.0f : 42.0f) * DiscLaunchScale(e->path);
    const ImVec2 center(p.x + sz.x * 0.5f, p.y + LayoutScale(49.0f));
    NXUIAssets::DrawTexturedDisc(cdl, GetDiscTexture(e), center, LayoutScale(r_draw), DiscLaunchAngle(e->path),
                                 IM_COL32_WHITE, sel, dark, glow, InList(s_favorites, e->path));

    const std::string ct = CleanDisplayTitle(e->title);
    CenteredLabelScreen(cdl, center.x, p.y + LayoutScale(101.0f), sz.x - LayoutScale(6.0f), 13.5f, ct.c_str(),
                        sel ? UIPrimaryTextColor : UIDisabledColor, 2);

    if (s_lp_available && !AnyOverlayActive() &&
        s_lp_x >= p.x && s_lp_x <= p.x + sz.x && s_lp_y >= p.y && s_lp_y <= p.y + sz.y)
    {
      s_lp_available = false;
      s_focus_zone = zone;
      zone_idx = static_cast<int>(i);
      OpenDiscContextMenu(*e, ImGuiFullscreen::LayoutUnscale(center), r_draw, zone);
    }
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
  const bool has_fav = !s_starred.empty();

  // Handle directional navigation first so the showcase updates immediately on the same frame.
  if (s_focus_zone == FocusZone::HomeRecent)
  {
    if (!has_recent) EnterZone(has_fav ? FocusZone::HomeFavorites : FocusZone::HomeHero);
    else if (NavLeft() && s_home_recent_idx > 0) { s_home_recent_idx--; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavRight() && s_home_recent_idx + 1 < static_cast<int>(s_recent.size())) { s_home_recent_idx++; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavUp()) EnterZone(FocusZone::HomeHero);
    else if (NavDown() && has_fav) EnterZone(FocusZone::HomeFavorites, true);
  }
  else if (s_focus_zone == FocusZone::HomeFavorites)
  {
    if (!has_fav) EnterZone(has_recent ? FocusZone::HomeRecent : FocusZone::HomeHero, true);
    else if (NavLeft() && s_home_fav_idx > 0) { s_home_fav_idx--; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavRight() && s_home_fav_idx + 1 < static_cast<int>(s_starred.size())) { s_home_fav_idx++; s_scroll_to_zone_item = true; s_apply_zone_focus = true; }
    else if (NavUp()) EnterZone(has_recent ? FocusZone::HomeRecent : FocusZone::HomeHero, true);
  }

  auto find_home_entry = [](const std::string& path) -> const GameList::Entry* {
    if (path.empty()) return nullptr;
    for (const auto* item : s_recent)
      if (item->path == path) return item;
    for (const auto* item : s_starred)
      if (item->path == path) return item;
    return nullptr;
  };

  const GameList::Entry* showcased = nullptr;
  if (s_focus_zone == FocusZone::HomeRecent && has_recent)
  {
    s_home_recent_idx = std::clamp(s_home_recent_idx, 0, static_cast<int>(s_recent.size()) - 1);
    showcased = s_recent[s_home_recent_idx];
  }
  else if (s_focus_zone == FocusZone::HomeFavorites && has_fav)
  {
    s_home_fav_idx = std::clamp(s_home_fav_idx, 0, static_cast<int>(s_starred.size()) - 1);
    showcased = s_starred[s_home_fav_idx];
  }
  else
  {
    showcased = find_home_entry(s_home_showcase.active_path);
    if (!showcased)
      showcased = has_recent ? s_recent.front() : (has_fav ? s_starred.front() : nullptr);
  }

  if (showcased)
    s_selected_path = showcased->path;

  const bool has_showcase = (showcased != nullptr);
  const bool can_resume = has_showcase && CanResume(*showcased);
  if (has_showcase)
    s_home_hero_idx = std::clamp(s_home_hero_idx, can_resume ? 0 : 1, 2);
  else
    s_home_hero_idx = std::clamp(s_home_hero_idx, 0, 1);

  if (s_focus_zone == FocusZone::HomeHero)
  {
    const int min_idx = (has_showcase && !can_resume) ? 1 : 0;
    const int max_idx = has_showcase ? 2 : 1;
    if (NavLeft() && s_home_hero_idx > min_idx) { s_home_hero_idx--; s_apply_zone_focus = true; }
    else if (NavRight() && s_home_hero_idx < max_idx) { s_home_hero_idx++; s_apply_zone_focus = true; }
    else if (NavDown())
    {
      if (has_recent) EnterZone(FocusZone::HomeRecent, true);
      else if (has_fav) EnterZone(FocusZone::HomeFavorites, true);
    }
  }

  s_home_showcase.Update(has_showcase ? showcased->path : std::string(), ImGui::GetIO().DeltaTime, s_reduce_animations);
  const float blend = s_home_showcase.BlendAlpha();
  const GameList::Entry* prev_entry = (blend < 1.0f) ? find_home_entry(s_home_showcase.prev_path) : nullptr;
  const float info_alpha = (prev_entry && blend < 1.0f) ? (0.25f + 0.75f * blend) : 1.0f;

  Panel(56, 84, 1168, 222, 20.0f, true);
  if (has_showcase)
  {
    const auto& e = *showcased;
    DrawFeaturedBackdrop(e, prev_entry, blend);
    const ImVec2 hcenter = Point(180, 195);
    const float hr = 84.0f * DiscLaunchScale(e.path);
    if (prev_entry && blend < 1.0f)
    {
      const ImU32 out_tint = IM_COL32(255, 255, 255, static_cast<int>((1.0f - blend) * 255.0f));
      NXUIAssets::DrawTexturedDisc(ImGui::GetWindowDrawList(), GetDiscTexture(prev_entry), hcenter, LayoutScale(84.0f),
                                   0.0f, out_tint, false, dark, Ink(UITextHighlightColor), false);
    }
    const ImU32 in_tint = IM_COL32(255, 255, 255, static_cast<int>(blend * 255.0f));
    NXUIAssets::DrawTexturedDisc(ImGui::GetWindowDrawList(), GetDiscTexture(&e), hcenter, LayoutScale(hr),
                                 DiscLaunchAngle(e.path), in_tint,
                                 s_focus_zone == FocusZone::HomeHero, dark, Ink(UITextHighlightColor),
                                 InList(s_favorites, e.path));

    const std::string ct = CleanDisplayTitle(e.title);
    Label(298, 108, 740, 33, ct.c_str(), ImGuiFullscreen::ModAlpha(UIPrimaryTextColor, info_alpha));
    Label(298, 149, 740, 17, Metadata(e).c_str(), ImGuiFullscreen::ModAlpha(UIDisabledColor, info_alpha));
    DrawGameStatusRow(298, 182, e, info_alpha);

    if (Control("hero_resume", ICON_FA_PLAY "   Resume", 298, 224, 162, 44, can_resume, can_resume, true, 17.0f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 0))
    { s_focus_zone = FocusZone::HomeHero; s_home_hero_idx = 0; ResumeEntry(e); }
    if (Control("hero_play", ICON_FA_PLAY "   Play", 476, 224, 152, 44, !can_resume, true, true, 17.0f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 1))
    { s_focus_zone = FocusZone::HomeHero; s_home_hero_idx = 1; StartDiscLaunch(e.path); }
    if (Control("hero_opts", ICON_FA_SLIDERS_H "   Options", 644, 224, 150, 44, false, true, true, 17.0f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 2))
    { OpenDiscContextMenu(e, ImVec2(180, 195), 84.0f, FocusZone::HomeHero); }

    if (s_focus_zone == FocusZone::HomeHero && !AnyOverlayActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
      OpenDiscContextMenu(e, ImVec2(180, 195), 84.0f, FocusZone::HomeHero);
    if (s_lp_available && !AnyOverlayActive() &&
        std::hypot(s_lp_x - hcenter.x, s_lp_y - hcenter.y) <= LayoutScale(hr + 12.0f))
    {
      s_lp_available = false;
      OpenDiscContextMenu(e, ImVec2(180, 195), 84.0f, FocusZone::HomeHero);
    }
  }
  else
  {
    const ImVec2 hcenter = Point(180, 195);
    NXUIAssets::DrawTexturedDisc(ImGui::GetWindowDrawList(), nullptr, hcenter, LayoutScale(80.0f), 0.0f,
                                 IM_COL32_WHITE, false, dark, Ink(UITextHighlightColor), false);
    Label(298, 126, 860, 32, "Welcome to DuckStation-NX", UIPrimaryTextColor);
    Label(298, 168, 840, 18.5f, "Scan your PlayStation discs in Manage Games to begin.", UIDisabledColor);
    if (Control("open_lib", "Open Library", 298, 222, 188, 44, true, true, true, 17.0f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 0))
      DashboardPageTo(DashboardPage::Library);
    if (Control("open_setup", "Manage Games", 502, 222, 192, 44, false, true, true, 17.0f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::HomeHero && s_home_hero_idx == 1))
      OpenLibrarySetup();
  }

  DrawDiscShelf("Recently Played", s_recent, 324, "Play a game to populate your recent discs.", FocusZone::HomeRecent, s_home_recent_idx);
  DrawDiscShelf("Favorites", s_starred, 492, "Open a disc's Options (X) to add it to Favorites.", FocusZone::HomeFavorites, s_home_fav_idx);
}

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

  // Enlarged slim header row
  Label(58, 82, 340, 27, recents ? "Recents" : "Library", UIBackgroundTextColor);
  const std::string cnt_str = fmt::format("{} {}", n, n == 1 ? "disc" : "discs");
  Label(recents ? 176.0f : 168.0f, 89, 200, 17, cnt_str.c_str(), UIDisabledColor);

  const auto tb_focus = [](int idx) {
    return s_apply_zone_focus && s_focus_zone == FocusZone::LibToolbar && s_lib_toolbar_idx == idx;
  };
  if (!recents)
  {
    const int sort = std::clamp(Host::GetBaseIntSettingValue("Main", "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT), 0, 7);
    const bool reversed = Host::GetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", false);
    const char* sort_name = sort == 2 ? (reversed ? "Title (Z-A)" : "Title (A-Z)") : sort_names[sort];
    if (Control("sort", sort_name, 752, 80, 164, 38, false, true, false, 15.5f, 19.0f, tb_focus(0)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 0; OpenDashboardSort(); }
    Label(894, 90, 14, 14, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    if (Control("filter", s_collection.empty() ? filter_names[s_filter] : s_collection.c_str(),
                928, 80, 152, 38, false, true, false, 15.5f, 19.0f, tb_focus(1)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 1; OpenDashboardFilter(); }
    Label(1058, 90, 14, 14, ICON_FA_CHEVRON_DOWN, UIDisabledColor);

    if (Control("search", s_search.empty() ? ICON_FA_SEARCH "  Search..." : s_search.c_str(),
                1092, 80, 134, 38, false, true, false, 15.5f, 19.0f, tb_focus(2)))
    { s_focus_zone = FocusZone::LibToolbar; s_lib_toolbar_idx = 2; OpenDashboardSearch(); }
  }
  else
  {
    if (Control("open_all", ICON_FA_GAMEPAD "  All Discs", 1066, 80, 160, 38, false, true, true, 15.5f, 19.0f, tb_focus(0)))
      DashboardPageTo(DashboardPage::Library);
  }

  if (entries.empty())
  {
    Panel(56, 138, 1168, 184, 18.0f);
    Label(92, 170, 900, 24, recents ? "No recently played discs yet" : "No PlayStation discs match your filter", UIPrimaryTextColor);
    if (Control("manage", "Manage Games", 92, 228, 192, 44, true, true, true, 17.0f, 10.0f,
                s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && s_lib_grid_idx == 0))
      OpenLibrarySetup();
    if (!recents && Control("reset", "Clear Search & Filters", 300, 228, 224, 44, false, true, true, 17.0f, 10.0f,
                            s_apply_zone_focus && s_focus_zone == FocusZone::LibGrid && s_lib_grid_idx == 1))
    { s_search.clear(); s_filter = 0; s_collection.clear(); s_index_dirty = true; }
    return;
  }

  ImGui::SetCursorScreenPos(Point(40, 126));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
  const ImGuiWindowFlags lib_flags = ImGuiWindowFlags_NoBackground |
    (AnyOverlayActive() ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0);
  ImGui::BeginChild(recents ? "recent-discs" : "library-discs", Point(1200, 520), 0, lib_flags);
  if (s_ctx.open && s_ctx.saved_scroll_y < 0.0f)
    s_ctx.saved_scroll_y = ImGui::GetScrollY();
  if (s_ctx.restore_scroll)
  {
    ImGui::SetScrollY(s_ctx.saved_scroll_y);
    s_ctx.restore_scroll = false;
    s_ctx.saved_scroll_y = -1.0f;
  }
  const float cell_w = ImGui::GetContentRegionAvail().x / cols;
  const float cell_h = LayoutScale(226.0f);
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
        const bool hovered = !IsGamepadInputSource() && !SwitchInputSource::IsTouchDragging() && !AnyOverlayActive() &&
                             ImGui::IsItemHovered();
        const bool focused_disc = (s_focus_zone == FocusZone::LibGrid && was_selected) || hovered;
        const bool launching = (s_launching_path == e->path);

        const float r_draw = (focused_disc ? 76.0f : 65.0f) * DiscLaunchScale(e->path);
        const ImVec2 center(p.x + cell_w * 0.5f, p.y + LayoutScale(92.0f));
        NXUIAssets::DrawTexturedDisc(cdl, GetDiscTexture(e), center, LayoutScale(r_draw), DiscLaunchAngle(e->path),
                                     IM_COL32_WHITE, focused_disc || launching, dark, glow,
                                     InList(s_favorites, e->path));

        const std::string ct = CleanDisplayTitle(e->title);
        CenteredLabelScreen(cdl, center.x, p.y + LayoutScale(176.0f), cell_w - LayoutScale(18.0f), 15.5f, ct.c_str(),
                            (focused_disc || was_selected) ? UIPrimaryTextColor : UIDisabledColor, 2);

        if (s_lp_available && !AnyOverlayActive() &&
            s_lp_x >= p.x && s_lp_x <= p.x + cell_w && s_lp_y >= p.y && s_lp_y <= p.y + cell_h)
        {
          s_lp_available = false;
          s_focus_zone = FocusZone::LibGrid;
          s_lib_grid_idx = idx;
          s_selected_path = e->path;
          OpenDiscContextMenu(*e, ImGuiFullscreen::LayoutUnscale(center), r_draw, FocusZone::LibGrid);
        }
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

void DrawNXQuickSettingsPageImpl(bool in_game)
{
  SettingsInterface* base = Host::Internal::GetBaseSettingsLayer();
  SettingsInterface* gfx_si = in_game ? GetEditingSettingsInterface(true) : base;
  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading(in_game ? "Visual & Performance (Per-Game Override)"
                                       : "Quick Setup - Essential Switch Options");

  static constexpr const char* const res_options[] = {
    "Automatic", "1x (Native)", "2x", "3x (720p)", "4x", "5x (1080p)", "6x", "7x", "8x", "9x"};
  DrawIntListSetting(gfx_si, ICON_FA_SEARCH_PLUS "  Internal Resolution",
                     "Sharpens 3D graphics. Recommended: 1x-2x at stock Switch clocks. Higher scales cost GPU speed. (Default: 1x)",
                     "GPU", "ResolutionScale", 1, res_options, std::size(res_options), false, 0);

  DrawEnumSetting(gfx_si, ICON_FA_TV "  Aspect Ratio",
                  "Screen shape for games. Auto/4:3 preserves original proportions; 16:9 fills widescreen displays. (Default: Auto)",
                  "Display", "AspectRatio", Settings::DEFAULT_DISPLAY_ASPECT_RATIO,
                  &Settings::ParseDisplayAspectRatio, &Settings::GetDisplayAspectRatioName,
                  &Settings::GetDisplayAspectRatioDisplayName, DisplayAspectRatio::Count);

  DrawToggleSetting(gfx_si, ICON_FA_RULER_HORIZONTAL "  Widescreen Enhancement",
                    "Expands 3D camera view to match 16:9 screens. May cause minor HUD stretching or pop-in in some games. (Default: Off)",
                    "GPU", "WidescreenHack", false);

  DrawEnumSetting(gfx_si, ICON_FA_IMAGE "  Texture Filtering",
                  "Smooths blocky PS1 textures. Bilinear softens pixels; Nearest stays crisp. (Default: Nearest)",
                  "GPU", "TextureFilter", Settings::DEFAULT_GPU_TEXTURE_FILTER,
                  &Settings::ParseTextureFilterName, &Settings::GetTextureFilterName,
                  &Settings::GetTextureFilterDisplayName, GPUTextureFilter::Count);

  DrawToggleSetting(gfx_si, ICON_FA_MAGIC "  PGXP Geometry Correction",
                    "Reduces the original PS1's 3D geometry wobbling. Visual upgrade; rare glitches. (Default: Off)",
                    "GPU", "PGXPEnable", false);

  if (in_game)
    ImGuiFullscreen::MenuHeading("Display & Interface (Global)");

  {
    const bool s_fps = base->GetBoolValue("Display", "ShowFPS", false);
    const bool s_spd = base->GetBoolValue("Display", "ShowSpeed", false);
    const bool s_res = base->GetBoolValue("Display", "ShowResolution", false);
    const bool s_cpu = base->GetBoolValue("Display", "ShowCPU", false);
    const bool s_gpu = base->GetBoolValue("Display", "ShowGPU", false);
    const auto preset = NXDashboardNavigation::ClassifyPerfOverlay(s_fps, s_spd, s_res, s_cpu, s_gpu);
    static constexpr const char* const perf_names[] = {
      "Off", "FPS Only", "FPS & Speed (Recommended)", "Full Stats", "Custom"};
    if (ImGuiFullscreen::MenuButtonWithValue(
          ICON_FA_TACHOMETER_ALT "  Performance Overlay",
          "Show live frame rate and emulation speed in the top corner to check stock-clock performance. (Default: Off)",
          perf_names[static_cast<int>(preset)]))
    {
      const ImRect anchor(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
      ImGuiFullscreen::ChoiceDialogOptions choices;
      for (int i = 0; i < 4; i++)
        choices.emplace_back(perf_names[i], i == static_cast<int>(preset));
      OpenAnchoredChoiceDialog("Performance Overlay", anchor, false, std::move(choices), [](s32 i, const std::string&, bool) {
        CloseChoiceDialog();
        if (i < 0 || i > 3) return;
        auto lock = Host::GetSettingsLock();
        SettingsInterface* si = Host::Internal::GetBaseSettingsLayer();
        si->SetBoolValue("Display", "ShowFPS", i >= 1);
        si->SetBoolValue("Display", "ShowSpeed", i >= 2);
        si->SetBoolValue("Display", "ShowResolution", i == 3);
        si->SetBoolValue("Display", "ShowCPU", i == 3);
        si->SetBoolValue("Display", "ShowGPU", i == 3);
        SetSettingsChanged(si);
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      });
    }
  }

  if (in_game)
  {
    if (ImGuiFullscreen::MenuButtonWithValue(
          ICON_FA_PAINT_BRUSH "  Theme",
          "Global setting - switch style between DuckStation Dark (OLED), Light Grey, and 30th Anniversary. (Default: Dark)",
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
    ImGuiFullscreen::MenuHeading("Controllers & Startup (Global)");
  }

  if (ImGuiFullscreen::MenuButton(ICON_FA_GAMEPAD "  Connect Controllers",
                                  "Open the Nintendo Switch Change Grip / Order screen to pair or reorder controllers."))
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
    Host::RunOnCPUThread([]() { SwitchInputSource::ConnectControllers(true); });
  }

  DrawToggleSetting(base, ICON_FA_BOLT "  Fast Boot",
                    in_game ? "Global setting - requires game restart to take effect. Skips the PS1 BIOS intro. (Default: Off)"
                            : "Skips the classic PS1 BIOS startup intro when launching games. Safe to enable. (Default: Off)",
                    "BIOS", "PatchFastBoot", Settings::DEFAULT_FAST_BOOT_VALUE);

  DrawToggleSetting(base, ICON_FA_SAVE "  Save State on Exit",
                    in_game ? "Global setting - applies when exiting this game so you can Resume from Home. (Default: On)"
                            : "Recommended: automatically saves your spot on exit so you can Resume directly from Home. (Default: On)",
                    "Main", "SaveStateOnExit", true);

  if (!in_game && ImGuiFullscreen::MenuButtonWithValue(
        ICON_FA_PAINT_BRUSH "  Theme",
        "Switch interface style between DuckStation Dark (OLED), Light Grey, and PlayStation 30th Anniversary. (Default: Dark)",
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

  if (s_game_settings_interface || s_game_settings_entry)
    ClearGameSettingsContext();

  static constexpr struct {
    const char* name;
    const char* icon;
    const char* subtitle;
  } categories[] = {
    {"Quick Settings",  ICON_FA_BOLT,        "Essential beginner-friendly options recommended for Switch."},
    {"Graphics & Perf", ICON_FA_IMAGE,       "Resolution, rendering, PGXP, shaders, and frame pacing."},
    {"Controllers",     ICON_FA_GAMEPAD,     "Pairing, player slots, button mappings, rumble, and hotkeys."},
    {"Manage Games",    ICON_FA_FOLDER_OPEN, "Library folders, scanning, artwork, and HOME forwarders."},
    {"Save Manager",    ICON_FA_SD_CARD,     "Save states, memory cards, backups, imports, and exports."},
    {"Audio",           ICON_FA_VOLUME_UP,   "Independent dashboard music, UI sounds, and game audio."},
    {"System",          ICON_FA_TV,          "BIOS files, console region, startup behavior, and storage."},
    {"Achievements",    ICON_FA_TROPHY,      "RetroAchievements account, local trophies, and Hardcore mode."},
    {"Mods & Cheats",   ICON_FA_WRENCH,      "Cheat codes, patches, serial matching, and compatibility."},
    {"Personalization", ICON_FA_PALETTE,     "Themes, ambient background, animations, and interface display."},
    {"Advanced",        ICON_FA_SLIDERS_H,   "Specialist emulation, timing, speed, and debug settings."},
  };

  if (!s_settings_caches_ready) {
    s_settings_caches_ready = true;
    auto lock = Host::GetSettingsLock();
    PopulateGraphicsAdapterList();
    PopulatePostProcessingChain(GetEditingSettingsInterface(false));
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }

  Panel(46, 80, 260, 562, 18.0f, true);
  auto SetSettingsCategory = [](int cat) {
    if (s_settings_category == cat)
      return;
    if (s_settings_category == 4)
      CloseNXCard();
    s_settings_category = cat;
    s_cat_fade = s_reduce_animations ? 1.0f : 0.25f;
  };
  if (s_focus_zone != FocusZone::SettingsCats && s_focus_zone != FocusZone::SettingsContent)
    s_focus_zone = FocusZone::SettingsCats;
  s_settings_category = std::clamp(s_settings_category, 0, static_cast<int>(std::size(categories)) - 1);
  if (s_focus_zone == FocusZone::SettingsCats) {
    int cat = s_settings_category;
    if (NavDown()) {
      cat = std::min(cat + 1, static_cast<int>(std::size(categories)) - 1);
      s_nav_consumed = true;
    } else if (NavUp() && cat > 0) {
      cat--;
      s_nav_consumed = true;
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
  constexpr float kCatStep = 49.0f;
  constexpr float kCatH = 41.0f;
  const float cat_target_y = kCatTop + s_settings_category * kCatStep;
  if (s_cat_pill_y < 0.0f || s_reduce_animations)
    s_cat_pill_y = cat_target_y;
  else
    s_cat_pill_y += (cat_target_y - s_cat_pill_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);

  DrawActivePill(dl, Point(56, s_cat_pill_y), Point(296, s_cat_pill_y + kCatH), 10.0f,
                 s_focus_zone == FocusZone::SettingsCats);

  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
  for (int i = 0; i < static_cast<int>(std::size(categories)); i++) {
    const float y = kCatTop + i * kCatStep;
    const ImVec2 a = Point(56, y), b = Point(296, y + kCatH);
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(i);
    const bool clicked = ImGui::InvisibleButton("##cat", Point(240, kCatH));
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
    Label(74, y + 11, 28, 17.0f, categories[i].icon, tcol);
    Label(108, y + 11, 178, 17.0f, categories[i].name, tcol);
    if (clicked && !AnyOverlayActive()) {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
      SetSettingsCategory(i);
      EnterZone(FocusZone::SettingsContent);
    }
  }
  ImGui::PopStyleColor();

  Panel(322, 80, 912, 562, 18.0f, true);
  const auto& cat = categories[s_settings_category];
  Label(350, 96, 36, 26, cat.icon, UIPrimaryTextColor);
  Label(390, 92, 690, 25, cat.name, UIPrimaryTextColor);
  Label(390, 121, 740, 15.5f, cat.subtitle, UIDisabledColor);
  {
    const ImVec2 ga = Point(1088, 96), gb = Point(1210, 124);
    dl->AddRectFilled(ga, gb, Ink(UIPrimaryDarkColor), LayoutScale(14));
    dl->AddRect(ga, gb, Ink(UIPrimaryLineColor), LayoutScale(14));
    CenteredLabelScreen(dl, (ga.x + gb.x) * 0.5f, ga.y + LayoutScale(6.0f), gb.x - ga.x, 12.5f,
                        ICON_FA_GLOBE "  Global", UIDisabledColor, 1);
  }
  dl->AddLine(Point(344, 150), Point(1212, 150), Ink(UIPrimaryLineColor));

  static int s_prev_settings_category = -1;
  if (s_prev_settings_category != s_settings_category) {
    ImGui::SetNextWindowScroll(ImVec2(0.0f, s_settings_scroll[s_settings_category]));
    s_prev_settings_category = s_settings_category;
    s_reset_settings_nav = true;
    s_was_in_settings_content = false;
  }

  ImGui::SetCursorScreenPos(Point(336, 156));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  const ImGuiWindowFlags sc_flags = AnyOverlayActive()
    ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse)
    : (ImGuiFullscreen::IsSliderTouchCaptured() ? ImGuiWindowFlags_NoScrollWithMouse : 0);
  if (ImGui::BeginChild("settings-content", Point(884, 474), 0, sc_flags)) {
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

    if (s_focus_zone == FocusZone::SettingsContent && !AnyOverlayActive())
      s_settings_scroll[s_settings_category] = ImGui::GetScrollY();

    auto lock = Host::GetSettingsLock();
    switch (s_settings_category) {
      case 0:
        ImGui::PushID("nx_quick"); DrawNXQuickSettingsPageImpl(false); ImGui::PopID();
        break;
      case 1:
        ImGui::PushID("gfx_display"); DrawDisplaySettingsPage(); ImGui::PopID();
        ImGui::PushID("gfx_pp"); DrawPostProcessingSettingsPage(); ImGui::PopID();
        ImGui::PushID("gfx_pace"); DrawNXFramePacingSection(); ImGui::PopID();
        break;
      case 2:
        ImGui::PushID("ctrl"); DrawControllerSettingsPage(); ImGui::PopID();
        ImGui::PushID("hotkeys"); DrawHotkeySettingsPage(); ImGui::PopID();
        break;
      case 3:
        ImGui::PushID("gamelist"); DrawGameListSettingsContent(); ImGui::PopID();
        break;
      case 4:
        ImGui::PushID("cards"); DrawMemoryCardSettingsPage(); ImGui::PopID();
        ImGui::PushID("nx_savestate"); DrawNXSaveStateSettingsSection(); ImGui::PopID();
        break;
      case 5:
        ImGui::PushID("nx_ui_audio"); DrawNXInterfaceAudioSection(); ImGui::PopID();
        ImGui::PushID("audio"); DrawAudioSettingsPage(); ImGui::PopID();
        break;
      case 6:
        ImGui::PushID("sys_console"); DrawConsoleSettingsPage(); ImGui::PopID();
        ImGui::PushID("sys_bios"); DrawBIOSSettingsPage(); ImGui::PopID();
        ImGuiFullscreen::BeginMenuButtons();
        ImGuiFullscreen::MenuHeading("Startup & Application");
        DrawToggleSetting(Host::Internal::GetBaseSettingsLayer(), ICON_FA_PAUSE "  Pause On Start",
                          "Start games paused until you resume from the Quick Menu. (Default: Off)",
                          "Main", "StartPaused", false);
        DrawToggleSetting(Host::Internal::GetBaseSettingsLayer(), ICON_FA_POWER_OFF "  Confirm Power Off",
                          "Ask for confirmation before closing a running game. (Default: On)",
                          "Main", "ConfirmPowerOff", true);
        DrawToggleSetting(Host::Internal::GetBaseSettingsLayer(), ICON_FA_COGS "  Apply Per-Game Settings",
                          "Use per-game overrides when configured, keeping your global defaults untouched. (Default: On)",
                          "Main", "ApplyGameSettings", true);
        ImGuiFullscreen::MenuHeading("DuckStation-NX");
        if (ImGuiFullscreen::MenuButton(ICON_FA_INFO_CIRCLE "  About DuckStation", "Version, build info, and attribution."))
          OpenAboutWindow();
        if (ImGuiFullscreen::MenuButton(ICON_FA_COG "  System Options", "Start Game / BIOS, Connect Controllers, Exit."))
          OpenDashboardOptions();
        ImGuiFullscreen::EndMenuButtons();
        break;
      case 7:
        ImGui::PushID("cheevos"); DrawAchievementsSettingsPage(); ImGui::PopID();
        break;
      case 8:
        ImGui::PushID("nx_cheats"); DrawNXModsAndCheatsPage(); ImGui::PopID();
        break;
      case 9:
        ImGui::PushID("sys_personalize"); DrawNXPersonalizationPage(); ImGui::PopID();
        break;
      case 10:
        ImGui::PushID("sys_emu"); DrawEmulationSettingsPage(); ImGui::PopID();
        ImGui::PushID("adv"); DrawAdvancedSettingsPage(); ImGui::PopID();
        break;
    }

    if (s_focus_zone == FocusZone::SettingsContent && !AnyOverlayActive() &&
        !ImGuiFullscreen::IsSliderFocused() && !ImGuiFullscreen::IsSliderTouchCaptured() &&
        NavLeft() && !ImGui::IsAnyItemActive())
    {
      s_was_in_settings_content = false;
      EnterZone(FocusZone::SettingsCats);
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  if (s_cat_fade < 1.0f) {
    s_cat_fade = s_reduce_animations ? 1.0f : std::min(1.0f, s_cat_fade + ImGui::GetIO().DeltaTime * 7.5f);
    ImVec4 veil = UIPrimaryColor;
    veil.w = (1.0f - s_cat_fade) * 0.72f;
    dl->AddRectFilled(Point(324, 152), Point(1232, 640), Ink(veil), LayoutScale(16));
  }
}

} // namespace

void RenderSwitchOverlayFooter(const char* raw)
{
  RenderSwitchOverlayFooterImpl(raw);
}

static void DrawSwitchQuickFooter(ImDrawList* dl, std::span<const NXUIAssets::PromptItem> items)
{
  DrawSwitchQuickFooterImpl(dl, items);
}

static void DrawNXQuickSettingsPage(bool in_game)
{
  DrawNXQuickSettingsPageImpl(in_game);
}

static bool RestoreDashboardPage()
{
  if (s_dashboard_page == DashboardPage::Home ||
      (s_current_main_window != MainWindowType::Settings && s_current_main_window != MainWindowType::GameListSettings))
    return false;
  DashboardPageTo(s_dashboard_page);
  if (s_dashboard_page == DashboardPage::Settings)
    s_settings_caches_ready = false;
  return true;
}

static void ResetDashboardMedia()
{
  s_home_showcase.Reset();
  s_featured_path.clear();
  s_featured_serial.clear();
  s_prev_featured_path.clear();
  s_featured_texture.reset();
  s_prev_featured_texture.reset();
  s_featured_tex_fade = 1.0f;
  s_resume_available.clear();
  s_disc_art_paths.clear();
  s_index_dirty = true;
  s_post_game_reset = true;
}

void DrawSwitchShell(bool home)
{
  s_nav_consumed = false;
  bool modal_just_closed = false;
  bool ctx_just_closed = false;
  s_modal_blocked = s_modal_guard.Update(ModalActive(), ImGui::GetFrameCount(), modal_just_closed);
  s_ctx_blocked = s_ctx_guard.Update(s_ctx.open, ImGui::GetFrameCount(), ctx_just_closed);
  if ((modal_just_closed && !s_ctx.open) || ctx_just_closed)
  {
    s_apply_zone_focus = true;
    s_scroll_to_zone_item = true;
  }
  s_lp_available = !AnyOverlayActive() && SwitchInputSource::ConsumeTouchLongPress(&s_lp_x, &s_lp_y);
  if (!s_modal_blocked && (s_ctx_blocked || !s_launching_path.empty()))
    ImGui::NavMoveRequestCancel();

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
  bool prewarm_dashboard = false;
  if (home && s_startup_presentation)
  {
    const double now = ImGui::GetTime();
    if (s_startup_time < 0)
    {
      s_startup_time = now;
      if (!s_reduce_animations)
        SwitchUIAudio::StartBootAudio();
    }
    float elapsed = static_cast<float>(now - s_startup_time);
    NXStartupScreen::PhaseState ps = NXStartupScreen::GetPhaseState(elapsed, s_reduce_animations);
    const bool allow_skip = elapsed > 0.18f;
    const bool skip = allow_skip && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
      ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
      ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false));
    if (skip && ps.phase != NXStartupScreen::Phase::FadeOut && ps.phase != NXStartupScreen::Phase::Done)
    {
      // Smoothly fast-forward into the merge dissolve instead of cutting abruptly.
      SwitchUIAudio::StopBootAudio();
      const float target_fade = s_reduce_animations ? (NXStartupScreen::kReducedDuration - 0.50f) : NXStartupScreen::kFadeStart;
      s_startup_time = now - target_fade;
      elapsed = target_fade;
      ps = NXStartupScreen::GetPhaseState(elapsed, s_reduce_animations);
    }
    if (ps.phase != NXStartupScreen::Phase::Done)
    {
      splash_active = true;
      splash_overlay = ps.dashboard_reveal;
      prewarm_dashboard = s_reduce_animations || (elapsed >= NXStartupScreen::kPrewarmStart);
    }
    else
    {
      s_startup_presentation = false;
      SwitchUIAudio::StopBootAudio();
      ImGuiFullscreen::SetBackgroundProgressSuppressed(false);
    }
  }
  ImGuiFullscreen::SetBackgroundProgressSuppressed(splash_active);

  if (!splash_active || prewarm_dashboard || splash_overlay > 0.0f)
  {
    if (!s_dashboard_initialized) {
      s_favorites = Host::GetBaseStringListSetting("GameList", "NXFavorites");
      s_dashboard_initialized = true;
    }
    if (home) s_dashboard_page = DashboardPage::Home;
    else if (s_dashboard_page == DashboardPage::Home) s_dashboard_page = DashboardPage::Library;
    if (s_post_game_reset)
    {
      s_post_game_reset = false;
      s_index_dirty = true;
      FocusDefaultZoneForPage(s_dashboard_page);
    }
    if (s_dashboard_page == DashboardPage::Home &&
        s_focus_zone != FocusZone::HomeHero && s_focus_zone != FocusZone::HomeRecent &&
        s_focus_zone != FocusZone::HomeFavorites)
    {
      EnterZone(FocusZone::HomeHero);
    }
    const ImGuiWindowFlags dash_flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                        ((splash_active || AnyOverlayActive()) ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0);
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
        ImGui::GetWindowDrawList()->AddRectFilled(Point(0, 72), Point(1280, 654), Ink(veil));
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
          } else if (s_focus_zone == FocusZone::HomeRecent || s_focus_zone == FocusZone::HomeFavorites) {
            EnterZone(FocusZone::HomeHero);
          } else if (s_focus_zone == FocusZone::LibToolbar) {
            EnterZone(FocusZone::LibGrid, true);
          } else if (s_focus_zone == FocusZone::TrophyToolbar) {
            EnterZone(FocusZone::TrophyList, true);
          } else if (is_home) {
            s_current_main_window = MainWindowType::Exit;
            QueueResetFocus();
          } else {
            DashboardPageTo(DashboardPage::Home);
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

    DrawDiscContextMenu();
  }

  if (splash_active)
  {
    const float elapsed = static_cast<float>(ImGui::GetTime() - s_startup_time);
    if (splash_overlay > 0.0f)
    {
      ImVec4 veil = UIBackgroundColor;
      veil.w = (1.0f - NXStartupScreen::Smoothstep(splash_overlay)) * 0.25f;
      ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, Ink(veil));
    }
    NXStartupScreen::Draw(ImGui::GetForegroundDrawList(), ImGui::GetIO().DisplaySize, elapsed, s_reduce_animations,
                          g_large_font, g_medium_font, ImGuiManager::GetFixedFont());
  }
}

} // namespace FullscreenUI
