// SPDX-FileCopyrightText: 2019-2024 Connor McLaughlin <stenzek@gmail.com>
// SPDX-License-Identifier: (GPL-3.0 OR CC-BY-NC-ND-4.0)

#define IMGUI_DEFINE_MATH_OPERATORS

#include "fullscreen_ui.h"
#include "achievements.h"
#include "achievement_support.h"
#include "bios.h"
#include "cheats.h"
#include "controller.h"
#include "core/memory_card_image.h"
#include "cpu_core.h"
#include "game_list.h"
#include "gpu.h"
#include "host.h"
#include "resources.h"
#include "settings.h"
#include "system.h"

#include "scmversion/scmversion.h"

#include "util/cd_image.h"
#include "util/gpu_device.h"
#include "util/imgui_fullscreen.h"
#include "util/nx_slider.h"
#include "util/imgui_manager.h"
#include "util/ini_settings_interface.h"
#include "util/input_manager.h"
#include "util/postprocessing.h"
#ifdef __SWITCH__
#include "nx_artwork.h"
#include "nx_trophies.h"
#include "nx_ui_assets.h"
#include "nx_lava_background.h"
#include "nx_startup_screen.h"
#include "nx_compatibility.h"
#include "nx_card_storage.h"
#include "nx_dashboard_navigation.h"
#include "common/switch_startup.h"
#include <future>
#include "util/switch_input_source.h"
#include "util/switch_shortcuts.h"
#include "util/switch_ui_audio.h"
#include "game_database.h"
#endif

#include "common/byte_stream.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/log.h"
#include "common/path.h"
#include "common/small_string.h"
#include "common/string_util.h"
#include "common/threading.h"

#include "IconsFontAwesome5.h"
#include "IconsPromptFont.h"
#include "fmt/chrono.h"
#include "fmt/format.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"

#include <atomic>
#include <bitset>
#include <unordered_map>
#include <utility>
#include <vector>

Log_SetChannel(FullscreenUI);

#define TR_CONTEXT "FullscreenUI"

namespace {
template<size_t L>
class IconStackString : public SmallStackString<L>
{
public:
  ALWAYS_INLINE IconStackString(const char* icon, const char* str)
  {
    SmallStackString<L>::format("{} {}", icon, Host::TranslateToStringView(TR_CONTEXT, str));
  }
  ALWAYS_INLINE IconStackString(const char* icon, const char* str, const char* suffix)
  {
    SmallStackString<L>::format("{} {}##{}", icon, Host::TranslateToStringView(TR_CONTEXT, str), suffix);
  }
};
} // namespace

#define FSUI_ICONSTR(icon, str) IconStackString<128>(icon, str).c_str()
#define FSUI_STR(str) Host::TranslateToString(TR_CONTEXT, str)
#define FSUI_CSTR(str) Host::TranslateToCString(TR_CONTEXT, str)
#define FSUI_VSTR(str) Host::TranslateToStringView(TR_CONTEXT, str)
#define FSUI_FSTR(str) fmt::runtime(Host::TranslateToStringView(TR_CONTEXT, str))
#define FSUI_NSTR(str) str

#ifdef __SWITCH__
static constexpr bool DEFAULT_SWAP_CONFIRM_CANCEL = true;
static constexpr int DEFAULT_LIBRARY_SORT = 2; // Title
#else
static constexpr bool DEFAULT_SWAP_CONFIRM_CANCEL = false;
static constexpr int DEFAULT_LIBRARY_SORT = 0;
#endif

const char* ConfirmKeyIcon()
{
  return ImGuiManager::GetSwapConfirmCancel()
#ifdef __SWITCH__
             ^ true
#endif
           ?
           ICON_PF_BUTTON_B :
           ICON_PF_BUTTON_A;
}

const char* CancelKeyIcon()
{
  return ImGuiManager::GetSwapConfirmCancel()
#ifdef __SWITCH__
             ^ true
#endif
           ?
           ICON_PF_BUTTON_A :
           ICON_PF_BUTTON_B;
}

#ifdef __SWITCH__
static constexpr const char* ICON_MENU_KEY = ICON_PF_BUTTON_Y;
static constexpr const char* ICON_TEXT_KEY = ICON_PF_BUTTON_X;
static constexpr const char* ICON_START_KEY = ICON_PF_PLUS;
#else
static constexpr const char* ICON_MENU_KEY = ICON_PF_BUTTON_X;
static constexpr const char* ICON_TEXT_KEY = ICON_PF_BUTTON_Y;
static constexpr const char* ICON_START_KEY = ICON_PF_BURGER_MENU;
#endif

using ImGuiFullscreen::g_large_font;
using ImGuiFullscreen::g_layout_padding_left;
using ImGuiFullscreen::g_layout_padding_top;
using ImGuiFullscreen::g_medium_font;
using ImGuiFullscreen::LAYOUT_FOOTER_HEIGHT;
using ImGuiFullscreen::LAYOUT_LARGE_FONT_SIZE;
using ImGuiFullscreen::LAYOUT_MEDIUM_FONT_SIZE;
using ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT;
using ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY;
using ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING;
using ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING;
using ImGuiFullscreen::LAYOUT_SCREEN_HEIGHT;
using ImGuiFullscreen::LAYOUT_SCREEN_WIDTH;
using ImGuiFullscreen::UIBackgroundColor;
using ImGuiFullscreen::UIBackgroundHighlightColor;
using ImGuiFullscreen::UIBackgroundLineColor;
using ImGuiFullscreen::UIBackgroundTextColor;
using ImGuiFullscreen::UIDisabledColor;
using ImGuiFullscreen::UIPrimaryColor;
using ImGuiFullscreen::UIPrimaryDarkColor;
using ImGuiFullscreen::UIPrimaryLightColor;
using ImGuiFullscreen::UIPrimaryLineColor;
using ImGuiFullscreen::UIPrimaryTextColor;
using ImGuiFullscreen::UISecondaryColor;
using ImGuiFullscreen::UISecondaryStrongColor;
using ImGuiFullscreen::UISecondaryTextColor;
using ImGuiFullscreen::UISecondaryWeakColor;
using ImGuiFullscreen::UITextHighlightColor;

using ImGuiFullscreen::ActiveButton;
using ImGuiFullscreen::AddNotification;
using ImGuiFullscreen::BeginFullscreenColumns;
using ImGuiFullscreen::BeginFullscreenColumnWindow;
using ImGuiFullscreen::BeginFullscreenWindow;
using ImGuiFullscreen::BeginHorizontalMenu;
using ImGuiFullscreen::BeginMenuButtons;
using ImGuiFullscreen::BeginNavBar;
using ImGuiFullscreen::CenterImage;
using ImGuiFullscreen::CloseChoiceDialog;
using ImGuiFullscreen::CloseFileSelector;
using ImGuiFullscreen::DrawShadowedText;
using ImGuiFullscreen::EndFullscreenColumns;
using ImGuiFullscreen::EndFullscreenColumnWindow;
using ImGuiFullscreen::EndFullscreenWindow;
using ImGuiFullscreen::EndHorizontalMenu;
using ImGuiFullscreen::EndMenuButtons;
using ImGuiFullscreen::EndNavBar;
using ImGuiFullscreen::EnumChoiceButton;
using ImGuiFullscreen::FloatingButton;
using ImGuiFullscreen::ForceKeyNavEnabled;
using ImGuiFullscreen::GetCachedTexture;
using ImGuiFullscreen::GetCachedTextureAsync;
using ImGuiFullscreen::GetPlaceholderTexture;
using ImGuiFullscreen::HorizontalMenuItem;
using ImGuiFullscreen::IsFocusResetQueued;
using ImGuiFullscreen::IsGamepadInputSource;
using ImGuiFullscreen::LayoutScale;
using ImGuiFullscreen::LoadTexture;
using ImGuiFullscreen::MenuButton;
using ImGuiFullscreen::MenuButtonFrame;
using ImGuiFullscreen::MenuButtonWithoutSummary;
using ImGuiFullscreen::MenuButtonWithValue;
using ImGuiFullscreen::MenuHeading;
using ImGuiFullscreen::MenuHeadingButton;
using ImGuiFullscreen::MenuImageButton;
using ImGuiFullscreen::ModAlpha;
using ImGuiFullscreen::MulAlpha;
using ImGuiFullscreen::NavButton;
using ImGuiFullscreen::NavTab;
using ImGuiFullscreen::NavTitle;
using ImGuiFullscreen::OpenAnchoredChoiceDialog;
using ImGuiFullscreen::OpenChoiceDialog;
using ImGuiFullscreen::OpenConfirmMessageDialog;
using ImGuiFullscreen::OpenFileSelector;
using ImGuiFullscreen::OpenInputStringDialog;
using ImGuiFullscreen::PopPrimaryColor;
using ImGuiFullscreen::PushPrimaryColor;
using ImGuiFullscreen::QueueResetFocus;
using ImGuiFullscreen::RangeButton;
using ImGuiFullscreen::ResetFocusHere;
using ImGuiFullscreen::RightAlignNavButtons;
using ImGuiFullscreen::SetFullscreenFooterText;
using ImGuiFullscreen::ShowToast;
using ImGuiFullscreen::ThreeWayToggleButton;
using ImGuiFullscreen::ToggleButton;
using ImGuiFullscreen::WantsToCloseMenu;

#ifndef __ANDROID__
namespace FullscreenUI {
enum class MainWindowType
{
  None,
  Landing,
  StartGame,
  Exit,
  GameList,
  GameListSettings,
  Settings,
  PauseMenu,
  Achievements,
  Leaderboards,
};

enum class PauseSubMenu
{
  None,
  Exit,
  Achievements,
#ifdef __SWITCH__
  More,
  Audio,
#endif
};

enum class SettingsPage
{
  Summary,
#ifdef __SWITCH__
  QuickSettings,
#endif
  Interface,
  Console,
  Emulation,
  BIOS,
  Controller,
  Hotkey,
  MemoryCards,
  Display,
  PostProcessing,
  Audio,
  Achievements,
  Advanced,
  Count
};

enum class GameListView
{
  Grid,
  List,
  Count
};

struct PostProcessingStageInfo
{
  std::string name;
  std::vector<PostProcessing::ShaderOption> options;
};

//////////////////////////////////////////////////////////////////////////
// Main
//////////////////////////////////////////////////////////////////////////
static void PauseForMenuOpen(bool set_pause_menu_open);
static bool AreAnyDialogsOpen();
static void ClosePauseMenu();
static void OpenPauseSubMenu(PauseSubMenu submenu);
static void DrawLandingTemplate(ImVec2* menu_pos, ImVec2* menu_size);
static void DrawLandingWindow();
static void DrawStartGameWindow();
static void DrawExitWindow();
static void DrawPauseMenu();
static void ExitFullscreenAndOpenURL(const std::string_view& url);
static void CopyTextToClipboard(std::string title, const std::string_view& text);
static void DrawAboutWindow();
static void OpenAboutWindow();
static void FixStateIfPaused();
static void GetStandardSelectionFooterText(SmallStringBase& dest, bool back_instead_of_cancel);

static MainWindowType s_current_main_window = MainWindowType::None;
static PauseSubMenu s_current_pause_submenu = PauseSubMenu::None;
static std::string s_current_game_subtitle;
static bool s_initialized = false;
static bool s_tried_to_initialize = false;
static bool s_pause_menu_was_open = false;
static bool s_was_paused_on_quick_menu_open = false;
static bool s_about_window_open = false;

//////////////////////////////////////////////////////////////////////////
// Resources
//////////////////////////////////////////////////////////////////////////
static bool LoadResources();
static void DestroyResources();

static std::shared_ptr<GPUTexture> s_app_icon_texture;
static std::array<std::shared_ptr<GPUTexture>, static_cast<u32>(GameDatabase::CompatibilityRating::Count)>
  s_game_compatibility_textures;
static std::shared_ptr<GPUTexture> s_fallback_disc_texture;
static std::shared_ptr<GPUTexture> s_fallback_exe_texture;
static std::shared_ptr<GPUTexture> s_fallback_psf_texture;
static std::shared_ptr<GPUTexture> s_fallback_playlist_texture;

//////////////////////////////////////////////////////////////////////////
// Landing
//////////////////////////////////////////////////////////////////////////
static void SwitchToLanding();
static ImGuiFullscreen::FileSelectorFilters GetDiscImageFilters();
static void DoStartPath(std::string path, std::string state = std::string(),
                        std::optional<bool> fast_boot = std::nullopt);
static void DoResume();
static void DoStartFile();
static void DoStartBIOS();
static void DoStartDisc(std::string path);
static void DoStartDisc();
static void DoToggleFastForward();
static void DoShutdown(bool save_state);
static void DoReset();
static void DoChangeDiscFromFile();
static void DoChangeDisc();
static void DoRequestExit();
static void DoDesktopMode();
static void DoToggleFullscreen();
#ifdef __SWITCH__
static bool IsNXCheatManagerOpen();
static void OpenNXCheatManagerModal(const std::string& serial, const std::string& raw_title,
                                    const std::string& display_title, bool in_game);
static void DrawNXCheatManagerModal();
static bool IsNXArtworkOrForwarderModalOpen();
static void OpenNXArtworkModal(const GameList::Entry& e);
static void OpenNXForwarderModal(const std::string& path, const std::string& serial, const std::string& title,
                                 const std::string& cover);
static void OpenNXForwarderManagerModal();
static void OpenNXSteamGridDBKeyDialog(bool start_search_after_save = false);
static void StartNXBatchArtworkDownload();
static void DrawNXArtworkModals();
#endif
static void DoCheatsMenu();
static void DoToggleAnalogMode();

//////////////////////////////////////////////////////////////////////////
// Settings
//////////////////////////////////////////////////////////////////////////

static constexpr double INPUT_BINDING_TIMEOUT_SECONDS = 5.0;

static void ClearGameSettingsContext();
static void SwitchToSettings();
static void SwitchToGameSettings();
static void SwitchToGameSettings(const GameList::Entry* entry);
static void SwitchToGameSettingsForPath(const std::string& path);
static void SwitchToGameSettingsForSerial(const std::string_view& serial);
static void DrawSettingsWindow();
static void DrawSummarySettingsPage();
static void DrawInterfaceSettingsPage();
static void DrawBIOSSettingsPage();
static void DrawConsoleSettingsPage();
static void DrawEmulationSettingsPage();
static void DrawDisplaySettingsPage();
static void DrawPostProcessingSettingsPage();
static void DrawAudioSettingsPage();
static void DrawMemoryCardSettingsPage();
static void DrawControllerSettingsPage();
static void DrawHotkeySettingsPage();
static void DrawAchievementsSettingsPage();
#ifdef __SWITCH__
static void OpenAchievementSupportReport();
#endif
static void DrawAdvancedSettingsPage();

static bool IsEditingGameSettings(SettingsInterface* bsi);
static SettingsInterface* GetEditingSettingsInterface();
static SettingsInterface* GetEditingSettingsInterface(bool game_settings);
static void SetSettingsChanged(SettingsInterface* bsi);
static bool GetEffectiveBoolSetting(SettingsInterface* bsi, const char* section, const char* key, bool default_value);
static s32 GetEffectiveIntSetting(SettingsInterface* bsi, const char* section, const char* key, s32 default_value);
static u32 GetEffectiveUIntSetting(SettingsInterface* bsi, const char* section, const char* key, u32 default_value);
static float GetEffectiveFloatSetting(SettingsInterface* bsi, const char* section, const char* key,
                                      float default_value);
static TinyString GetEffectiveTinyStringSetting(SettingsInterface* bsi, const char* section, const char* key,
                                                const char* default_value);
static void DoCopyGameSettings();
static void DoClearGameSettings();
static void CopyGlobalControllerSettingsToGame();
static void ResetControllerSettings();
static void DoLoadInputProfile();
static void DoSaveInputProfile();
static void DoSaveNewInputProfile();
static void DoSaveInputProfile(const std::string& name);

static bool DrawToggleSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                              const char* key, bool default_value, bool enabled = true, bool allow_tristate = true,
                              float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT, ImFont* font = g_large_font,
                              ImFont* summary_font = g_medium_font);
static void DrawIntListSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                               const char* key, int default_value, const char* const* options, size_t option_count,
                               bool translate_options, int option_offset = 0, bool enabled = true,
                               float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT, ImFont* font = g_large_font,
                               ImFont* summary_font = g_medium_font, const char* tr_context = TR_CONTEXT);
static void DrawIntRangeSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                const char* key, int default_value, int min_value, int max_value,
                                const char* format = "%d", bool enabled = true,
                                float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT, ImFont* font = g_large_font,
                                ImFont* summary_font = g_medium_font);
static void DrawIntSpinBoxSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                  const char* key, int default_value, int min_value, int max_value, int step_value,
                                  const char* format = "%d", bool enabled = true,
                                  float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                                  ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);
static void DrawFloatRangeSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                  const char* key, float default_value, float min_value, float max_value,
                                  const char* format = "%f", float multiplier = 1.0f, bool enabled = true,
                                  float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                                  ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);
static void DrawFloatSpinBoxSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                    const char* key, float default_value, float min_value, float max_value,
                                    float step_value, float multiplier, const char* format = "%f", bool enabled = true,
                                    float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                                    ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);
#if 0
static void DrawIntRectSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                               const char* left_key, int default_left, const char* top_key, int default_top,
                               const char* right_key, int default_right, const char* bottom_key, int default_bottom,
                               int min_value, int max_value, const char* format = "%d", bool enabled = true,
                               float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT, ImFont* font = g_large_font,
                               ImFont* summary_font = g_medium_font);
static void DrawStringListSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                  const char* key, const char* default_value, const char* const* options,
                                  const char* const* option_values, size_t option_count, bool enabled = true,
                                  float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                                  ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);
#endif
template<typename DataType, typename SizeType>
static void DrawEnumSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                            const char* key, DataType default_value,
                            std::optional<DataType> (*from_string_function)(const char* str),
                            const char* (*to_string_function)(DataType value),
                            const char* (*to_display_string_function)(DataType value), SizeType option_count,
                            bool enabled = true, float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                            ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);
static void DrawFloatListSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                 const char* key, float default_value, const char* const* options,
                                 const float* option_values, size_t option_count, bool translate_options,
                                 bool enabled = true, float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                                 ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);
static void DrawFolderSetting(SettingsInterface* bsi, const char* title, const char* section, const char* key,
                              const std::string& runtime_var, float height = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                              ImFont* font = g_large_font, ImFont* summary_font = g_medium_font);

static void PopulateGraphicsAdapterList();
static void PopulateGameListDirectoryCache(SettingsInterface* si);
static void PopulatePostProcessingChain(SettingsInterface* si);
static void BeginInputBinding(SettingsInterface* bsi, InputBindingInfo::Type type, const std::string_view& section,
                              const std::string_view& key, const std::string_view& display_name);
static void DrawInputBindingWindow();
static void DrawInputBindingButton(SettingsInterface* bsi, InputBindingInfo::Type type, const char* section,
                                   const char* name, const char* display_name, const char* icon_name,
                                   bool show_type = true);
static void ClearInputBindingVariables();
static void StartAutomaticBinding(u32 port);

static SettingsPage s_settings_page = SettingsPage::Interface;
static std::unique_ptr<INISettingsInterface> s_game_settings_interface;
static std::unique_ptr<GameList::Entry> s_game_settings_entry;
static std::vector<std::pair<std::string, bool>> s_game_list_directories_cache;
static std::vector<std::string> s_graphics_adapter_list_cache;
static std::vector<std::string> s_fullscreen_mode_list_cache;
static std::vector<PostProcessingStageInfo> s_postprocessing_stages;
static std::vector<const HotkeyInfo*> s_hotkey_list_cache;
static std::atomic_bool s_settings_changed{false};
static std::atomic_bool s_game_settings_changed{false};
static InputBindingInfo::Type s_input_binding_type = InputBindingInfo::Type::Unknown;
static std::string s_input_binding_section;
static std::string s_input_binding_key;
static std::string s_input_binding_display_name;
static std::vector<InputBindingKey> s_input_binding_new_bindings;
static std::vector<std::pair<InputBindingKey, std::pair<float, float>>> s_input_binding_value_ranges;
static Common::Timer s_input_binding_timer;

//////////////////////////////////////////////////////////////////////////
// Save State List
//////////////////////////////////////////////////////////////////////////
struct SaveStateListEntry
{
  std::string title;
  std::string summary;
  std::string path;
  std::unique_ptr<GPUTexture> preview_texture;
  time_t timestamp;
  s32 slot;
  bool global;
};

static void InitializePlaceholderSaveStateListEntry(SaveStateListEntry* li, const std::string& serial, s32 slot,
                                                    bool global);
static bool InitializeSaveStateListEntryFromSerial(SaveStateListEntry* li, const std::string& serial, s32 slot,
                                                   bool global);
static bool InitializeSaveStateListEntryFromPath(SaveStateListEntry* li, std::string path, s32 slot, bool global);
static void PopulateSaveStateScreenshot(SaveStateListEntry* li, const ExtendedSaveStateInfo* ssi);
static void ClearSaveStateEntryList();
static u32 PopulateSaveStateListEntries(const std::string& title, const std::string& serial);
static bool OpenLoadStateSelectorForGame(const std::string& game_path);
static bool OpenSaveStateSelector(bool is_loading);
static void CloseSaveStateSelector();
static void DrawSaveStateSelector(bool is_loading);
static bool OpenLoadStateSelectorForGameResume(const GameList::Entry* entry);
static void DrawResumeStateSelector();
static void DoLoadState(std::string path);
static void DoSaveState(s32 slot, bool global);

static std::vector<SaveStateListEntry> s_save_state_selector_slots;
static std::string s_save_state_selector_game_path;
static s32 s_save_state_selector_submenu_index = -1;
static bool s_save_state_selector_open = false;
static bool s_save_state_selector_loading = true;
static bool s_save_state_selector_resuming = false;

//////////////////////////////////////////////////////////////////////////
// Game List
//////////////////////////////////////////////////////////////////////////
static void DrawGameListWindow();
static void DrawGameList(const ImVec2& heading_size);
static void DrawGameGrid(const ImVec2& heading_size);
static void HandleGameListActivate(const GameList::Entry* entry);
static void HandleGameListOptions(const GameList::Entry* entry);
static void DrawGameListSettingsWindow();
static void SwitchToGameList();
static void PopulateGameListEntryList();
static GPUTexture* GetTextureForGameListEntryType(GameList::EntryType type);
static GPUTexture* GetGameListCover(const GameList::Entry* entry);
static GPUTexture* GetCoverForCurrentGame();

// Lazily populated cover images.
static std::unordered_map<std::string, std::string> s_cover_image_map;
static std::vector<const GameList::Entry*> s_game_list_sorted_entries;
static GameListView s_game_list_view = GameListView::Grid;
} // namespace FullscreenUI

//////////////////////////////////////////////////////////////////////////
// Utility
//////////////////////////////////////////////////////////////////////////

void FullscreenUI::TimeToPrintableString(SmallStringBase* str, time_t t)
{
  struct tm lt = {};
#ifdef _MSC_VER
  localtime_s(&lt, &t);
#else
  localtime_r(&t, &lt);
#endif

  char buf[256];
  std::strftime(buf, sizeof(buf), "%c", &lt);
  str->assign(buf);
}

void FullscreenUI::GetStandardSelectionFooterText(SmallStringBase& dest, bool back_instead_of_cancel)
{
  if (IsGamepadInputSource())
  {
#ifdef __SWITCH__
    dest.format("D-Pad: Navigate   |   A: Select   |   B: {}", back_instead_of_cancel ? "Back" : "Cancel");
#else
    ImGuiFullscreen::CreateFooterTextString(
      dest,
      std::array{std::make_pair(ICON_PF_XBOX_DPAD_UP_DOWN, FSUI_VSTR("Change Selection")),
                 std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                 std::make_pair(CancelKeyIcon(), back_instead_of_cancel ? FSUI_VSTR("Back") : FSUI_VSTR("Cancel"))});
#endif
  }
  else
  {
    ImGuiFullscreen::CreateFooterTextString(
      dest, std::array{std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN, FSUI_VSTR("Change Selection")),
                       std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")),
                       std::make_pair(ICON_PF_ESC, back_instead_of_cancel ? FSUI_VSTR("Back") : FSUI_VSTR("Cancel"))});
  }
}

void FullscreenUI::SetStandardSelectionFooterText(bool back_instead_of_cancel)
{
  SmallString text;
  GetStandardSelectionFooterText(text, back_instead_of_cancel);
  ImGuiFullscreen::SetFullscreenFooterText(text);
}

void ImGuiFullscreen::GetChoiceDialogHelpText(SmallStringBase& dest)
{
  FullscreenUI::GetStandardSelectionFooterText(dest, false);
}

void ImGuiFullscreen::GetFileSelectorHelpText(SmallStringBase& dest)
{
  if (IsGamepadInputSource())
  {
#ifdef __SWITCH__
    dest.assign("D-Pad: Navigate   |   X: Parent   |   A: Select   |   B: Cancel");
#else
    ImGuiFullscreen::CreateFooterTextString(
      dest, std::array{std::make_pair(ICON_PF_XBOX_DPAD_UP_DOWN, FSUI_VSTR("Change Selection")),
                       std::make_pair(ICON_TEXT_KEY, FSUI_VSTR("Parent Directory")),
                       std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                       std::make_pair(CancelKeyIcon(), FSUI_VSTR("Cancel"))});
#endif
  }
  else
  {
    ImGuiFullscreen::CreateFooterTextString(
      dest,
      std::array{std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN, FSUI_VSTR("Change Selection")),
                 std::make_pair(ICON_PF_BACKSPACE, FSUI_VSTR("Parent Directory")),
                 std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")), std::make_pair(ICON_PF_ESC, FSUI_VSTR("Cancel"))});
  }
}

void ImGuiFullscreen::GetInputDialogHelpText(SmallStringBase& dest)
{
  if (IsGamepadInputSource())
  {
#ifdef __SWITCH__
    dest.assign("A: Select   |   B: Cancel");
#else
    CreateFooterTextString(dest, std::array{std::make_pair(ICON_PF_KEYBOARD, FSUI_VSTR("Enter Value")),
                                            std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                                            std::make_pair(CancelKeyIcon(), FSUI_VSTR("Cancel"))});
#endif
  }
  else
  {
    CreateFooterTextString(dest, std::array{std::make_pair(ICON_PF_KEYBOARD, FSUI_VSTR("Enter Value")),
                                            std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")),
                                            std::make_pair(ICON_PF_ESC, FSUI_VSTR("Cancel"))});
  }
}

//////////////////////////////////////////////////////////////////////////
// Main
//////////////////////////////////////////////////////////////////////////

#ifdef __SWITCH__
namespace FullscreenUI {
enum class NXTheme { Dark, Light, Anniversary };
static constexpr const char* s_theme_names[] = {"DuckStation Dark", "DuckStation Light", "PlayStation 30th Anniversary"};
static NXTheme s_theme;
static bool s_animate_symbols;
static bool s_reduce_animations;
static bool s_startup_presentation;
static double s_startup_time;
static float s_theme_fade = 1.0f;
static float s_quick_open_t = 1.0f;
static float s_quick_pill_y = -1.0f;
static bool s_nx_quick_graphics = false;
static int s_nx_quick_slot = 1;
static void DrawSwitchShell(bool home);
static void ResetDashboardMedia();
static bool RestoreDashboardPage();
static void CloseNXCard();
static void DrawGameListSettingsContent();
static void DrawSwitchSymbol(ImDrawList* dl, int shape, float x, float y, float r, ImU32 col, float stroke);
static void DrawSwitchControllersBar(ImDrawList* dl, float start_x);
static float MeasureSwitchButtonHint(const char* key, const char* label);
static float DrawSwitchButtonHint(ImDrawList* dl, float x, float y, const char* key, const char* label);
static void DrawSwitchActivePill(ImDrawList* dl, const ImVec2& a, const ImVec2& b, float rounding, bool focused);
static void RenderSwitchOverlayFooter(const char* footer_text);
static void DrawSwitchQuickFooter(ImDrawList* dl, std::span<const NXUIAssets::PromptItem> items);
static void DrawNXQuickSettingsPage(bool in_game);
static void ApplyNXAudioSettings(SettingsInterface* si)
{
  SwitchUIAudio::Config cfg;
  cfg.music_enabled = si->GetBoolValue("NXAudio", "MusicEnabled", true);
  cfg.music_volume = static_cast<u32>(std::clamp(si->GetIntValue("NXAudio", "MusicVolume", 50), 0, 100));
  cfg.sfx_enabled = si->GetBoolValue("NXAudio", "SfxEnabled", true);
  cfg.sfx_volume = static_cast<u32>(std::clamp(si->GetIntValue("NXAudio", "SfxVolume", 65), 0, 100));
  cfg.achievement_sfx_enabled = si->GetBoolValue("NXAudio", "AchievementSfxEnabled", true);
  SwitchUIAudio::UpdateConfig(cfg);
}
static SwitchUIAudio::Config LoadNXAudioSettings()
{
  SwitchUIAudio::Config cfg;
  cfg.music_enabled = Host::GetBaseBoolSettingValue("NXAudio", "MusicEnabled", true);
  cfg.music_volume = static_cast<u32>(std::clamp(Host::GetBaseIntSettingValue("NXAudio", "MusicVolume", 50), 0, 100));
  cfg.sfx_enabled = Host::GetBaseBoolSettingValue("NXAudio", "SfxEnabled", true);
  cfg.sfx_volume = static_cast<u32>(std::clamp(Host::GetBaseIntSettingValue("NXAudio", "SfxVolume", 65), 0, 100));
  cfg.achievement_sfx_enabled = Host::GetBaseBoolSettingValue("NXAudio", "AchievementSfxEnabled", true);
  return cfg;
}
static void DrawNXInterfaceAudioSection()
{
  SettingsInterface* base = Host::Internal::GetBaseSettingsLayer();
  if (!base)
    return;

  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading("Interface & Dashboard Audio (Global)");
  if (DrawToggleSetting(base, ICON_FA_HEADPHONES "  Dashboard Background Music",
                        "Play the original ambient soundtrack ('Glass Horizon') on menus. Separate from game audio. (Default: On)",
                        "NXAudio", "MusicEnabled", true))
    ApplyNXAudioSettings(base);
  {
    const bool m_on = base->GetBoolValue("NXAudio", "MusicEnabled", true);
    s32 mv = std::clamp(base->GetIntValue("NXAudio", "MusicVolume", 50), 0, 100);
    const char* m_summary = (!m_on || mv == 0)
      ? "Muted. Adjust 0-100% dashboard music volume independently of game audio. (Default: 50%)"
      : "Adjust 0-100% dashboard background music volume independently of game audio. (Default: 50%)";
    if (RangeButton(ICON_FA_VOLUME_DOWN "  Dashboard Music Volume", m_summary, &mv, 0, 100, 5, "%d%%",
                    true, ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT, g_large_font, g_medium_font,
                    "Muted", !m_on || mv == 0))
    {
      base->SetIntValue("NXAudio", "MusicVolume", mv);
      SetSettingsChanged(base);
      ApplyNXAudioSettings(base);
    }
  }
  if (DrawToggleSetting(base, ICON_FA_VOLUME_UP "  Navigation & UI Sounds",
                        "Play subtle sounds when moving, confirming, toggling, and opening menus. Separate from game audio. (Default: On)",
                        "NXAudio", "SfxEnabled", true))
  {
    ApplyNXAudioSettings(base);
    SwitchUIAudio::PlaySfx(base->GetBoolValue("NXAudio", "SfxEnabled", true) ? SwitchUIAudio::Sfx::ToggleOn
                                                                             : SwitchUIAudio::Sfx::ToggleOff);
  }
  {
    const bool s_on = base->GetBoolValue("NXAudio", "SfxEnabled", true);
    s32 sv = std::clamp(base->GetIntValue("NXAudio", "SfxVolume", 65), 0, 100);
    const char* s_summary = (!s_on || sv == 0)
      ? "Muted. Adjust 0-100% navigation effect volume independently of game audio. (Default: 65%)"
      : "Adjust 0-100% navigation & UI sound effect volume independently of game audio. (Default: 65%)";
    if (RangeButton(ICON_FA_VOLUME_UP "  Navigation Sound Volume", s_summary, &sv, 0, 100, 5, "%d%%",
                    true, ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT, g_large_font, g_medium_font,
                    "Muted", !s_on || sv == 0))
    {
      base->SetIntValue("NXAudio", "SfxVolume", sv);
      SetSettingsChanged(base);
      ApplyNXAudioSettings(base);
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
    }
  }
  if (DrawToggleSetting(base, ICON_FA_TROPHY "  Achievement Notification Sounds",
                        "Play celebratory chimes when unlocking trophies and Platinum mastery. (Default: On)",
                        "NXAudio", "AchievementSfxEnabled", true))
  {
    ApplyNXAudioSettings(base);
    if (base->GetBoolValue("NXAudio", "AchievementSfxEnabled", true))
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Trophy);
  }
  ImGuiFullscreen::EndMenuButtons();
}
static void DrawNXFramePacingSection()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();
  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading("Frame Pacing & Sync");
  DrawToggleSetting(bsi, ICON_FA_TV "  Vertical Sync (VSync)",
                    "Prevents screen tearing by syncing frames to the display refresh. Recommended: On. (Default: Off)",
                    "Display", "VSync", false);
  DrawToggleSetting(bsi, ICON_FA_LIGHTBULB "  Sync To Host Refresh Rate",
                    "Matches console timing closely to 60Hz when VSync is on. Helps smooth scrolling. (Default: Off)",
                    "Main", "SyncToHostRefreshRate", false);
  DrawToggleSetting(bsi, ICON_FA_TACHOMETER_ALT "  Optimal Frame Pacing",
                    "Smooths frame delivery on variable refresh displays. Usually keep Off on original Switch. (Default: Off)",
                    "Display", "OptimalFramePacing", false);
  const bool ofp = GetEffectiveBoolSetting(bsi, "Display", "OptimalFramePacing", false);
  DrawToggleSetting(bsi, ICON_FA_STOPWATCH_20 "  Reduce Input Latency",
                    "Delays frame start closer to display time for faster response. Only active with Optimal Frame Pacing. (Default: Off)",
                    "Display", "PreFrameSleep", false, ofp);
  DrawFloatRangeSetting(bsi, ICON_FA_BATTERY_FULL "  Frame Time Buffer",
                        "Safety margin added when Reduce Input Latency is active. (Default: 1.0 ms)",
                        "Display", "PreFrameSleepBuffer", Settings::DEFAULT_DISPLAY_PRE_FRAME_SLEEP_BUFFER,
                        0.0f, 20.0f, "%.1f ms", 1.0f,
                        ofp && GetEffectiveBoolSetting(bsi, "Display", "PreFrameSleep", false));
  ImGuiFullscreen::EndMenuButtons();
}
static void DrawNXSaveStateSettingsSection()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();
  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading("Save State Options");
  DrawToggleSetting(bsi, ICON_FA_SAVE "  Save State on Exit",
                    "Recommended: automatically saves your spot when exiting a game so Resume works on Home. (Default: On)",
                    "Main", "SaveStateOnExit", true);
  DrawToggleSetting(bsi, ICON_FA_HDD "  Compress Save States",
                    "Shrinks save state files on the SD card with minimal delay. Recommended: On. (Default: On)",
                    "Main", "CompressSaveStates", Settings::DEFAULT_SAVE_STATE_COMPRESSION);
  DrawToggleSetting(bsi, ICON_FA_COPY "  Create Save State Backups",
                    "Keeps a backup copy (.bak) whenever overwriting an existing save state slot. (Default: Off)",
                    "Main", "CreateSaveStateBackups", Settings::DEFAULT_SAVE_STATE_BACKUPS);
  ImGuiFullscreen::EndMenuButtons();
}
static void DrawNXPersonalizationPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface(false);
  ImGuiFullscreen::BeginMenuButtons();
  ImGuiFullscreen::MenuHeading("Appearance & Themes");
  if (MenuButtonWithValue(ICON_FA_PAINT_BRUSH "  Theme",
                          "Choose DuckStation Dark (OLED), Light Grey, or PlayStation 30th Anniversary. (Default: Dark)",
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
    });
  }
  if (DrawToggleSetting(bsi, ICON_FA_MAGIC "  Reduce Interface Animations",
                        "Minimize transitions, cross-fades, and floating motion. (Default: Off)",
                        "Main", "NXReduceAnimations", false))
  {
    s_reduce_animations = bsi->GetBoolValue("Main", "NXReduceAnimations", false);
    ImGuiFullscreen::SetReduceAnimations(s_reduce_animations);
  }
  if (DrawToggleSetting(bsi, ICON_FA_PALETTE "  Decorative Background Symbols",
                        "Slowly drift faint PlayStation symbols behind menus. (Default: On)",
                        "Main", "NXAmbientBackground", true))
    s_animate_symbols = bsi->GetBoolValue("Main", "NXAmbientBackground", true);
  DrawToggleSetting(bsi, ICON_FA_PLAY "  Startup Animation",
                    "Show the DuckStation-NX boot presentation when opening the launcher. (Default: On)",
                    "Main", "NXStartupPresentation", true);
  if (DrawToggleSetting(bsi, ICON_FA_SYNC "  Swap Confirm & Back Buttons",
                        "Swap A/B menu confirmation and cancel buttons. (Default: Off)",
                        "Main", "FullscreenGUISwapConfirmCancel", DEFAULT_SWAP_CONFIRM_CANCEL))
  {
    ImGuiManager::SetSwapConfirmCancel(
      bsi->GetBoolValue("Main", "FullscreenGUISwapConfirmCancel", DEFAULT_SWAP_CONFIRM_CANCEL));
  }
  MenuHeading("On-Screen Display");
  DrawIntSpinBoxSetting(bsi, ICON_FA_SEARCH "  OSD Scale",
                        "Size of on-screen messages and performance stats. (Default: 100%)",
                        "Display", "OSDScale", 100, 25, 500, 1, "%d%%");
  DrawToggleSetting(bsi, ICON_FA_LIST "  Show OSD Messages",
                    "Show notifications for save states, cheats, and screenshots. (Default: On)",
                    "Display", "ShowOSDMessages", true);
  DrawToggleSetting(bsi, ICON_FA_RULER "  Show FPS",
                    "Show live frames per second in the top-right corner during gameplay. (Default: Off)",
                    "Display", "ShowFPS", false);
  DrawToggleSetting(bsi, ICON_FA_CLOCK "  Show Speed",
                    "Show emulation speed percentage (100% = full speed). (Default: Off)",
                    "Display", "ShowSpeed", false);
  DrawToggleSetting(bsi, ICON_FA_RULER_VERTICAL "  Show Resolution",
                    "Show current internal rendering resolution. (Default: Off)",
                    "Display", "ShowResolution", false);
  DrawToggleSetting(bsi, ICON_FA_BATTERY_HALF "  Show CPU Usage",
                    "Show emulator CPU thread usage. (Default: Off)",
                    "Display", "ShowCPU", false);
  DrawToggleSetting(bsi, ICON_FA_SPINNER "  Show GPU Usage",
                    "Show Switch GPU usage during gameplay. (Default: Off)",
                    "Display", "ShowGPU", false);
  DrawToggleSetting(bsi, ICON_FA_BARS "  Show GPU Statistics",
                    "Show detailed PS1 GPU draw statistics. (Default: Off)",
                    "Display", "ShowGPUStatistics", false);
  DrawToggleSetting(bsi, ICON_FA_STOPWATCH "  Show Latency Statistics",
                    "Show input and audio latency readouts. (Default: Off)",
                    "Display", "ShowLatencyStatistics", false);
  DrawToggleSetting(bsi, ICON_FA_RULER_HORIZONTAL "  Show Frame Times",
                    "Show a live frame-time graph in the top-left corner. (Default: Off)",
                    "Display", "ShowFrameTimes", false);
  DrawToggleSetting(bsi, ICON_FA_GAMEPAD "  Show Controller Input",
                    "Show live button presses in the bottom-left corner. (Default: Off)",
                    "Display", "ShowInputs", false);
  ImGuiFullscreen::EndMenuButtons();
}
}
#endif

bool FullscreenUI::Initialize()
{
  if (s_initialized)
    return true;

  if (s_tried_to_initialize)
    return false;

#ifdef __SWITCH__
  s_theme = static_cast<NXTheme>(std::clamp(Host::GetBaseIntSettingValue("Main", "NXTheme",
    Host::GetBaseBoolSettingValue("Main", "UseLightFullscreenUITheme", false) ? 1 : 0), 0, 2));
  s_animate_symbols = Host::GetBaseBoolSettingValue("Main", "NXAmbientBackground", true);
  s_reduce_animations = Host::GetBaseBoolSettingValue("Main", "NXReduceAnimations", false);
  s_startup_presentation = Host::GetBaseBoolSettingValue("Main", "NXStartupPresentation", true);
  s_startup_time = -1.0;
  ImGuiFullscreen::SetReduceAnimations(s_reduce_animations);
  ImGuiFullscreen::SetTheme(s_theme != NXTheme::Dark, s_theme == NXTheme::Anniversary);
  SwitchUIAudio::Initialize(LoadNXAudioSettings());
#else
  ImGuiFullscreen::SetTheme(Host::GetBaseBoolSettingValue("Main", "UseLightFullscreenUITheme", false));
#endif
  ImGuiManager::SetSwapConfirmCancel(
    Host::GetBaseBoolSettingValue("Main", "FullscreenGUISwapConfirmCancel", DEFAULT_SWAP_CONFIRM_CANCEL));
  ImGuiFullscreen::UpdateLayoutScale();

  if (!ImGuiManager::AddFullscreenFontsIfMissing() || !ImGuiFullscreen::Initialize("images/placeholder.png") ||
      !LoadResources())
  {
    DestroyResources();
    ImGuiFullscreen::Shutdown();
    s_tried_to_initialize = true;
    return false;
  }

  s_initialized = true;
  s_current_main_window = MainWindowType::None;
  s_current_pause_submenu = PauseSubMenu::None;
  s_pause_menu_was_open = false;
  s_was_paused_on_quick_menu_open = false;
  s_about_window_open = false;
  s_hotkey_list_cache = InputManager::GetHotkeyList();

  if (!System::IsValid())
    SwitchToLanding();

  if (!System::IsRunning())
    Host::OnIdleStateChanged();

  ForceKeyNavEnabled();
  return true;
}

bool FullscreenUI::IsInitialized()
{
  return s_initialized;
}

bool FullscreenUI::HasActiveWindow()
{
  return s_initialized && (s_current_main_window != MainWindowType::None || AreAnyDialogsOpen());
}

bool FullscreenUI::AreAnyDialogsOpen()
{
  return (s_save_state_selector_open || s_about_window_open ||
          s_input_binding_type != InputBindingInfo::Type::Unknown ||
#ifdef __SWITCH__
          IsNXCheatManagerOpen() || IsNXArtworkOrForwarderModalOpen() ||
#endif
          ImGuiFullscreen::IsChoiceDialogOpen() ||
          ImGuiFullscreen::IsFileSelectorOpen() || ImGuiFullscreen::IsInputDialogOpen() ||
          ImGuiFullscreen::IsMessageBoxDialogOpen());
}

void FullscreenUI::CheckForConfigChanges(const Settings& old_settings)
{
  if (!IsInitialized())
    return;

  // If achievements got disabled, we might have the menu open...
  // That means we're going to be reading achievement state.
  if (old_settings.achievements_enabled && !g_settings.achievements_enabled)
  {
    if (s_current_main_window == MainWindowType::Achievements || s_current_main_window == MainWindowType::Leaderboards)
      ReturnToPreviousWindow();
  }
}

void FullscreenUI::OnSystemStarted()
{
  if (!IsInitialized())
    return;

#ifdef __SWITCH__
  CloseNXCard();
  ResetDashboardMedia();
  s_startup_presentation = false;
#endif
  s_current_main_window = MainWindowType::None;
  QueueResetFocus();
}

void FullscreenUI::OnSystemPaused()
{
  // noop
}

void FullscreenUI::OnSystemResumed()
{
  // get rid of pause menu if we unpaused another way
  if (s_current_main_window == MainWindowType::PauseMenu)
    ClosePauseMenu();
}

void FullscreenUI::OnSystemDestroyed()
{
  if (!IsInitialized())
    return;

  s_pause_menu_was_open = false;
  s_was_paused_on_quick_menu_open = false;
  s_current_pause_submenu = PauseSubMenu::None;
  SwitchToLanding();
}

void FullscreenUI::OnRunningGameChanged()
{
  if (!IsInitialized())
    return;

  const std::string& path = System::GetDiscPath();
  const std::string& serial = System::GetGameSerial();
  if (!serial.empty())
    s_current_game_subtitle = fmt::format("{0} - {1}", serial, Path::GetFileName(path));
  else
    s_current_game_subtitle = {};
}

void FullscreenUI::PauseForMenuOpen(bool set_pause_menu_open)
{
  s_was_paused_on_quick_menu_open = (System::GetState() == System::State::Paused);
  if (!s_was_paused_on_quick_menu_open)
    Host::RunOnCPUThread([]() { System::PauseSystem(true); });

  s_pause_menu_was_open |= set_pause_menu_open;
}

void FullscreenUI::OpenPauseMenu()
{
  if (!System::IsValid())
    return;

  if (!Initialize() || s_current_main_window != MainWindowType::None)
    return;

#ifdef __SWITCH__
  if (Host::GetBaseBoolSettingValue("Main", "NXHardwareTest", false))
  {
    SwitchStartup::Detail("pause sample fps=%.2f vps=%.2f speed=%.2f frame_ms=%.2f range_ms=%.2f..%.2f",
      System::GetFPS(), System::GetVPS(), System::GetEmulationSpeed(), System::GetAverageFrameTime(),
      System::GetMinimumFrameTime(), System::GetMaximumFrameTime());
    SwitchStartup::ReportClockRates();
  }
#endif
  PauseForMenuOpen(true);
  s_current_main_window = MainWindowType::PauseMenu;
  s_current_pause_submenu = PauseSubMenu::None;
#ifdef __SWITCH__
  s_quick_open_t = s_reduce_animations ? 1.0f : 0.0f;
  s_quick_pill_y = -1.0f;
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
#endif
  QueueResetFocus();
  ForceKeyNavEnabled();
  FixStateIfPaused();
}

void FullscreenUI::FixStateIfPaused()
{
  if (!System::IsValid() || System::IsRunning())
    return;

  // When we're paused, we won't have trickled the key up event for escape yet. Do it now.
  ImGui::UpdateInputEvents(false);

  Host::OnIdleStateChanged();
  Host::RunOnCPUThread([]() {
    if (System::IsValid())
    {
      // Why twice? To clear the "wants keyboard input" flag.
      System::InvalidateDisplay();
      System::InvalidateDisplay();
    }
  });
}

void FullscreenUI::ClosePauseMenu()
{
  if (!IsInitialized() || !System::IsValid())
    return;

  if (System::GetState() == System::State::Paused && !s_was_paused_on_quick_menu_open)
    Host::RunOnCPUThread([]() { System::PauseSystem(false); });

  s_current_main_window = MainWindowType::None;
  s_current_pause_submenu = PauseSubMenu::None;
  s_pause_menu_was_open = false;
  QueueResetFocus();
  FixStateIfPaused();
}

void FullscreenUI::OpenPauseSubMenu(PauseSubMenu submenu)
{
  s_current_main_window = MainWindowType::PauseMenu;
  s_current_pause_submenu = submenu;
  QueueResetFocus();
}

void FullscreenUI::Shutdown()
{
#ifdef __SWITCH__
  SwitchUIAudio::Shutdown();
  CloseNXCard();
  ResetDashboardMedia();
#endif
  Achievements::ClearUIState();
  CloseSaveStateSelector();
  s_cover_image_map.clear();
  s_game_list_sorted_entries = {};
  s_game_list_directories_cache = {};
  s_postprocessing_stages = {};
  s_fullscreen_mode_list_cache = {};
  s_graphics_adapter_list_cache = {};
  s_hotkey_list_cache = {};
  s_current_game_subtitle = {};
  DestroyResources();
  ImGuiFullscreen::Shutdown();
  s_initialized = false;
  s_tried_to_initialize = false;
}

void FullscreenUI::Render()
{
  if (!s_initialized)
    return;

  ImGuiFullscreen::UploadAsyncTextures();

  ImGuiFullscreen::BeginLayout();

  // Primed achievements must come first, because we don't want the pause screen to be behind them.
  if (s_current_main_window == MainWindowType::None)
    Achievements::DrawGameOverlays();

  switch (s_current_main_window)
  {
    case MainWindowType::Landing:
#ifdef __SWITCH__
      DrawSwitchShell(true);
#else
      DrawLandingWindow();
#endif
      break;
    case MainWindowType::StartGame:
      DrawStartGameWindow();
      break;
    case MainWindowType::Exit:
      DrawExitWindow();
      break;
    case MainWindowType::GameList:
#ifdef __SWITCH__
      DrawSwitchShell(false);
#else
      DrawGameListWindow();
#endif
      break;
    case MainWindowType::GameListSettings:
      DrawGameListSettingsWindow();
      break;
    case MainWindowType::Settings:
      DrawSettingsWindow();
      break;
    case MainWindowType::PauseMenu:
      DrawPauseMenu();
      break;
    case MainWindowType::Achievements:
      Achievements::DrawAchievementsWindow();
      break;
    case MainWindowType::Leaderboards:
      Achievements::DrawLeaderboardsWindow();
      break;
    default:
      break;
  }

  if (s_save_state_selector_open)
  {
    if (s_save_state_selector_resuming)
      DrawResumeStateSelector();
    else
      DrawSaveStateSelector(s_save_state_selector_loading);
  }

  if (s_about_window_open)
    DrawAboutWindow();

  if (s_input_binding_type != InputBindingInfo::Type::Unknown)
    DrawInputBindingWindow();

#ifdef __SWITCH__
  if (IsNXCheatManagerOpen())
    DrawNXCheatManagerModal();
  DrawNXArtworkModals();
#endif

  ImGuiFullscreen::EndLayout();

  if (!ImGuiFullscreen::IsSliderAdjusting())
  {
    if (s_settings_changed.load(std::memory_order_relaxed))
    {
      Host::CommitBaseSettingChanges();
      Host::RunOnCPUThread([]() { System::ApplySettings(false); });
      s_settings_changed.store(false, std::memory_order_release);
    }
    if (s_game_settings_changed.load(std::memory_order_relaxed))
    {
      if (s_game_settings_interface)
      {
        s_game_settings_interface->Save();
        if (System::IsValid())
          Host::RunOnCPUThread([]() { System::ReloadGameSettings(false); });
      }
      s_game_settings_changed.store(false, std::memory_order_release);
    }
  }

  ImGuiFullscreen::ResetCloseMenuIfNeeded();
}

void FullscreenUI::InvalidateCoverCache()
{
  if (!IsInitialized())
    return;

  Host::RunOnCPUThread([]() { s_cover_image_map.clear(); });
}

void FullscreenUI::ClearGameSettingsContext()
{
  if (s_game_settings_changed.load(std::memory_order_relaxed))
  {
    if (s_game_settings_interface)
    {
      s_game_settings_interface->Save();
      if (System::IsValid())
        Host::RunOnCPUThread([]() { System::ReloadGameSettings(false); });
    }
    s_game_settings_changed.store(false, std::memory_order_release);
  }
  s_game_settings_entry.reset();
  s_game_settings_interface.reset();
}

void FullscreenUI::ReturnToPreviousWindow()
{
  if (s_current_main_window == MainWindowType::Settings)
    ClearGameSettingsContext();
#ifdef __SWITCH__
  if (!System::IsValid() && RestoreDashboardPage())
    return;
#endif
  if (System::IsValid() && s_pause_menu_was_open)
  {
    s_current_main_window = MainWindowType::PauseMenu;
    QueueResetFocus();
  }
  else
  {
    ReturnToMainWindow();
  }
}

void FullscreenUI::ReturnToMainWindow()
{
  ClosePauseMenu();
  s_current_main_window = System::IsValid() ? MainWindowType::None : MainWindowType::Landing;
  FixStateIfPaused();
}

bool FullscreenUI::LoadResources()
{
  s_app_icon_texture = LoadTexture("images/duck.png");

  s_fallback_disc_texture = LoadTexture("fullscreenui/media-cdrom.png");
  s_fallback_exe_texture = LoadTexture("fullscreenui/applications-system.png");
  s_fallback_psf_texture = LoadTexture("fullscreenui/multimedia-player.png");
  s_fallback_playlist_texture = LoadTexture("fullscreenui/address-book-new.png");

  for (u32 i = 0; i < static_cast<u32>(GameDatabase::CompatibilityRating::Count); i++)
    s_game_compatibility_textures[i] = LoadTexture(TinyString::from_format("fullscreenui/star-{}.png", i).c_str());

#ifdef __SWITCH__
  NXUIAssets::Initialize();
  ImGuiFullscreen::SetSwitchFooterRenderer(&RenderSwitchOverlayFooter);
#endif
  return true;
}

void FullscreenUI::DestroyResources()
{
#ifdef __SWITCH__
  ImGuiFullscreen::SetSwitchFooterRenderer(nullptr);
  NXUIAssets::Shutdown();
#endif
  s_app_icon_texture.reset();
  s_fallback_playlist_texture.reset();
  s_fallback_psf_texture.reset();
  s_fallback_exe_texture.reset();
  s_fallback_disc_texture.reset();
  for (auto& tex : s_game_compatibility_textures)
    tex.reset();
}

//////////////////////////////////////////////////////////////////////////
// Utility
//////////////////////////////////////////////////////////////////////////

ImGuiFullscreen::FileSelectorFilters FullscreenUI::GetDiscImageFilters()
{
  return {"*.bin",    "*.cue", "*.iso", "*.img",     "*.chd", "*.ecm", "*.mds", "*.psexe",
          "*.ps-exe", "*.exe", "*.psf", "*.minipsf", "*.m3u", "*.pbp", "*.PBP"};
}

void FullscreenUI::DoStartPath(std::string path, std::string state, std::optional<bool> fast_boot)
{
  if (System::IsValid())
    return;

  SystemBootParameters params;
  params.filename = std::move(path);
  params.save_state = std::move(state);
  params.override_fast_boot = std::move(fast_boot);
  Host::RunOnCPUThread([params = std::move(params)]() {
    if (System::IsValid())
      return;

    Error error;
    if (!System::BootSystem(std::move(params), &error))
    {
      Host::ReportErrorAsync(TRANSLATE_SV("System", "Error"),
                             fmt::format(TRANSLATE_FS("System", "Failed to boot system: {}"), error.GetDescription()));
    }
  });
}

void FullscreenUI::DoResume()
{
  std::string path = System::GetMostRecentResumeSaveStatePath();
  if (path.empty())
  {
    ShowToast({}, FSUI_CSTR("No resume save state found."));
    return;
  }

  SaveStateListEntry slentry;
  if (!InitializeSaveStateListEntryFromPath(&slentry, std::move(path), -1, false))
    return;

  CloseSaveStateSelector();
  s_save_state_selector_slots.push_back(std::move(slentry));
  s_save_state_selector_game_path = {};
  s_save_state_selector_loading = true;
  s_save_state_selector_open = true;
  s_save_state_selector_resuming = true;
}

void FullscreenUI::DoStartFile()
{
  auto callback = [](const std::string& path) {
    if (!path.empty())
      DoStartPath(path);

    QueueResetFocus();
    CloseFileSelector();
  };

  OpenFileSelector(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Select Disc Image"), false, std::move(callback),
                   GetDiscImageFilters());
}

void FullscreenUI::DoStartBIOS()
{
  DoStartDisc(std::string());
}

void FullscreenUI::DoStartDisc(std::string path)
{
  Host::RunOnCPUThread([path = std::move(path)]() mutable {
    if (System::IsValid())
      return;

    Error error;
    SystemBootParameters params;
    params.filename = std::move(path);
    if (!System::BootSystem(std::move(params), &error))
    {
      Host::ReportErrorAsync(TRANSLATE_SV("System", "Error"),
                             fmt::format(TRANSLATE_FS("System", "Failed to boot system: {}"), error.GetDescription()));
    }
  });
}

void FullscreenUI::DoStartDisc()
{
  std::vector<std::pair<std::string, std::string>> devices = CDImage::GetDeviceList();
  if (devices.empty())
  {
    ShowToast(std::string(),
              FSUI_STR("Could not find any CD/DVD-ROM devices. Please ensure you have a drive connected and sufficient "
                       "permissions to access it."));
    return;
  }

  // if there's only one, select it automatically
  if (devices.size() == 1)
  {
    DoStartDisc(std::move(devices.front().first));
    return;
  }

  ImGuiFullscreen::ChoiceDialogOptions options;
  std::vector<std::string> paths;
  options.reserve(devices.size());
  paths.reserve(paths.size());
  for (auto& [path, name] : devices)
  {
    options.emplace_back(std::move(name), false);
    paths.push_back(std::move(path));
  }
  OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Select Disc Drive"), false, std::move(options),
                   [paths = std::move(paths)](s32 index, const std::string&, bool) mutable {
                     if (index < 0)
                       return;

                     DoStartDisc(std::move(paths[index]));
                     CloseChoiceDialog();
                     QueueResetFocus();
                   });
}

void FullscreenUI::DoShutdown(bool save_state)
{
  Host::RunOnCPUThread([save_state]() { Host::RequestSystemShutdown(false, save_state); });
}

void FullscreenUI::DoReset()
{
  Host::RunOnCPUThread(System::ResetSystem);
}

void FullscreenUI::DoToggleFastForward()
{
  Host::RunOnCPUThread([]() {
    if (!System::IsValid())
      return;

    System::SetFastForwardEnabled(!System::IsFastForwardEnabled());
  });
}

void FullscreenUI::DoChangeDiscFromFile()
{
  auto callback = [](const std::string& path) {
    if (!path.empty())
    {
      if (!GameList::IsScannableFilename(path))
      {
        ShowToast({},
                  fmt::format(FSUI_FSTR("{} is not a valid disc image."), FileSystem::GetDisplayNameFromPath(path)));
      }
      else
      {
        Host::RunOnCPUThread([path]() { System::InsertMedia(path.c_str()); });
      }
    }

    QueueResetFocus();
    CloseFileSelector();
    ReturnToPreviousWindow();
  };

  OpenFileSelector(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Select Disc Image"), false, std::move(callback),
                   GetDiscImageFilters(), std::string(Path::GetDirectory(System::GetDiscPath())));
}

void FullscreenUI::DoChangeDisc()
{
  ImGuiFullscreen::ChoiceDialogOptions options;

  if (System::HasMediaSubImages())
  {
    const u32 current_index = System::GetMediaSubImageIndex();
    const u32 count = System::GetMediaSubImageCount();
    options.reserve(count + 1);
    options.emplace_back(FSUI_STR("From File..."), false);

    for (u32 i = 0; i < count; i++)
      options.emplace_back(System::GetMediaSubImageTitle(i), i == current_index);

    auto callback = [](s32 index, const std::string& title, bool checked) {
      if (index == 0)
      {
        CloseChoiceDialog();
        DoChangeDiscFromFile();
        return;
      }
      else if (index > 0)
      {
        System::SwitchMediaSubImage(static_cast<u32>(index - 1));
      }

      QueueResetFocus();
      CloseChoiceDialog();
      ReturnToPreviousWindow();
    };

    OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Select Disc Image"), true, std::move(options),
                     std::move(callback));

    return;
  }

  if (const GameDatabase::Entry* entry = System::GetGameDatabaseEntry(); entry && !entry->disc_set_serials.empty())
  {
    const auto lock = GameList::GetLock();
    const auto matches = GameList::GetMatchingEntriesForSerial(entry->disc_set_serials);
    if (matches.size() > 1)
    {
      options.reserve(matches.size() + 1);
      options.emplace_back(FSUI_STR("From File..."), false);

      std::vector<std::string> paths;
      paths.reserve(matches.size());

      const std::string& current_path = System::GetDiscPath();
      for (auto& [title, glentry] : matches)
      {
        options.emplace_back(std::move(title), current_path == glentry->path);
        paths.push_back(glentry->path);
      }

      auto callback = [paths = std::move(paths)](s32 index, const std::string& title, bool checked) {
        if (index == 0)
        {
          CloseChoiceDialog();
          DoChangeDiscFromFile();
          return;
        }
        else if (index > 0)
        {
          System::InsertMedia(paths[index - 1].c_str());
        }

        QueueResetFocus();
        CloseChoiceDialog();
        ReturnToMainWindow();
      };

      OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Select Disc Image"), true, std::move(options),
                       std::move(callback));

      return;
    }
  }

  DoChangeDiscFromFile();
}

void FullscreenUI::DoCheatsMenu()
{
  CheatList* cl = System::GetCheatList();
  if (!cl)
  {
    if (!System::LoadCheatListFromDatabase() || ((cl = System::GetCheatList()) == nullptr))
    {
      Host::AddKeyedOSDMessage("load_cheat_list",
                               fmt::format(FSUI_FSTR("No cheats found for {}."), System::GetGameTitle()), 10.0f);
      ReturnToPreviousWindow();
      return;
    }
  }

  ImGuiFullscreen::ChoiceDialogOptions options;
  options.reserve(cl->GetCodeCount());
  for (u32 i = 0; i < cl->GetCodeCount(); i++)
  {
    const CheatCode& cc = cl->GetCode(i);
    options.emplace_back(cc.description.c_str(), cc.enabled);
  }

  auto callback = [](s32 index, const std::string& title, bool checked) {
    if (index < 0)
    {
      ReturnToPreviousWindow();
      return;
    }

    CheatList* cl = System::GetCheatList();
    if (!cl)
      return;

    const CheatCode& cc = cl->GetCode(static_cast<u32>(index));
    if (cc.activation == CheatCode::Activation::Manual)
      cl->ApplyCode(static_cast<u32>(index));
    else
      System::SetCheatCodeState(static_cast<u32>(index), checked);
  };
  OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_FROWN, "Cheat List"), true, std::move(options), std::move(callback));
}

void FullscreenUI::DoToggleAnalogMode()
{
  // hacky way to toggle analog mode
  for (u32 i = 0; i < NUM_CONTROLLER_AND_CARD_PORTS; i++)
  {
    Controller* ctrl = System::GetController(i);
    if (!ctrl)
      continue;

    const Controller::ControllerInfo* cinfo = Controller::GetControllerInfo(ctrl->GetType());
    if (!cinfo)
      continue;

    for (const Controller::ControllerBindingInfo& bi : cinfo->bindings)
    {
      if (std::strcmp(bi.name, "Analog") == 0)
      {
        ctrl->SetBindState(bi.bind_index, 1.0f);
        ctrl->SetBindState(bi.bind_index, 0.0f);
        break;
      }
    }
  }
}

void FullscreenUI::DoRequestExit()
{
  Host::RunOnCPUThread([]() { Host::RequestExitApplication(true); });
}

void FullscreenUI::DoDesktopMode()
{
  Host::RunOnCPUThread([]() { Host::RequestExitBigPicture(); });
}

void FullscreenUI::DoToggleFullscreen()
{
  Host::RunOnCPUThread([]() { Host::SetFullscreen(!Host::IsFullscreen()); });
}

//////////////////////////////////////////////////////////////////////////
// Landing Window
//////////////////////////////////////////////////////////////////////////

void FullscreenUI::SwitchToLanding()
{
  ClearGameSettingsContext();
  s_current_main_window = MainWindowType::Landing;
  QueueResetFocus();
}

void FullscreenUI::DrawLandingTemplate(ImVec2* menu_pos, ImVec2* menu_size)
{
  const ImGuiIO& io = ImGui::GetIO();
  const ImVec2 heading_size = ImVec2(
    io.DisplaySize.x, LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f + 2.0f));
  *menu_pos = ImVec2(0.0f, heading_size.y);
  *menu_size = ImVec2(io.DisplaySize.x, io.DisplaySize.y - heading_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT));

  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), heading_size, "landing_heading", UIPrimaryColor))
  {
    ImFont* const heading_font = g_large_font;
    ImDrawList* const dl = ImGui::GetWindowDrawList();
    SmallString heading_str;

    ImGui::PushFont(heading_font);
    ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);

    // draw branding
    {
      const ImVec2 logo_pos = LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING);
      const ImVec2 logo_size = LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
      dl->AddImage(s_app_icon_texture.get(), logo_pos, logo_pos + logo_size);
      dl->AddText(heading_font, heading_font->FontSize,
                  ImVec2(logo_pos.x + logo_size.x + LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING), logo_pos.y),
                  ImGui::GetColorU32(ImGuiCol_Text), "DuckStation");
    }

    // draw time
    ImVec2 time_pos;
    {
      heading_str.format(FSUI_FSTR("{:%H:%M}"), fmt::localtime(std::time(nullptr)));

      const ImVec2 time_size = heading_font->CalcTextSizeA(heading_font->FontSize, FLT_MAX, 0.0f, "00:00");
      time_pos = ImVec2(heading_size.x - LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING) - time_size.x,
                        LayoutScale(LAYOUT_MENU_BUTTON_Y_PADDING));
      ImGui::RenderTextClipped(time_pos, time_pos + time_size, heading_str.c_str(), heading_str.end_ptr(), &time_size);
    }

    // draw achievements info
    if (Achievements::IsActive())
    {
      const auto lock = Achievements::GetLock();
      const char* username = Achievements::GetLoggedInUserName();
      if (username)
      {
        const ImVec2 name_size = heading_font->CalcTextSizeA(heading_font->FontSize, FLT_MAX, 0.0f, username);
        const ImVec2 name_pos =
          ImVec2(time_pos.x - name_size.x - LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING), time_pos.y);
        ImGui::RenderTextClipped(name_pos, name_pos + name_size, username, nullptr, &name_size);

        // TODO: should we cache this? heap allocations bad...
        std::string badge_path = Achievements::GetLoggedInUserBadgePath();
        if (!badge_path.empty()) [[likely]]
        {
          const ImVec2 badge_size =
            LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
          const ImVec2 badge_pos =
            ImVec2(name_pos.x - badge_size.x - LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING), time_pos.y);

          dl->AddImage(reinterpret_cast<ImTextureID>(GetCachedTextureAsync(badge_path)), badge_pos,
                       badge_pos + badge_size);
        }
      }
    }

    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  EndFullscreenWindow();
}

void FullscreenUI::DrawLandingWindow()
{
  ImVec2 menu_pos, menu_size;
  DrawLandingTemplate(&menu_pos, &menu_size);

  ImGui::PushStyleColor(ImGuiCol_Text, UIBackgroundTextColor);

  #ifdef __SWITCH__
  const int landing_items=5;
#else
  const int landing_items=4;
#endif
  if (BeginHorizontalMenu("landing_window", menu_pos, menu_size, landing_items))
  {
    ResetFocusHere();

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/address-book-new.png"), FSUI_CSTR("Game List"),
                           FSUI_CSTR("Browse your games, settings and HOME shortcuts.")))
    {
      SwitchToGameList();
    }

    if (HorizontalMenuItem(
          GetCachedTexture("fullscreenui/media-cdrom.png"), FSUI_CSTR("Start Game"),
          FSUI_CSTR("Choose a game file or start the PS1 console.")))
    {
      s_current_main_window = MainWindowType::StartGame;
      QueueResetFocus();
    }

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/applications-system.png"), FSUI_CSTR("Settings"),
                           FSUI_CSTR("Changes settings for the application.")))
    {
      SwitchToSettings();
    }

#ifdef __SWITCH__
    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/controller.png"), "Controllers",
        "Connect Controllers: Change Grip / Order."))
      Host::RunOnCPUThread([](){SwitchInputSource::ConnectControllers(true);});
#endif

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/exit.png"), FSUI_CSTR("Exit"),
                           FSUI_CSTR("Leave DuckStation.")) ||
        (!AreAnyDialogsOpen() && WantsToCloseMenu()))
    {
      s_current_main_window = MainWindowType::Exit;
      QueueResetFocus();
    }
  }
  EndHorizontalMenu();

  ImGui::PopStyleColor();

  if (!AreAnyDialogsOpen())
  {
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) || ImGui::IsKeyPressed(ImGuiKey_F1, false))
      OpenAboutWindow();
    else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false) || ImGui::IsKeyPressed(ImGuiKey_F3, false))
      DoResume();
#ifndef __SWITCH__
    else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false) || ImGui::IsKeyPressed(ImGuiKey_F11, false))
      DoToggleFullscreen();
#endif
  }

  if (IsGamepadInputSource())
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_START_KEY, FSUI_VSTR("About")),
                                       std::make_pair(ICON_TEXT_KEY, FSUI_VSTR("Resume Last Session")),
#ifndef __SWITCH__
                                       std::make_pair(ICON_MENU_KEY, FSUI_VSTR("Toggle Fullscreen")),
#endif
                                       std::make_pair(ICON_PF_XBOX_DPAD_LEFT_RIGHT, FSUI_VSTR("Navigate")),
                                       std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                                       std::make_pair(CancelKeyIcon(), FSUI_VSTR("Exit"))});
  }
  else
  {
    SetFullscreenFooterText(std::array{
      std::make_pair(ICON_PF_F1, FSUI_VSTR("About")), std::make_pair(ICON_PF_F3, FSUI_VSTR("Resume Last Session")),
      std::make_pair(ICON_PF_F11, FSUI_VSTR("Toggle Fullscreen")),
      std::make_pair(ICON_PF_ARROW_LEFT ICON_PF_ARROW_RIGHT, FSUI_VSTR("Navigate")),
      std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")), std::make_pair(ICON_PF_ESC, FSUI_VSTR("Exit"))});
  }
}

void FullscreenUI::DrawStartGameWindow()
{
#ifdef __SWITCH__
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  const auto pt = [](float x, float y) { return ImGuiFullscreen::LayoutScale(x, y); };
  const auto px = [](float x, float y) {
    const ImVec2 v = ImGuiFullscreen::LayoutScale(x, y);
    return ImVec2(std::floor(v.x + 0.5f), std::floor(v.y + 0.5f));
  };
  const auto ink = [](const ImVec4& c) { return ImGui::GetColorU32(c); };
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;

  static NXDashboardNavigation::ModalGuard s_start_guard;
  bool dummy_closed = false;
  const bool blocked = s_start_guard.Update(
    AreAnyDialogsOpen() || ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) || s_save_state_selector_open,
    ImGui::GetFrameCount(), dummy_closed);

  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), disp, "switch_start_game", UIBackgroundColor, 0.0f, 0.0f,
                            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                              (blocked ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0)))
  {
    const bool focus_reset = ResetFocusHere() || dummy_closed;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImage(s_app_icon_texture.get(), pt(28, 16), pt(66, 54));
    dl->AddText(g_large_font, LayoutScale(23), px(76, 15), ink(UIBackgroundTextColor), "DuckStation-NX");
    dl->AddText(g_medium_font, LayoutScale(15.5f), px(77, 40), ink(UIDisabledColor), "Start Game / BIOS");
    if (anniversary)
      ImGuiFullscreen::DrawAnniversaryStripes(dl, pt(1174, 0), LayoutScale(60));

    const ImVec2 ca = pt(290, 126), cb = pt(990, 566);
    dl->AddRectFilled(ca + LayoutScale(0, 8), cb + LayoutScale(0, 8), IM_COL32(0, 0, 0, dark ? 105 : 32), LayoutScale(20));
    dl->AddRectFilled(ca, cb, ink(UIPrimaryColor), LayoutScale(20.0f));
    dl->AddRect(ca, cb, ink(UIPrimaryLineColor), LayoutScale(20.0f), 0, LayoutScale(1.2f));
    dl->AddText(g_large_font, LayoutScale(28), px(330, 152), ink(UIPrimaryTextColor), "Start PlayStation");
    dl->AddText(g_medium_font, LayoutScale(16.5f), px(330, 189), ink(UIDisabledColor),
                "Launch a disc image directly, boot the PlayStation BIOS, or resume a state.");
    dl->AddLine(pt(330, 224), pt(950, 224), ink(UIPrimaryLineColor), LayoutScale(1.0f));

    struct Item { const char* icon; const char* title; const char* sub; };
    static constexpr Item items[] = {
      {ICON_FA_COMPACT_DISC, "Start Disc Image / File", "Browse your SD card for .cue, .chd, .bin, or .pbp images."},
      {ICON_FA_HDD, "Start PlayStation BIOS", "Boot to the console shell without a disc inserted."},
      {ICON_FA_SAVE, "Load Global Save State", "Resume from an existing global save state slot."},
      {ICON_FA_UNDO, "Back", "Return to the DuckStation-NX dashboard."},
    };
    int triggered = -1;
    for (int i = 0; i < 4; i++)
    {
      const float y = 242.0f + i * 76.0f;
      const ImVec2 ba = pt(330, y), bb = pt(950, y + 64.0f);
      ImGui::SetCursorScreenPos(ba);
      ImGui::PushID(i);
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
      if (ImGui::Button("##start_item", bb - ba))
        triggered = i;
      if (focus_reset && i == 0)
        ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
      const bool focused = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
      ImGui::PopStyleColor(3);
      ImGui::PopID();

      if (focused)
        DrawSwitchActivePill(dl, ba, bb, 12.0f, true);
      else
      {
        dl->AddRectFilled(ba, bb, ink(UISecondaryColor), LayoutScale(12.0f));
        dl->AddRect(ba, bb, ink(UIPrimaryLineColor), LayoutScale(12.0f));
      }
      const ImVec4 tcol = (focused && !anniversary) ? ImVec4(1, 1, 1, 1) : UIPrimaryTextColor;
      const ImVec4 scol = (focused && !anniversary) ? ImVec4(0.88f, 0.94f, 1.0f, 1.0f) : UIDisabledColor;
      dl->AddText(g_medium_font, LayoutScale(21.0f), px(354, y + 20), ink(tcol), items[i].icon);
      dl->AddText(g_medium_font, LayoutScale(19.5f), px(394, y + 11), ink(tcol), items[i].title);
      dl->AddText(g_medium_font, LayoutScale(15.0f), px(394, y + 37), ink(scol), items[i].sub);
    }

    dl->AddLine(pt(28, 655), pt(1252, 655), ink(UIBackgroundLineColor), LayoutScale(1.0f));
    DrawSwitchControllersBar(dl, 32.0f);
    if (anniversary)
      ImGuiFullscreen::DrawAnniversaryStripes(dl, pt(1174, 656), LayoutScale(64));
    const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
    const ImU32 fg = ink(UIBackgroundTextColor);
    const std::array<NXUIAssets::PromptItem, 3> sp = {{
      {NXUIAssets::PromptIcon::Y, "Load State"},
      {swapped ? NXUIAssets::PromptIcon::A : NXUIAssets::PromptIcon::B, "Back"},
      {swapped ? NXUIAssets::PromptIcon::B : NXUIAssets::PromptIcon::A, "Confirm"},
    }};
    NXUIAssets::DrawPromptBar(sp, LayoutScale(anniversary ? 1152.0f : 1248.0f), LayoutScale(687.0f),
                              18.0f, 29.0f, false, fg, fg);

    if (!blocked)
    {
      if (triggered == 0) DoStartFile();
      else if (triggered == 1) DoStartBIOS();
      else if (triggered == 2) OpenSaveStateSelector(true);
      else if (triggered == 3 || WantsToCloseMenu())
      {
        s_current_main_window = MainWindowType::Landing;
        QueueResetFocus();
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false) || ImGui::IsKeyPressed(ImGuiKey_F1, false))
      {
        OpenSaveStateSelector(true);
      }
    }
  }
  EndFullscreenWindow();
  return;
#endif
  ImVec2 menu_pos, menu_size;
  DrawLandingTemplate(&menu_pos, &menu_size);

  ImGui::PushStyleColor(ImGuiCol_Text, UIBackgroundTextColor);

  if (BeginHorizontalMenu("start_game_window", menu_pos, menu_size, 4))
  {
    ResetFocusHere();

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/start-file.png"), FSUI_CSTR("Start File"),
                           FSUI_CSTR("Launch a game by selecting a file/disc image.")))
    {
      DoStartFile();
    }

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/drive-cdrom.png"), FSUI_CSTR("Start Disc"),
                           FSUI_CSTR("Start a game from a disc in your PC's DVD drive.")))
    {
      DoStartDisc();
    }

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/start-bios.png"), FSUI_CSTR("Start BIOS"),
                           FSUI_CSTR("Start the console without any disc inserted.")))
    {
      DoStartBIOS();
    }

    // https://www.iconpacks.net/free-icon/arrow-back-3783.html
    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/back-icon.png"), FSUI_CSTR("Back"),
                           FSUI_CSTR("Return to the previous menu.")) ||
        (!AreAnyDialogsOpen() && WantsToCloseMenu()))
    {
      s_current_main_window = MainWindowType::Landing;
      QueueResetFocus();
    }
  }
  EndHorizontalMenu();

  ImGui::PopStyleColor();

  if (!AreAnyDialogsOpen())
  {
    if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false) || ImGui::IsKeyPressed(ImGuiKey_F1, false))
      OpenSaveStateSelector(true);
  }

  if (IsGamepadInputSource())
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_XBOX_DPAD_LEFT_RIGHT, FSUI_VSTR("Navigate")),
                                       std::make_pair(ICON_TEXT_KEY, FSUI_VSTR("Load Global State")),
                                       std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                                       std::make_pair(CancelKeyIcon(), FSUI_VSTR("Back"))});
  }
  else
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_ARROW_LEFT ICON_PF_ARROW_RIGHT, FSUI_VSTR("Navigate")),
                                       std::make_pair(ICON_PF_F1, FSUI_VSTR("Load Global State")),
                                       std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")),
                                       std::make_pair(ICON_PF_ESC, FSUI_VSTR("Back"))});
  }
}

void FullscreenUI::DrawExitWindow()
{
#ifdef __SWITCH__
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  const auto pt = [](float x, float y) { return ImGuiFullscreen::LayoutScale(x, y); };
  const auto px = [](float x, float y) {
    const ImVec2 v = ImGuiFullscreen::LayoutScale(x, y);
    return ImVec2(std::floor(v.x + 0.5f), std::floor(v.y + 0.5f));
  };
  const auto ink = [](const ImVec4& c) { return ImGui::GetColorU32(c); };
  const bool anniversary = s_theme == NXTheme::Anniversary;

  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), disp, "switch_exit", UIBackgroundColor, 0.0f, 0.0f,
                            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
  {
    const bool focus_reset = ResetFocusHere();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool dark = s_theme == NXTheme::Dark;
    dl->AddImage(s_app_icon_texture.get(), pt(28, 16), pt(66, 54));
    dl->AddText(g_large_font, LayoutScale(23), px(76, 15), ink(UIBackgroundTextColor), "DuckStation-NX");
    dl->AddText(g_medium_font, LayoutScale(15.5f), px(77, 40), ink(UIDisabledColor), "PlayStation\xC2\xAE Emulator");
    if (anniversary)
      ImGuiFullscreen::DrawAnniversaryStripes(dl, pt(1174, 0), LayoutScale(60));

    const ImVec2 ca = pt(360, 192), cb = pt(920, 492);
    dl->AddRectFilled(ca + LayoutScale(0, 8), cb + LayoutScale(0, 8), IM_COL32(0, 0, 0, dark ? 110 : 32), LayoutScale(20));
    dl->AddRectFilled(ca, cb, ink(UIPrimaryColor), LayoutScale(20.0f));
    dl->AddRect(ca, cb, ink(UIPrimaryLineColor), LayoutScale(20.0f), 0, LayoutScale(1.2f));

    dl->AddImage(s_app_icon_texture.get(), pt(400, 224), pt(456, 280));
    dl->AddText(g_large_font, LayoutScale(28), px(474, 224), ink(UIPrimaryTextColor), "Exit DuckStation-NX?");
    dl->AddText(g_medium_font, LayoutScale(16.5f), px(474, 260), ink(UIDisabledColor),
                "Close the emulator and return to your launcher.");
    dl->AddLine(pt(400, 304), pt(880, 304), ink(UIPrimaryLineColor), LayoutScale(1.0f));

    const float bw = 228.0f, bh = 62.0f, by = 336.0f;
    static constexpr struct { const char* icon; const char* title; const char* sub; } btns[] = {
      {ICON_FA_UNDO, "Back", "Return to DuckStation"},
      {ICON_FA_POWER_OFF, "Exit", "Close to launcher"},
    };
    int action = -1;
    for (int i = 0; i < 2; i++)
    {
      const float bx = 400.0f + i * 252.0f;
      const ImVec2 ba = pt(bx, by), bb = pt(bx + bw, by + bh);
      ImGui::SetCursorScreenPos(ba);
      ImGui::PushID(i);
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
      if (ImGui::Button("##exit_btn", bb - ba))
        action = i;
      if (focus_reset && i == 0)
        ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
      const bool focused = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
      ImGui::PopStyleColor(3);
      ImGui::PopID();

      if (focused)
        DrawSwitchActivePill(dl, ba, bb, 12.0f, true);
      else
      {
        dl->AddRectFilled(ba, bb, ink(UISecondaryColor), LayoutScale(12.0f));
        dl->AddRect(ba, bb, ink(UIPrimaryLineColor), LayoutScale(12.0f));
      }
      const ImVec4 tcol = (focused && !anniversary) ? ImVec4(1, 1, 1, 1) : UIPrimaryTextColor;
      const ImVec4 scol = (focused && !anniversary) ? ImVec4(0.88f, 0.94f, 1.0f, 1.0f) : UIDisabledColor;
      dl->AddText(g_medium_font, LayoutScale(20.0f), px(bx + 18, by + 19), ink(tcol), btns[i].icon);
      dl->AddText(g_medium_font, LayoutScale(19.5f), px(bx + 50, by + 10), ink(tcol), btns[i].title);
      dl->AddText(g_medium_font, LayoutScale(14.0f), px(bx + 50, by + 35), ink(scol), btns[i].sub);
    }

    dl->AddLine(pt(28, 655), pt(1252, 655), ink(UIBackgroundLineColor), LayoutScale(1.0f));
    DrawSwitchControllersBar(dl, 32.0f);
    if (anniversary)
      ImGuiFullscreen::DrawAnniversaryStripes(dl, pt(1174, 656), LayoutScale(64));
    const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
    const ImU32 fg = ink(UIBackgroundTextColor);
    const std::array<NXUIAssets::PromptItem, 2> ep = {{
      {swapped ? NXUIAssets::PromptIcon::A : NXUIAssets::PromptIcon::B, "Back"},
      {swapped ? NXUIAssets::PromptIcon::B : NXUIAssets::PromptIcon::A, "Confirm"},
    }};
    NXUIAssets::DrawPromptBar(ep, LayoutScale(anniversary ? 1152.0f : 1248.0f), LayoutScale(687.0f),
                              18.0f, 29.0f, false, fg, fg);

    if (action == 0 || WantsToCloseMenu())
    {
      s_current_main_window = MainWindowType::Landing;
      QueueResetFocus();
    }
    else if (action == 1)
    {
      DoRequestExit();
    }
  }
  EndFullscreenWindow();
  return;
#endif
  ImVec2 menu_pos, menu_size;
  DrawLandingTemplate(&menu_pos, &menu_size);

  ImGui::PushStyleColor(ImGuiCol_Text, UIBackgroundTextColor);

#ifdef __SWITCH__
  constexpr int NumMenuItems = 2;
#else
  constexpr int NumMenuItems = 3;
#endif

  if (BeginHorizontalMenu("exit_window", menu_pos, menu_size, NumMenuItems))
  {
    ResetFocusHere();

    // https://www.iconpacks.net/free-icon/arrow-back-3783.html
    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/back-icon.png"), FSUI_CSTR("Back"),
                           FSUI_CSTR("Return to the previous menu.")) ||
        WantsToCloseMenu())
    {
      s_current_main_window = MainWindowType::Landing;
      QueueResetFocus();
    }

    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/exit.png"), FSUI_CSTR("Exit DuckStation"),
                           FSUI_CSTR("Close DuckStation and return to its launcher.")))
    {
      DoRequestExit();
    }

#ifndef __SWITCH__
    if (HorizontalMenuItem(GetCachedTexture("fullscreenui/desktop-mode.png"), FSUI_CSTR("Desktop Mode"),
                           FSUI_CSTR("Exits Big Picture mode, returning to the desktop interface.")))
    {
      DoDesktopMode();
    }
#endif
  }
  EndHorizontalMenu();

  ImGui::PopStyleColor();

  SetStandardSelectionFooterText(true);
}

bool FullscreenUI::IsEditingGameSettings(SettingsInterface* bsi)
{
  return (bsi == s_game_settings_interface.get());
}

SettingsInterface* FullscreenUI::GetEditingSettingsInterface()
{
  return s_game_settings_interface ? s_game_settings_interface.get() : Host::Internal::GetBaseSettingsLayer();
}

SettingsInterface* FullscreenUI::GetEditingSettingsInterface(bool game_settings)
{
  return (game_settings && s_game_settings_interface) ? s_game_settings_interface.get() :
                                                        Host::Internal::GetBaseSettingsLayer();
}

void FullscreenUI::SetSettingsChanged(SettingsInterface* bsi)
{
  if (bsi && bsi == s_game_settings_interface.get())
    s_game_settings_changed.store(true, std::memory_order_release);
  else
    s_settings_changed.store(true, std::memory_order_release);
}

bool FullscreenUI::GetEffectiveBoolSetting(SettingsInterface* bsi, const char* section, const char* key,
                                           bool default_value)
{
  if (IsEditingGameSettings(bsi))
  {
    std::optional<bool> value = bsi->GetOptionalBoolValue(section, key, std::nullopt);
    if (value.has_value())
      return value.value();
  }

  return Host::Internal::GetBaseSettingsLayer()->GetBoolValue(section, key, default_value);
}

s32 FullscreenUI::GetEffectiveIntSetting(SettingsInterface* bsi, const char* section, const char* key,
                                         s32 default_value)
{
  if (IsEditingGameSettings(bsi))
  {
    std::optional<s32> value = bsi->GetOptionalIntValue(section, key, std::nullopt);
    if (value.has_value())
      return value.value();
  }

  return Host::Internal::GetBaseSettingsLayer()->GetIntValue(section, key, default_value);
}

u32 FullscreenUI::GetEffectiveUIntSetting(SettingsInterface* bsi, const char* section, const char* key,
                                          u32 default_value)
{
  if (IsEditingGameSettings(bsi))
  {
    std::optional<u32> value = bsi->GetOptionalUIntValue(section, key, std::nullopt);
    if (value.has_value())
      return value.value();
  }

  return Host::Internal::GetBaseSettingsLayer()->GetUIntValue(section, key, default_value);
}

float FullscreenUI::GetEffectiveFloatSetting(SettingsInterface* bsi, const char* section, const char* key,
                                             float default_value)
{
  if (IsEditingGameSettings(bsi))
  {
    std::optional<float> value = bsi->GetOptionalFloatValue(section, key, std::nullopt);
    if (value.has_value())
      return value.value();
  }

  return Host::Internal::GetBaseSettingsLayer()->GetFloatValue(section, key, default_value);
}

TinyString FullscreenUI::GetEffectiveTinyStringSetting(SettingsInterface* bsi, const char* section, const char* key,
                                                       const char* default_value)
{
  TinyString ret;
  std::optional<TinyString> value;

  if (IsEditingGameSettings(bsi))
    value = bsi->GetOptionalTinyStringValue(section, key, std::nullopt);

  if (value.has_value())
    ret = std::move(value.value());
  else
    ret = Host::Internal::GetBaseSettingsLayer()->GetTinyStringValue(section, key, default_value);

  return ret;
}

void FullscreenUI::DrawInputBindingButton(SettingsInterface* bsi, InputBindingInfo::Type type, const char* section,
                                          const char* name, const char* display_name, const char* icon_name,
                                          bool show_type)
{
  if (type == InputBindingInfo::Type::Pointer)
    return;

  TinyString title;
  title.format("{}/{}", section, name);

  SmallString value = bsi->GetSmallStringValue(section, name);
  const bool oneline = value.count('&') <= 1;

  ImRect bb;
  bool visible, hovered, clicked;
  clicked = MenuButtonFrame(title, true,
                            oneline ? ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY :
                                      ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT,
                            &visible, &hovered, &bb.Min, &bb.Max);
  if (!visible)
    return;

  if (oneline)
    InputManager::PrettifyInputBinding(value);

  if (show_type)
  {
    if (icon_name)
    {
      title.format("{} {}", icon_name, display_name);
    }
    else
    {
      switch (type)
      {
        case InputBindingInfo::Type::Button:
          title.format(ICON_FA_DOT_CIRCLE " {}", display_name);
          break;
        case InputBindingInfo::Type::Axis:
        case InputBindingInfo::Type::HalfAxis:
          title.format(ICON_FA_BULLSEYE " {}", display_name);
          break;
        case InputBindingInfo::Type::Motor:
          title.format(ICON_FA_BELL " {}", display_name);
          break;
        case InputBindingInfo::Type::Macro:
          title.format(ICON_FA_PIZZA_SLICE " {}", display_name);
          break;
        default:
          title = display_name;
          break;
      }
    }
  }

  const float midpoint = bb.Min.y + g_large_font->FontSize + LayoutScale(4.0f);

  if (oneline)
  {
    ImGui::PushFont(g_large_font);

    const ImVec2 value_size(ImGui::CalcTextSize(value.empty() ? FSUI_CSTR("-") : value.c_str(), nullptr));
    const float text_end = bb.Max.x - value_size.x;
    const ImRect title_bb(bb.Min, ImVec2(text_end, midpoint));

    ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, show_type ? title.c_str() : display_name, nullptr, nullptr,
                             ImVec2(0.0f, 0.0f), &title_bb);
    ImGui::RenderTextClipped(bb.Min, bb.Max, value.empty() ? FSUI_CSTR("-") : value.c_str(), nullptr, &value_size,
                             ImVec2(1.0f, 0.5f), &bb);
    ImGui::PopFont();
  }
  else
  {
    const ImRect title_bb(bb.Min, ImVec2(bb.Max.x, midpoint));
    const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), bb.Max);

    ImGui::PushFont(g_large_font);
    ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, show_type ? title.c_str() : display_name, nullptr, nullptr,
                             ImVec2(0.0f, 0.0f), &title_bb);
    ImGui::PopFont();

    ImGui::PushFont(g_medium_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, value.empty() ? FSUI_CSTR("No Binding") : value.c_str(),
                             nullptr, nullptr, ImVec2(0.0f, 0.0f), &summary_bb);
    ImGui::PopFont();
  }

  if (clicked)
  {
    BeginInputBinding(bsi, type, section, name, display_name);
  }
  else if (ImGui::IsItemClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false))
  {
    bsi->DeleteValue(section, name);
    SetSettingsChanged(bsi);
  }
}

void FullscreenUI::ClearInputBindingVariables()
{
  s_input_binding_type = InputBindingInfo::Type::Unknown;
  s_input_binding_section = {};
  s_input_binding_key = {};
  s_input_binding_display_name = {};
  s_input_binding_new_bindings = {};
  s_input_binding_value_ranges = {};
}

void FullscreenUI::BeginInputBinding(SettingsInterface* bsi, InputBindingInfo::Type type,
                                     const std::string_view& section, const std::string_view& key,
                                     const std::string_view& display_name)
{
  if (s_input_binding_type != InputBindingInfo::Type::Unknown)
  {
    InputManager::RemoveHook();
    ClearInputBindingVariables();
  }

  s_input_binding_type = type;
  s_input_binding_section = section;
  s_input_binding_key = key;
  s_input_binding_display_name = display_name;
  s_input_binding_new_bindings = {};
  s_input_binding_value_ranges = {};
  s_input_binding_timer.Reset();

  const bool game_settings = IsEditingGameSettings(bsi);

  InputManager::SetHook([game_settings](InputBindingKey key, float value) -> InputInterceptHook::CallbackResult {
    if (s_input_binding_type == InputBindingInfo::Type::Unknown)
      return InputInterceptHook::CallbackResult::StopProcessingEvent;

    // holding the settings lock here will protect the input binding list
    auto lock = Host::GetSettingsLock();

    float initial_value = value;
    float min_value = value;
    auto it = std::find_if(s_input_binding_value_ranges.begin(), s_input_binding_value_ranges.end(),
                           [key](const auto& it) { return it.first.bits == key.bits; });
    if (it != s_input_binding_value_ranges.end())
    {
      initial_value = it->second.first;
      min_value = it->second.second = std::min(it->second.second, value);
    }
    else
    {
      s_input_binding_value_ranges.emplace_back(key, std::make_pair(initial_value, min_value));
    }

    const float abs_value = std::abs(value);
    const bool reverse_threshold = (key.source_subtype == InputSubclass::ControllerAxis && initial_value > 0.5f);

    for (InputBindingKey& other_key : s_input_binding_new_bindings)
    {
      // if this key is in our new binding list, it's a "release", and we're done
      if (other_key.MaskDirection() == key.MaskDirection())
      {
        // for pedals, we wait for it to go back to near its starting point to commit the binding
        if ((reverse_threshold ? ((initial_value - value) <= 0.25f) : (abs_value < 0.5f)))
        {
          // did we go the full range?
          if (reverse_threshold && initial_value > 0.5f && min_value <= -0.5f)
            other_key.modifier = InputModifier::FullAxis;

          SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
          const std::string new_binding(InputManager::ConvertInputBindingKeysToString(
            s_input_binding_type, s_input_binding_new_bindings.data(), s_input_binding_new_bindings.size()));
          bsi->SetStringValue(s_input_binding_section.c_str(), s_input_binding_key.c_str(), new_binding.c_str());
          SetSettingsChanged(bsi);
          ClearInputBindingVariables();
          return InputInterceptHook::CallbackResult::RemoveHookAndStopProcessingEvent;
        }

        // otherwise, keep waiting
        return InputInterceptHook::CallbackResult::StopProcessingEvent;
      }
    }

    // new binding, add it to the list, but wait for a decent distance first, and then wait for release
    if ((reverse_threshold ? (abs_value < 0.5f) : (abs_value >= 0.5f)))
    {
      InputBindingKey key_to_add = key;
      key_to_add.modifier = (value < 0.0f && !reverse_threshold) ? InputModifier::Negate : InputModifier::None;
      key_to_add.invert = reverse_threshold;
      s_input_binding_new_bindings.push_back(key_to_add);
    }

    return InputInterceptHook::CallbackResult::StopProcessingEvent;
  });
}

void FullscreenUI::DrawInputBindingWindow()
{
  DebugAssert(s_input_binding_type != InputBindingInfo::Type::Unknown);

  const double time_remaining = INPUT_BINDING_TIMEOUT_SECONDS - s_input_binding_timer.GetTimeSeconds();
  if (time_remaining <= 0.0)
  {
    InputManager::RemoveHook();
    ClearInputBindingVariables();
    return;
  }

  const char* title = FSUI_ICONSTR(ICON_FA_GAMEPAD, "Set Input Binding");
  ImGui::SetNextWindowSize(LayoutScale(500.0f, 0.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::OpenPopup(title);

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPrimaryColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.03f, 0.04f, 0.08f, 0.68f));

  if (ImGui::BeginPopupModal(title, nullptr,
                             ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs))
  {
    ImGui::TextWrapped("%s", SmallString::from_format(FSUI_FSTR("Setting {} binding {}."), s_input_binding_section,
                                                      s_input_binding_display_name)
                               .c_str());
    ImGui::TextUnformatted(FSUI_CSTR("Push a controller button or axis now."));
    ImGui::NewLine();
    ImGui::TextUnformatted(SmallString::from_format(FSUI_FSTR("Timing out in {:.0f} seconds..."), time_remaining));
    ImGui::EndPopup();
  }

  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(5);
  ImGui::PopFont();
}

bool FullscreenUI::DrawToggleSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                     const char* section, const char* key, bool default_value, bool enabled,
                                     bool allow_tristate, float height, ImFont* font, ImFont* summary_font)
{
  if (!allow_tristate || !IsEditingGameSettings(bsi))
  {
    bool value = bsi->GetBoolValue(section, key, default_value);
    if (!ToggleButton(title, summary, &value, enabled, height, font, summary_font))
      return false;

    bsi->SetBoolValue(section, key, value);
  }
  else
  {
    std::optional<bool> value(false);
    if (!bsi->GetBoolValue(section, key, &value.value()))
      value.reset();
    if (!ThreeWayToggleButton(title, summary, &value, enabled, height, font, summary_font))
      return false;

    if (value.has_value())
      bsi->SetBoolValue(section, key, value.value());
    else
      bsi->DeleteValue(section, key);
  }

  SetSettingsChanged(bsi);
  return true;
}

void FullscreenUI::DrawIntListSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                      const char* section, const char* key, int default_value,
                                      const char* const* options, size_t option_count, bool translate_options,
                                      int option_offset, bool enabled, float height, ImFont* font, ImFont* summary_font,
                                      const char* tr_context)
{
  const bool game_settings = IsEditingGameSettings(bsi);

  if (options && option_count == 0)
  {
    while (options[option_count] != nullptr)
      option_count++;
  }

  const std::optional<int> value =
    bsi->GetOptionalIntValue(section, key, game_settings ? std::nullopt : std::optional<int>(default_value));
  const int index = value.has_value() ? (value.value() - option_offset) : std::numeric_limits<int>::min();
  const char* value_text =
    (value.has_value()) ?
      ((index < 0 || static_cast<size_t>(index) >= option_count) ?
         FSUI_CSTR("Unknown") :
         (translate_options ? Host::TranslateToCString(tr_context, options[index]) : options[index])) :
      FSUI_CSTR("Use Global Setting");

  if (MenuButtonWithValue(title, summary, value_text, enabled, height, font, summary_font))
  {
#ifdef __SWITCH__
    const ImRect anchor(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
#endif
    ImGuiFullscreen::ChoiceDialogOptions cd_options;
    cd_options.reserve(option_count + 1);
    if (game_settings)
      cd_options.emplace_back(FSUI_STR("Use Global Setting"), !value.has_value());
    for (size_t i = 0; i < option_count; i++)
    {
      cd_options.emplace_back(translate_options ? Host::TranslateToString(tr_context, options[i]) :
                                                  std::string(options[i]),
                              (i == static_cast<size_t>(index)));
    }
#ifdef __SWITCH__
    OpenAnchoredChoiceDialog(title, anchor, false, std::move(cd_options),
#else
    OpenChoiceDialog(title, false, std::move(cd_options),
#endif
                     [game_settings, section, key, option_offset](s32 index, const std::string& title, bool checked) {
                       if (index >= 0)
                       {
                         auto lock = Host::GetSettingsLock();
                         SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
                         if (game_settings)
                         {
                           if (index == 0)
                             bsi->DeleteValue(section, key);
                           else
                             bsi->SetIntValue(section, key, index - 1 + option_offset);
                         }
                         else
                         {
                           bsi->SetIntValue(section, key, index + option_offset);
                         }

                         SetSettingsChanged(bsi);
                       }

                       CloseChoiceDialog();
                     });
  }
}

void FullscreenUI::DrawIntRangeSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                       const char* section, const char* key, int default_value, int min_value,
                                       int max_value, const char* format, bool enabled, float height, ImFont* font,
                                       ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<int> value =
    bsi->GetOptionalIntValue(section, key, game_settings ? std::nullopt : std::optional<int>(default_value));
#ifdef __SWITCH__
  s32 cur_value = static_cast<s32>(value.value_or(default_value));
  const s32 step = static_cast<s32>(NXSlider::ComputeStep(min_value, max_value, 0.0, true));
  if (RangeButton(title, summary, &cur_value, min_value, max_value, step, format, enabled, height, font,
                  summary_font, FSUI_CSTR("Use Global Setting"), !value.has_value()))
  {
    if (game_settings && cur_value == default_value)
      bsi->DeleteValue(section, key);
    else
      bsi->SetIntValue(section, key, cur_value);
    SetSettingsChanged(bsi);
  }
  return;
#else
  const SmallString value_text =
    value.has_value() ? SmallString::from_sprintf(format, value.value()) : SmallString(FSUI_VSTR("Use Global Setting"));

  if (MenuButtonWithValue(title, summary, value_text.c_str(), enabled, height, font, summary_font))
    ImGui::OpenPopup(title);

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 190.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, LayoutScale(26.0f));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPrimaryColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.03f, 0.04f, 0.08f, 0.68f));

  bool is_open = true;
  if (ImGui::BeginPopupModal(title, &is_open,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    BeginMenuButtons();

    const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
    ImGui::SetNextItemWidth(end);
    s32 dlg_value = static_cast<s32>(value.value_or(default_value));
    if (ImGui::SliderInt("##value", &dlg_value, min_value, max_value, format, ImGuiSliderFlags_NoInput))
    {
      if (IsEditingGameSettings(bsi) && dlg_value == default_value)
        bsi->DeleteValue(section, key);
      else
        bsi->SetIntValue(section, key, dlg_value);

      SetSettingsChanged(bsi);
    }

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    if (MenuButtonWithoutSummary(FSUI_CSTR("OK"), true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font,
                                 ImVec2(0.5f, 0.0f)) ||
        (!ImGui::IsAnyItemActive() && WantsToCloseMenu()))
    {
      ImGui::CloseCurrentPopup();
    }
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(6);
  ImGui::PopFont();
#endif
}

void FullscreenUI::DrawFloatRangeSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                         const char* section, const char* key, float default_value, float min_value,
                                         float max_value, const char* format, float multiplier, bool enabled,
                                         float height, ImFont* font, ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<float> value =
    bsi->GetOptionalFloatValue(section, key, game_settings ? std::nullopt : std::optional<float>(default_value));
#ifdef __SWITCH__
  float cur_value = value.value_or(default_value) * multiplier;
  const float s_min = min_value * multiplier;
  const float s_max = max_value * multiplier;
  const float step = static_cast<float>(NXSlider::ComputeStep(s_min, s_max, 0.0, false));
  if (RangeButton(title, summary, &cur_value, s_min, s_max, step, format, enabled, height, font,
                  summary_font, FSUI_CSTR("Use Global Setting"), !value.has_value()))
  {
    const float saved = cur_value / multiplier;
    if (game_settings && std::abs(saved - default_value) < 1e-6f)
      bsi->DeleteValue(section, key);
    else
      bsi->SetFloatValue(section, key, saved);
    SetSettingsChanged(bsi);
  }
  return;
#else
  const SmallString value_text = value.has_value() ? SmallString::from_sprintf(format, value.value() * multiplier) :
                                                     SmallString(FSUI_VSTR("Use Global Setting"));

  if (MenuButtonWithValue(title, summary, value_text.c_str(), enabled, height, font, summary_font))
    ImGui::OpenPopup(title);

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 190.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, LayoutScale(26.0f));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPrimaryColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.03f, 0.04f, 0.08f, 0.68f));

  bool is_open = true;
  if (ImGui::BeginPopupModal(title, &is_open,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    BeginMenuButtons();

    const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
    ImGui::SetNextItemWidth(end);
    float dlg_value = value.value_or(default_value) * multiplier;
    if (ImGui::SliderFloat("##value", &dlg_value, min_value * multiplier, max_value * multiplier, format,
                           ImGuiSliderFlags_NoInput))
    {
      dlg_value /= multiplier;

      if (IsEditingGameSettings(bsi) && dlg_value == default_value)
        bsi->DeleteValue(section, key);
      else
        bsi->SetFloatValue(section, key, dlg_value);

      SetSettingsChanged(bsi);
    }

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    if (MenuButtonWithoutSummary(FSUI_CSTR("OK"), true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font,
                                 ImVec2(0.5f, 0.0f)) ||
        (!ImGui::IsAnyItemActive() && WantsToCloseMenu()))
    {
      ImGui::CloseCurrentPopup();
    }
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(6);
  ImGui::PopFont();
#endif
}

void FullscreenUI::DrawFloatSpinBoxSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                           const char* section, const char* key, float default_value, float min_value,
                                           float max_value, float step_value, float multiplier, const char* format,
                                           bool enabled, float height, ImFont* font, ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<float> value =
    bsi->GetOptionalFloatValue(section, key, game_settings ? std::nullopt : std::optional<float>(default_value));
#ifdef __SWITCH__
  float cur_value = value.value_or(default_value) * multiplier;
  const float s_min = min_value * multiplier;
  const float s_max = max_value * multiplier;
  const float step = (step_value > 0.0f) ? (step_value * multiplier)
                                         : static_cast<float>(NXSlider::ComputeStep(s_min, s_max, 0.0, false));
  if (RangeButton(title, summary, &cur_value, s_min, s_max, step, format, enabled, height, font,
                  summary_font, FSUI_CSTR("Use Global Setting"), !value.has_value()))
  {
    const float saved = cur_value / multiplier;
    if (game_settings && std::abs(saved - default_value) < 1e-6f)
      bsi->DeleteValue(section, key);
    else
      bsi->SetFloatValue(section, key, saved);
    SetSettingsChanged(bsi);
  }
  return;
#else
  const SmallString value_text = value.has_value() ? SmallString::from_sprintf(format, value.value() * multiplier) :
                                                     SmallString(FSUI_VSTR("Use Global Setting"));

  static bool manual_input = false;

  if (MenuButtonWithValue(title, summary, value_text.c_str(), enabled, height, font, summary_font))
  {
    ImGui::OpenPopup(title);
    manual_input = false;
  }

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 190.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

  bool is_open = true;
  if (ImGui::BeginPopupModal(title, &is_open,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    BeginMenuButtons();

    float dlg_value = value.value_or(default_value) * multiplier;
    bool dlg_value_changed = false;

    char str_value[32];
    std::snprintf(str_value, std::size(str_value), format, dlg_value);

    if (manual_input)
    {
      const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
      ImGui::SetNextItemWidth(end);

      // round trip to drop any suffixes (e.g. percent)
      if (auto tmp_value = StringUtil::FromChars<float>(str_value); tmp_value.has_value())
      {
        std::snprintf(str_value, std::size(str_value),
                      ((tmp_value.value() - std::floor(tmp_value.value())) < 0.01f) ? "%.0f" : "%f", tmp_value.value());
      }

      if (ImGui::InputText("##value", str_value, std::size(str_value), ImGuiInputTextFlags_CharsDecimal))
      {
        dlg_value = StringUtil::FromChars<float>(str_value).value_or(dlg_value);
        dlg_value_changed = true;
      }

      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    }
    else
    {
      const ImVec2& padding(ImGui::GetStyle().FramePadding);
      ImVec2 button_pos(ImGui::GetCursorPos());

      // Align value text in middle.
      ImGui::SetCursorPosY(
        button_pos.y +
        ((LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY) + padding.y * 2.0f) - g_large_font->FontSize) * 0.5f);
      ImGui::TextUnformatted(str_value);

      float step = 0;
      if (FloatingButton(ICON_FA_CHEVRON_UP, padding.x, button_pos.y, -1.0f, -1.0f, 1.0f, 0.0f, true, g_large_font,
                         &button_pos, true))
      {
        step = step_value;
      }
      if (FloatingButton(ICON_FA_CHEVRON_DOWN, button_pos.x - padding.x, button_pos.y, -1.0f, -1.0f, -1.0f, 0.0f, true,
                         g_large_font, &button_pos, true))
      {
        step = -step_value;
      }
      if (FloatingButton(ICON_FA_KEYBOARD, button_pos.x - padding.x, button_pos.y, -1.0f, -1.0f, -1.0f, 0.0f, true,
                         g_large_font, &button_pos))
      {
        manual_input = true;
      }
      if (FloatingButton(ICON_FA_TRASH, button_pos.x - padding.x, button_pos.y, -1.0f, -1.0f, -1.0f, 0.0f, true,
                         g_large_font, &button_pos))
      {
        dlg_value = default_value * multiplier;
        dlg_value_changed = true;
      }

      if (step != 0)
      {
        dlg_value += step * multiplier;
        dlg_value_changed = true;
      }

      ImGui::SetCursorPosY(button_pos.y + (padding.y * 2.0f) +
                           LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + 10.0f));
    }

    if (dlg_value_changed)
    {
      dlg_value = std::clamp(dlg_value / multiplier, min_value, max_value);
      if (IsEditingGameSettings(bsi) && dlg_value == default_value)
        bsi->DeleteValue(section, key);
      else
        bsi->SetFloatValue(section, key, dlg_value);

      SetSettingsChanged(bsi);
    }

    if (MenuButtonWithoutSummary(FSUI_CSTR("OK"), true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font,
                                 ImVec2(0.5f, 0.0f)))
    {
      ImGui::CloseCurrentPopup();
    }
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleVar(4);
  ImGui::PopFont();
#endif
}

#if 0
void FullscreenUI::DrawIntRectSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                      const char* section, const char* left_key, int default_left, const char* top_key,
                                      int default_top, const char* right_key, int default_right, const char* bottom_key,
                                      int default_bottom, int min_value, int max_value, const char* format,
                                      bool enabled, float height, ImFont* font, ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<int> left_value =
    bsi->GetOptionalIntValue(section, left_key, game_settings ? std::nullopt : std::optional<int>(default_left));
  const std::optional<int> top_value =
    bsi->GetOptionalIntValue(section, top_key, game_settings ? std::nullopt : std::optional<int>(default_top));
  const std::optional<int> right_value =
    bsi->GetOptionalIntValue(section, right_key, game_settings ? std::nullopt : std::optional<int>(default_right));
  const std::optional<int> bottom_value =
    bsi->GetOptionalIntValue(section, bottom_key, game_settings ? std::nullopt : std::optional<int>(default_bottom));
  const SmallString value_text = SmallString::from_format(
    "{}/{}/{}/{}",
    left_value.has_value() ? TinyString::from_sprintf(format, left_value.value()) : TinyString(FSUI_VSTR("Default")),
    top_value.has_value() ? TinyString::from_sprintf(format, top_value.value()) : TinyString(FSUI_VSTR("Default")),
    right_value.has_value() ? TinyString::from_sprintf(format, right_value.value()) : TinyString(FSUI_VSTR("Default")),
    bottom_value.has_value() ? TinyString::from_sprintf(format, bottom_value.value()) : TinyString(FSUI_VSTR("Default")));

  if (MenuButtonWithValue(title, summary, value_text.c_str(), enabled, height, font, summary_font))
    ImGui::OpenPopup(title);

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 370.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

  bool is_open = true;
  if (ImGui::BeginPopupModal(title, &is_open,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    s32 dlg_left_value = static_cast<s32>(left_value.value_or(default_left));
    s32 dlg_top_value = static_cast<s32>(top_value.value_or(default_top));
    s32 dlg_right_value = static_cast<s32>(right_value.value_or(default_right));
    s32 dlg_bottom_value = static_cast<s32>(bottom_value.value_or(default_bottom));

    BeginMenuButtons();

    const float midpoint = LayoutScale(150.0f);
    const float end = (ImGui::GetCurrentWindow()->WorkRect.GetWidth() - midpoint) + ImGui::GetStyle().WindowPadding.x;
    ImGui::TextUnformatted("Left: ");
    ImGui::SameLine(midpoint);
    ImGui::SetNextItemWidth(end);
    const bool left_modified =
      ImGui::SliderInt("##left", &dlg_left_value, min_value, max_value, format, ImGuiSliderFlags_NoInput);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    ImGui::TextUnformatted("Top: ");
    ImGui::SameLine(midpoint);
    ImGui::SetNextItemWidth(end);
    const bool top_modified =
      ImGui::SliderInt("##top", &dlg_top_value, min_value, max_value, format, ImGuiSliderFlags_NoInput);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    ImGui::TextUnformatted("Right: ");
    ImGui::SameLine(midpoint);
    ImGui::SetNextItemWidth(end);
    const bool right_modified =
      ImGui::SliderInt("##right", &dlg_right_value, min_value, max_value, format, ImGuiSliderFlags_NoInput);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    ImGui::TextUnformatted("Bottom: ");
    ImGui::SameLine(midpoint);
    ImGui::SetNextItemWidth(end);
    const bool bottom_modified =
      ImGui::SliderInt("##bottom", &dlg_bottom_value, min_value, max_value, format, ImGuiSliderFlags_NoInput);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    if (left_modified)
    {
      if (IsEditingGameSettings(bsi) && dlg_left_value == default_left)
        bsi->DeleteValue(section, left_key);
      else
        bsi->SetIntValue(section, left_key, dlg_left_value);
    }
    if (top_modified)
    {
      if (IsEditingGameSettings(bsi) && dlg_top_value == default_top)
        bsi->DeleteValue(section, top_key);
      else
        bsi->SetIntValue(section, top_key, dlg_top_value);
    }
    if (right_modified)
    {
      if (IsEditingGameSettings(bsi) && dlg_right_value == default_right)
        bsi->DeleteValue(section, right_key);
      else
        bsi->SetIntValue(section, right_key, dlg_right_value);
    }
    if (bottom_modified)
    {
      if (IsEditingGameSettings(bsi) && dlg_bottom_value == default_bottom)
        bsi->DeleteValue(section, bottom_key);
      else
        bsi->SetIntValue(section, bottom_key, dlg_bottom_value);
    }

    if (left_modified || top_modified || right_modified || bottom_modified)
      SetSettingsChanged(bsi);

    if (MenuButtonWithoutSummary("OK", true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font, ImVec2(0.5f, 0.0f)))
    {
      ImGui::CloseCurrentPopup();
    }
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleVar(4);
  ImGui::PopFont();
}
#endif

void FullscreenUI::DrawIntSpinBoxSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                         const char* section, const char* key, int default_value, int min_value,
                                         int max_value, int step_value, const char* format, bool enabled, float height,
                                         ImFont* font, ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<int> value =
    bsi->GetOptionalIntValue(section, key, game_settings ? std::nullopt : std::optional<int>(default_value));
#ifdef __SWITCH__
  s32 cur_value = static_cast<s32>(value.value_or(default_value));
  const s32 step = (step_value > 0) ? step_value : static_cast<s32>(NXSlider::ComputeStep(min_value, max_value, 0.0, true));
  if (RangeButton(title, summary, &cur_value, min_value, max_value, step, format, enabled, height, font,
                  summary_font, FSUI_CSTR("Use Global Setting"), !value.has_value()))
  {
    if (game_settings && cur_value == default_value)
      bsi->DeleteValue(section, key);
    else
      bsi->SetIntValue(section, key, cur_value);
    SetSettingsChanged(bsi);
  }
  return;
#else
  TinyString value_text;
  if (value.has_value())
    value_text.sprintf(format, value.value());
  else
    value_text = FSUI_VSTR("Use Global Setting");

  static bool manual_input = false;

  if (MenuButtonWithValue(title, summary, value_text, enabled, height, font, summary_font))
  {
    ImGui::OpenPopup(title);
    manual_input = false;
  }

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 190.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

  bool is_open = true;
  if (ImGui::BeginPopupModal(title, &is_open,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    BeginMenuButtons();

    s32 dlg_value = static_cast<s32>(value.value_or(default_value));
    bool dlg_value_changed = false;

    char str_value[32];
    std::snprintf(str_value, std::size(str_value), format, dlg_value);

    if (manual_input)
    {
      const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
      ImGui::SetNextItemWidth(end);

      std::snprintf(str_value, std::size(str_value), "%d", dlg_value);
      if (ImGui::InputText("##value", str_value, std::size(str_value), ImGuiInputTextFlags_CharsDecimal))
      {
        dlg_value = StringUtil::FromChars<s32>(str_value).value_or(dlg_value);
        dlg_value_changed = true;
      }

      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
    }
    else
    {
      const ImVec2& padding(ImGui::GetStyle().FramePadding);
      ImVec2 button_pos(ImGui::GetCursorPos());

      // Align value text in middle.
      ImGui::SetCursorPosY(
        button_pos.y +
        ((LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY) + padding.y * 2.0f) - g_large_font->FontSize) * 0.5f);
      ImGui::TextUnformatted(str_value);

      s32 step = 0;
      if (FloatingButton(ICON_FA_CHEVRON_UP, padding.x, button_pos.y, -1.0f, -1.0f, 1.0f, 0.0f, true, g_large_font,
                         &button_pos, true))
      {
        step = step_value;
      }
      if (FloatingButton(ICON_FA_CHEVRON_DOWN, button_pos.x - padding.x, button_pos.y, -1.0f, -1.0f, -1.0f, 0.0f, true,
                         g_large_font, &button_pos, true))
      {
        step = -step_value;
      }
      if (FloatingButton(ICON_FA_KEYBOARD, button_pos.x - padding.x, button_pos.y, -1.0f, -1.0f, -1.0f, 0.0f, true,
                         g_large_font, &button_pos))
      {
        manual_input = true;
      }
      if (FloatingButton(ICON_FA_TRASH, button_pos.x - padding.x, button_pos.y, -1.0f, -1.0f, -1.0f, 0.0f, true,
                         g_large_font, &button_pos))
      {
        dlg_value = default_value;
        dlg_value_changed = true;
      }

      if (step != 0)
      {
        dlg_value += step;
        dlg_value_changed = true;
      }

      ImGui::SetCursorPosY(button_pos.y + (padding.y * 2.0f) +
                           LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + 10.0f));
    }

    if (dlg_value_changed)
    {
      dlg_value = std::clamp(dlg_value, min_value, max_value);
      if (IsEditingGameSettings(bsi) && dlg_value == default_value)
        bsi->DeleteValue(section, key);
      else
        bsi->SetIntValue(section, key, dlg_value);

      SetSettingsChanged(bsi);
    }

    if (MenuButtonWithoutSummary(FSUI_CSTR("OK"), true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font,
                                 ImVec2(0.5f, 0.0f)))
    {
      ImGui::CloseCurrentPopup();
    }
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleVar(4);
  ImGui::PopFont();
#endif
}

#if 0
void FullscreenUI::DrawStringListSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                         const char* section, const char* key, const char* default_value,
                                         const char* const* options, const char* const* option_values,
                                         size_t option_count, bool enabled, float height, ImFont* font,
                                         ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<SmallString> value(bsi->GetOptionalSmallStringValue(
    section, key, game_settings ? std::nullopt : std::optional<const char*>(default_value)));

  if (option_count == 0)
  {
    // select from null entry
    while (options && options[option_count] != nullptr)
      option_count++;
  }

  size_t index = option_count;
  if (value.has_value())
  {
    for (size_t i = 0; i < option_count; i++)
    {
      if (value == option_values[i])
      {
        index = i;
        break;
      }
    }
  }

  if (MenuButtonWithValue(title, summary,
                          value.has_value() ? ((index < option_count) ? options[index] : "Unknown") :
                                              "Use Global Setting",
                          enabled, height, font, summary_font))
  {
#ifdef __SWITCH__
    const ImRect anchor(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
#endif
    ImGuiFullscreen::ChoiceDialogOptions cd_options;
    cd_options.reserve(option_count + 1);
    if (game_settings)
      cd_options.emplace_back("Use Global Setting", !value.has_value());
    for (size_t i = 0; i < option_count; i++)
      cd_options.emplace_back(options[i], (value.has_value() && i == static_cast<size_t>(index)));
#ifdef __SWITCH__
    OpenAnchoredChoiceDialog(title, anchor, false, std::move(cd_options),
#else
    OpenChoiceDialog(title, false, std::move(cd_options),
#endif
                     [game_settings, section, key, option_values](s32 index, const std::string& title, bool checked) {
                       if (index >= 0)
                       {
                         auto lock = Host::GetSettingsLock();
                         SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
                         if (game_settings)
                         {
                           if (index == 0)
                             bsi->DeleteValue(section, key);
                           else
                             bsi->SetStringValue(section, key, option_values[index - 1]);
                         }
                         else
                         {
                           bsi->SetStringValue(section, key, option_values[index]);
                         }

                         SetSettingsChanged(bsi);
                       }

                       CloseChoiceDialog();
                     });
  }
}
#endif

template<typename DataType, typename SizeType>
void FullscreenUI::DrawEnumSetting(SettingsInterface* bsi, const char* title, const char* summary, const char* section,
                                   const char* key, DataType default_value,
                                   std::optional<DataType> (*from_string_function)(const char* str),
                                   const char* (*to_string_function)(DataType value),
                                   const char* (*to_display_string_function)(DataType value), SizeType option_count,
                                   bool enabled /*= true*/,
                                   float height /*= ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT*/,
                                   ImFont* font /*= g_large_font*/, ImFont* summary_font /*= g_medium_font*/)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<SmallString> value(bsi->GetOptionalSmallStringValue(
    section, key, game_settings ? std::nullopt : std::optional<const char*>(to_string_function(default_value))));

  const std::optional<DataType> typed_value(value.has_value() ? from_string_function(value->c_str()) : std::nullopt);

  if (MenuButtonWithValue(title, summary,
                          typed_value.has_value() ? to_display_string_function(typed_value.value()) :
                                                    FSUI_CSTR("Use Global Setting"),
                          enabled, height, font, summary_font))
  {
#ifdef __SWITCH__
    const ImRect anchor(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
#endif
    ImGuiFullscreen::ChoiceDialogOptions cd_options;
    cd_options.reserve(static_cast<u32>(option_count) + 1);
    if (game_settings)
      cd_options.emplace_back(FSUI_CSTR("Use Global Setting"), !value.has_value());
    for (u32 i = 0; i < static_cast<u32>(option_count); i++)
      cd_options.emplace_back(to_display_string_function(static_cast<DataType>(i)),
                              (typed_value.has_value() && i == static_cast<u32>(typed_value.value())));
#ifdef __SWITCH__
    OpenAnchoredChoiceDialog(
      title, anchor, false, std::move(cd_options),
#else
    OpenChoiceDialog(
      title, false, std::move(cd_options),
#endif
      [section, key, to_string_function, game_settings](s32 index, const std::string& title, bool checked) {
        if (index >= 0)
        {
          auto lock = Host::GetSettingsLock();
          SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
          if (game_settings)
          {
            if (index == 0)
              bsi->DeleteValue(section, key);
            else
              bsi->SetStringValue(section, key, to_string_function(static_cast<DataType>(index - 1)));
          }
          else
          {
            bsi->SetStringValue(section, key, to_string_function(static_cast<DataType>(index)));
          }

          SetSettingsChanged(bsi);
        }

        CloseChoiceDialog();
      });
  }
}
void FullscreenUI::DrawFloatListSetting(SettingsInterface* bsi, const char* title, const char* summary,
                                        const char* section, const char* key, float default_value,
                                        const char* const* options, const float* option_values, size_t option_count,
                                        bool translate_options, bool enabled, float height, ImFont* font,
                                        ImFont* summary_font)
{
  const bool game_settings = IsEditingGameSettings(bsi);
  const std::optional<float> value(
    bsi->GetOptionalFloatValue(section, key, game_settings ? std::nullopt : std::optional<float>(default_value)));

  if (option_count == 0)
  {
    // select from null entry
    while (options && options[option_count] != nullptr)
      option_count++;
  }

  size_t index = option_count;
  if (value.has_value())
  {
    for (size_t i = 0; i < option_count; i++)
    {
      if (value == option_values[i])
      {
        index = i;
        break;
      }
    }
  }

  if (MenuButtonWithValue(
        title, summary,
        value.has_value() ?
          ((index < option_count) ?
             (translate_options ? Host::TranslateToCString(TR_CONTEXT, options[index]) : options[index]) :
             FSUI_CSTR("Unknown")) :
          FSUI_CSTR("Use Global Setting"),
        enabled, height, font, summary_font))
  {
    ImGuiFullscreen::ChoiceDialogOptions cd_options;
    cd_options.reserve(option_count + 1);
    if (game_settings)
      cd_options.emplace_back(FSUI_CSTR("Use Global Setting"), !value.has_value());
    for (size_t i = 0; i < option_count; i++)
    {
      cd_options.emplace_back(translate_options ? Host::TranslateToString(TR_CONTEXT, options[i]) :
                                                  std::string(options[i]),
                              (value.has_value() && i == static_cast<size_t>(index)));
    }
    OpenChoiceDialog(title, false, std::move(cd_options),
                     [game_settings, section, key, option_values](s32 index, const std::string& title, bool checked) {
                       if (index >= 0)
                       {
                         auto lock = Host::GetSettingsLock();
                         SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
                         if (game_settings)
                         {
                           if (index == 0)
                             bsi->DeleteValue(section, key);
                           else
                             bsi->SetFloatValue(section, key, option_values[index - 1]);
                         }
                         else
                         {
                           bsi->SetFloatValue(section, key, option_values[index]);
                         }

                         SetSettingsChanged(bsi);
                       }

                       CloseChoiceDialog();
                     });
  }
}

void FullscreenUI::DrawFolderSetting(SettingsInterface* bsi, const char* title, const char* section, const char* key,
                                     const std::string& runtime_var,
                                     float height /* = ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT */,
                                     ImFont* font /* = g_large_font */, ImFont* summary_font /* = g_medium_font */)
{
  if (MenuButton(title, runtime_var.c_str()))
  {
    OpenFileSelector(title, true,
                     [game_settings = IsEditingGameSettings(bsi), section = std::string(section),
                      key = std::string(key)](const std::string& dir) {
                       if (dir.empty())
                         return;

                       auto lock = Host::GetSettingsLock();
                       SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
                       std::string relative_path(Path::MakeRelative(dir, EmuFolders::DataRoot));
                       bsi->SetStringValue(section.c_str(), key.c_str(), relative_path.c_str());
                       SetSettingsChanged(bsi);

                       Host::RunOnCPUThread(&EmuFolders::Update);
                       s_cover_image_map.clear();

                       CloseFileSelector();
                     });
  }
}

void FullscreenUI::StartAutomaticBinding(u32 port)
{
  std::vector<std::pair<std::string, std::string>> devices(InputManager::EnumerateDevices());
  if (devices.empty())
  {
    ShowToast({}, FSUI_STR("Automatic mapping failed, no devices are available."));
    return;
  }

  std::vector<std::string> names;
  ImGuiFullscreen::ChoiceDialogOptions options;
  options.reserve(devices.size());
  names.reserve(devices.size());
  for (auto& [name, display_name] : devices)
  {
    names.push_back(std::move(name));
    options.emplace_back(std::move(display_name), false);
  }
  OpenChoiceDialog(FSUI_CSTR("Select Device"), false, std::move(options),
                   [port, names = std::move(names)](s32 index, const std::string& title, bool checked) {
                     if (index < 0)
                       return;

                     const std::string& name = names[index];
                     auto lock = Host::GetSettingsLock();
                     SettingsInterface* bsi = GetEditingSettingsInterface();
                     const bool result =
                       InputManager::MapController(*bsi, port, InputManager::GetGenericBindingMapping(name));
                     SetSettingsChanged(bsi);

                     // and the toast needs to happen on the UI thread.
                     ShowToast({}, result ? fmt::format(FSUI_FSTR("Automatic mapping completed for {}."), name) :
                                            fmt::format(FSUI_FSTR("Automatic mapping failed for {}."), name));
                     CloseChoiceDialog();
                   });
}

void FullscreenUI::SwitchToSettings()
{
#ifdef __SWITCH__
  s_nx_quick_graphics=false;
#endif
  s_game_settings_entry.reset();
  s_game_settings_interface.reset();

  PopulateGraphicsAdapterList();
  PopulatePostProcessingChain(GetEditingSettingsInterface());

  s_current_main_window = MainWindowType::Settings;
  s_settings_page = SettingsPage::Interface;
}

void FullscreenUI::SwitchToGameSettingsForSerial(const std::string_view& serial)
{
#ifdef __SWITCH__
  s_nx_quick_graphics=false;
#endif
  s_game_settings_entry.reset();
  s_game_settings_interface = std::make_unique<INISettingsInterface>(System::GetGameSettingsPath(serial));
  s_game_settings_interface->Load();
  s_current_main_window = MainWindowType::Settings;
  s_settings_page = SettingsPage::Summary;
  QueueResetFocus();
}

void FullscreenUI::SwitchToGameSettings()
{
  if (System::GetGameSerial().empty())
    return;

  auto lock = GameList::GetLock();
  const GameList::Entry* entry = GameList::GetEntryForPath(System::GetDiscPath().c_str());
  if (!entry)
  {
    SwitchToGameSettingsForSerial(System::GetGameSerial());
    return;
  }

  SwitchToGameSettings(entry);
}

void FullscreenUI::SwitchToGameSettingsForPath(const std::string& path)
{
  auto lock = GameList::GetLock();
  const GameList::Entry* entry = GameList::GetEntryForPath(path.c_str());
  if (entry)
    SwitchToGameSettings(entry);
}

void FullscreenUI::SwitchToGameSettings(const GameList::Entry* entry)
{
#ifdef __SWITCH__
  s_nx_quick_graphics=false;
#endif
  SwitchToGameSettingsForSerial(entry->serial);
  s_game_settings_entry = std::make_unique<GameList::Entry>(*entry);
}

void FullscreenUI::PopulateGraphicsAdapterList()
{
  GPUDevice::AdapterAndModeList ml(g_gpu_device->GetAdapterAndModeList());
  s_graphics_adapter_list_cache = std::move(ml.adapter_names);
  s_fullscreen_mode_list_cache = std::move(ml.fullscreen_modes);
  s_fullscreen_mode_list_cache.insert(s_fullscreen_mode_list_cache.begin(), FSUI_STR("Borderless Fullscreen"));
}

void FullscreenUI::PopulateGameListDirectoryCache(SettingsInterface* si)
{
  s_game_list_directories_cache.clear();
  for (std::string& dir : si->GetStringList("GameList", "Paths"))
    s_game_list_directories_cache.emplace_back(std::move(dir), false);
  for (std::string& dir : si->GetStringList("GameList", "RecursivePaths"))
    s_game_list_directories_cache.emplace_back(std::move(dir), true);
}

void FullscreenUI::DoCopyGameSettings()
{
  if (!s_game_settings_interface)
    return;

  Settings temp_settings;
  temp_settings.Load(*GetEditingSettingsInterface(false));
  temp_settings.Save(*s_game_settings_interface, true);
  SetSettingsChanged(s_game_settings_interface.get());

  ShowToast("Game Settings Copied", fmt::format(FSUI_FSTR("Game settings initialized with global settings for '{}'."),
                                                Path::GetFileTitle(s_game_settings_interface->GetFileName())));
}

void FullscreenUI::DoClearGameSettings()
{
  if (!s_game_settings_interface)
    return;

  s_game_settings_interface->Clear();
  if (!s_game_settings_interface->GetFileName().empty())
    FileSystem::DeleteFile(s_game_settings_interface->GetFileName().c_str());

  SetSettingsChanged(s_game_settings_interface.get());

  ShowToast("Game Settings Cleared", fmt::format(FSUI_FSTR("Game settings have been cleared for '{}'."),
                                                 Path::GetFileTitle(s_game_settings_interface->GetFileName())));
}

void FullscreenUI::DrawSettingsWindow()
{
#ifdef __SWITCH__
  // Unified modern Switch Settings Shell for BOTH global in-game Settings and Per-Game Settings.
  // Replaces legacy desktop top-icon-bar & eliminates inconsistent Post-Processing dimming.
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  const bool game_settings = IsEditingGameSettings(GetEditingSettingsInterface());
  const auto pt = [](float x, float y) { return ImGuiFullscreen::LayoutScale(x, y); };
  const auto px = [](float x, float y) {
    const ImVec2 v = ImGuiFullscreen::LayoutScale(x, y);
    return ImVec2(std::floor(v.x + 0.5f), std::floor(v.y + 0.5f));
  };
  const auto ink = [](const ImVec4& c) { return ImGui::GetColorU32(c); };
  const ImVec2 disp = ImGui::GetIO().DisplaySize;

  static NXDashboardNavigation::ModalGuard s_set_guard;
  bool just_closed = false;
  const bool any_modal = AreAnyDialogsOpen() || ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) ||
                         s_save_state_selector_open || s_about_window_open ||
                         (s_input_binding_type != InputBindingInfo::Type::Unknown) ||
                         IsNXCheatManagerOpen() || IsNXArtworkOrForwarderModalOpen();
  const bool blocked = s_set_guard.Update(any_modal, ImGui::GetFrameCount(), just_closed);

  struct CatItem { SettingsPage page; const char* name; const char* icon; const char* sub; };
  static constexpr CatItem kGlobalCats[] = {
    {SettingsPage::Interface,      "Appearance",      ICON_FA_PALETTE,    "Themes, animations, startup, and audio cues."},
    {SettingsPage::Display,        "Graphics & Perf", ICON_FA_IMAGE,      "Resolution, aspect ratio, PGXP, and rendering."},
    {SettingsPage::PostProcessing, "Post-Processing", ICON_FA_MAGIC,      "Shader chains, CRT filters, and tuning."},
    {SettingsPage::Controller,     "Controllers",     ICON_FA_GAMEPAD,    "Switch pairing, layouts, and mappings."},
    {SettingsPage::Hotkey,         "Hotkeys",         ICON_FA_BOLT,       "Quick menu, fast-forward, and shortcuts."},
    {SettingsPage::Audio,          "Audio",           ICON_FA_VOLUME_UP,  "Volume, stretch mode, and output latency."},
    {SettingsPage::Console,        "Console",         ICON_FA_TV,         "Region, 8MB RAM, cheats, and CD-ROM."},
    {SettingsPage::Emulation,      "Emulation",       ICON_FA_SLIDERS_H,  "Speed control, frame pacing, and sync."},
    {SettingsPage::BIOS,           "BIOS",            ICON_FA_HDD,        "BIOS image files, fast boot, and logging."},
    {SettingsPage::MemoryCards,    "Save Manager",    ICON_FA_SD_CARD,    "Memory cards, imports, and backups."},
    {SettingsPage::Achievements,   "Achievements",    ICON_FA_TROPHY,     "RetroAchievements account and local sets."},
    {SettingsPage::Advanced,       "Advanced",        ICON_FA_WRENCH,     "Specialist options and diagnostics."},
  };
  static constexpr CatItem kGameCats[] = {
    {SettingsPage::QuickSettings,  "Quick Settings",  ICON_FA_BOLT,       "Essential Switch graphics, controls, and startup options."},
    {SettingsPage::Summary,        "Summary",         ICON_FA_INFO_CIRCLE,"Game details and active override summary."},
    {SettingsPage::Display,        "Graphics & Perf", ICON_FA_IMAGE,      "Per-game resolution, PGXP, and enhancements."},
    {SettingsPage::Controller,     "Controllers",     ICON_FA_GAMEPAD,    "Per-game controller type and mappings."},
    {SettingsPage::Audio,          "Audio",           ICON_FA_VOLUME_UP,  "Per-game audio overrides and latency."},
    {SettingsPage::Console,        "Console",         ICON_FA_TV,         "Per-game region, CPU, and cheat toggles."},
    {SettingsPage::Emulation,      "Emulation",       ICON_FA_SLIDERS_H,  "Per-game speed and frame pacing overrides."},
    {SettingsPage::MemoryCards,    "Memory Cards",    ICON_FA_SD_CARD,    "Per-game memory card slot assignment."},
    {SettingsPage::Achievements,   "Achievements",    ICON_FA_TROPHY,     "Per-game achievement overrides."},
    {SettingsPage::Advanced,       "Advanced",        ICON_FA_WRENCH,     "Per-game specialist options."},
  };
  const CatItem* cats = game_settings ? kGameCats : kGlobalCats;
  const int cat_count = game_settings ? static_cast<int>(std::size(kGameCats)) : static_cast<int>(std::size(kGlobalCats));
  int cur_idx = 0;
  for (int i = 0; i < cat_count; i++)
  {
    if (cats[i].page == s_settings_page) { cur_idx = i; break; }
  }
  if (cats[cur_idx].page != s_settings_page)
    s_settings_page = cats[0].page;

  // Uniform dimmed backdrop across ALL in-game settings pages (including Post-Processing)
  ImDrawList* bgdl = ImGui::GetBackgroundDrawList();
  const ImU32 dim_col = System::IsValid()
    ? (dark ? IM_COL32(8, 11, 18, 228)
            : ImGui::GetColorU32(ImVec4(UIBackgroundColor.x, UIBackgroundColor.y, UIBackgroundColor.z, 0.93f)))
    : ink(UIBackgroundColor);
  bgdl->AddRectFilled(ImVec2(0, 0), disp, dim_col);
  if (anniversary)
    ImGuiFullscreen::DrawAnniversaryStripes(bgdl, pt(1174, 0), LayoutScale(58));

  // L / R switch category cleanly without leaving current content focus
  if (!blocked)
  {
    const int next_cat = NXDashboardNavigation::StepTopTabLR(
      cur_idx, cat_count, ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false),
      ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false), blocked);
    if (next_cat != cur_idx)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      cur_idx = next_cat;
      s_settings_page = cats[cur_idx].page;
      QueueResetFocus();
    }
  }

  // Strip trailing region/lang dumps on game title
  std::string hdr_title = game_settings
    ? fmt::format("Per-Game Settings  -  {}", s_game_settings_entry ? s_game_settings_entry->title : System::GetGameTitle())
    : "Global Settings";
  if (game_settings)
  {
    while (true)
    {
      const size_t end = hdr_title.find_last_not_of(" \t");
      if (end == std::string::npos || hdr_title[end] != ')') break;
      const size_t open = hdr_title.rfind('(', end);
      if (open == std::string::npos) break;
      const std::string tag = hdr_title.substr(open, end - open + 1);
      if (tag.find("Disc ") != std::string::npos || tag.find("disc ") != std::string::npos) break;
      hdr_title.resize(open);
    }
    while (!hdr_title.empty() && hdr_title.back() == ' ') hdr_title.pop_back();
  }

  static float s_ig_cat_pill_y = -1.0f;
  const ImGuiWindowFlags shell_flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                       (blocked ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0);

  // Header & Left Category Rail (fixed frosted chrome)
  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), ImVec2(disp.x, LayoutScale(66.0f)), "nx_ig_settings_hdr",
                            ImVec4(0, 0, 0, 0), 0.0f, 0.0f, ImGuiWindowFlags_NoBackground | shell_flags))
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImage(s_app_icon_texture.get(), pt(30, 14), pt(64, 48));
    dl->PushClipRect(pt(74, 10), pt(anniversary ? 950.0f : 1020.0f, 54), true);
    dl->AddText(g_large_font, LayoutScale(24.0f), px(74, 17), ink(UIBackgroundTextColor), hdr_title.c_str());
    dl->PopClipRect();
    if (game_settings)
    {
      const ImVec2 ba = pt(1038, 15), bb = pt(1236, 51);
      ImGui::SetCursorScreenPos(ba);
      if (ImGui::InvisibleButton("##reset_ov", bb - ba) && !blocked)
        DoClearGameSettings();
      const bool hov = !IsGamepadInputSource() && ImGui::IsItemHovered();
      dl->AddRectFilled(ba, bb, ink(hov ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(18));
      dl->AddRect(ba, bb, ink(hov ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(18));
      const char* rl = ICON_FA_UNDO "  Reset Overrides";
      const ImVec2 rs = g_medium_font->CalcTextSizeA(LayoutScale(14.5f), FLT_MAX, 0.0f, rl);
      dl->AddText(g_medium_font, LayoutScale(14.5f),
                  ImVec2(std::floor((ba.x + bb.x - rs.x) * 0.5f + 0.5f), std::floor((ba.y + bb.y - rs.y) * 0.5f + 0.5f)),
                  ink(UIPrimaryTextColor), rl);
    }
    dl->AddLine(pt(30, 62), pt(1250, 62), ink(ImGuiFullscreen::ModAlpha(UIBackgroundLineColor, 0.65f)));
  }
  EndFullscreenWindow();

  // Left Frosted Category Rail
  if (BeginFullscreenWindow(pt(34, 72), pt(274, 574), "nx_ig_settings_rail",
                            ImVec4(0, 0, 0, 0), 0.0f, 0.0f, ImGuiWindowFlags_NoBackground | shell_flags))
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 ra = pt(34, 72), rb = pt(308, 646);
    dl->AddRectFilled(ra + LayoutScale(0, 6), rb + LayoutScale(0, 6), IM_COL32(0, 0, 0, dark ? 95 : 28), LayoutScale(18));
    dl->AddRectFilled(ra, rb, ink(UIPrimaryColor), LayoutScale(18));
    dl->AddRect(ra, rb, ink(UIPrimaryLineColor), LayoutScale(18));

    const float step = game_settings ? 52.0f : 45.2f;
    const float ch = game_settings ? 44.0f : 38.0f;
    const float top = 86.0f;
    const float target_y = top + cur_idx * step;
    if (s_ig_cat_pill_y < 0.0f || s_reduce_animations) s_ig_cat_pill_y = target_y;
    else s_ig_cat_pill_y += (target_y - s_ig_cat_pill_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);
    DrawSwitchActivePill(dl, pt(44, s_ig_cat_pill_y), pt(298, s_ig_cat_pill_y + ch), 10.0f, false);

    for (int i = 0; i < cat_count; i++)
    {
      const float cy = top + i * step;
      const ImVec2 a = pt(44, cy), b = pt(298, cy + ch);
      ImGui::SetCursorScreenPos(a);
      ImGui::PushID(i + 700);
      if (ImGui::InvisibleButton("##ig_cat", b - a) && !blocked)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
        s_settings_page = cats[i].page;
        QueueResetFocus();
      }
      const bool hov = !IsGamepadInputSource() && ImGui::IsItemHovered();
      ImGui::PopID();
      const bool act = (i == cur_idx);
      if (!act && hov)
      {
        dl->AddRectFilled(a, b, ink(UIPrimaryLightColor), LayoutScale(10));
        dl->AddRect(a, b, ink(UITextHighlightColor), LayoutScale(10), 0, LayoutScale(1.4f));
      }
      const ImVec4 tcol = (act && !anniversary && s_theme != NXTheme::Light) ? ImVec4(1, 1, 1, 1)
                        : (act ? UIPrimaryTextColor : (hov ? UIBackgroundTextColor : UIDisabledColor));
      const float fs = game_settings ? 17.5f : 16.0f;
      dl->AddText(g_medium_font, LayoutScale(fs), px(62, cy + (ch - fs) * 0.5f - 1.0f), ink(tcol), cats[i].icon);
      dl->AddText(g_medium_font, LayoutScale(fs), px(96, cy + (ch - fs) * 0.5f - 1.0f), ink(tcol), cats[i].name);
    }
  }
  EndFullscreenWindow();

  // Right Frosted Settings Content Panel (modernized surface around every existing DuckStation setting page)
  ImDrawList* fdl = ImGui::GetBackgroundDrawList();
  const ImVec2 pa = pt(324, 72), pb = pt(1246, 646);
  fdl->AddRectFilled(pa + LayoutScale(0, 6), pb + LayoutScale(0, 6), IM_COL32(0, 0, 0, dark ? 95 : 28), LayoutScale(18));
  fdl->AddRectFilled(pa, pb, ink(UIPrimaryColor), LayoutScale(18));
  fdl->AddRect(pa, pb, ink(UIPrimaryLineColor), LayoutScale(18));
  fdl->AddText(g_large_font, LayoutScale(26.0f), px(352, 92), ink(UIPrimaryTextColor), cats[cur_idx].icon);
  fdl->AddText(g_large_font, LayoutScale(25.0f), px(394, 88), ink(UIPrimaryTextColor), cats[cur_idx].name);
  fdl->AddText(g_medium_font, LayoutScale(15.5f), px(394, 118), ink(UIDisabledColor), cats[cur_idx].sub);
  {
    const char* scope_txt = game_settings ? ICON_FA_INFO_CIRCLE "  Per-Game" : ICON_FA_GLOBE "  Global";
    const ImVec2 sa = pt(1090, 92), sb = pt(1222, 120);
    fdl->AddRectFilled(sa, sb, ink(game_settings ? UISecondaryWeakColor : UIPrimaryDarkColor), LayoutScale(14));
    fdl->AddRect(sa, sb, ink(game_settings ? UISecondaryStrongColor : UIPrimaryLineColor), LayoutScale(14));
    const ImVec2 ssz = g_medium_font->CalcTextSizeA(LayoutScale(13.0f), FLT_MAX, 0.0f, scope_txt);
    fdl->AddText(g_medium_font, LayoutScale(13.0f),
                 ImVec2(std::floor((sa.x + sb.x - ssz.x) * 0.5f + 0.5f), std::floor((sa.y + sb.y - ssz.y) * 0.5f + 0.5f)),
                 ink(game_settings ? UIPrimaryTextColor : UIDisabledColor), scope_txt);
  }
  fdl->AddLine(pt(348, 146), pt(1222, 146), ink(UIPrimaryLineColor));

  if (IsFocusResetQueued())
    ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));

  if (BeginFullscreenWindow(
        pt(336, 152), pt(898, 484),
        TinyString::from_format("settings_page_{}", static_cast<u32>(s_settings_page)).c_str(),
        ImVec4(0, 0, 0, 0), 0.0f, 0.0f,
        ImGuiWindowFlags_NoBackground | (blocked ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0)))
  {
    if (ResetFocusHere() || just_closed)
      ImGuiFullscreen::ForceKeyNavEnabled();

    if (!blocked && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && WantsToCloseMenu())
      ReturnToPreviousWindow();

    auto lock = Host::GetSettingsLock();

    if (game_settings)
    {
      const std::string& gtitle = s_game_settings_entry ? s_game_settings_entry->title : System::GetGameTitle();
      const std::string& gserial = s_game_settings_entry ? s_game_settings_entry->serial : System::GetGameSerial();
      ImGuiFullscreen::BeginMenuButtons();
      ImDrawList* bdl = ImGui::GetWindowDrawList();
      const ImVec2 bp = ImGui::GetCursorScreenPos();
      const float bw = ImGui::GetContentRegionAvail().x;
      const float bh = LayoutScale(48.0f);
      bdl->AddRectFilled(bp, bp + ImVec2(bw, bh), ImGui::GetColorU32(UISecondaryWeakColor), LayoutScale(10.0f));
      bdl->AddRect(bp, bp + ImVec2(bw, bh), ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(10.0f), 0, LayoutScale(1.4f));
      bdl->AddRectFilled(bp, bp + ImVec2(LayoutScale(5.0f), bh), ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(3.0f));
      const std::string banner = fmt::format(ICON_FA_INFO_CIRCLE "  Per-Game Overrides  -  {} ({})", gtitle, gserial);
      bdl->PushClipRect(bp + ImVec2(LayoutScale(14.0f), 0.0f), bp + ImVec2(bw - LayoutScale(14.0f), bh), true);
      bdl->AddText(g_medium_font, LayoutScale(16.5f),
                   ImVec2(std::floor(bp.x + LayoutScale(16.0f) + 0.5f), std::floor(bp.y + (bh - LayoutScale(16.5f)) * 0.5f + 0.5f)),
                   ImGui::GetColorU32(UIPrimaryTextColor), banner.c_str());
      bdl->PopClipRect();
      ImGui::Dummy(ImVec2(bw, bh + LayoutScale(6.0f)));
      ImGuiFullscreen::EndMenuButtons();
    }

    switch (s_settings_page)
    {
      case SettingsPage::QuickSettings:  DrawNXQuickSettingsPage(game_settings); break;
      case SettingsPage::Summary:        DrawSummarySettingsPage(); break;
      case SettingsPage::Interface:      DrawInterfaceSettingsPage(); break;
      case SettingsPage::BIOS:           DrawBIOSSettingsPage(); break;
      case SettingsPage::Emulation:      DrawEmulationSettingsPage(); break;
      case SettingsPage::Console:        DrawConsoleSettingsPage(); break;
      case SettingsPage::Display:        DrawDisplaySettingsPage(); break;
      case SettingsPage::PostProcessing: DrawPostProcessingSettingsPage(); break;
      case SettingsPage::Audio:
#ifdef __SWITCH__
        ImGui::PushID("ig_nx_audio"); DrawNXInterfaceAudioSection(); ImGui::PopID();
#endif
        DrawAudioSettingsPage();
        break;
      case SettingsPage::MemoryCards:    DrawMemoryCardSettingsPage(); break;
      case SettingsPage::Controller:     DrawControllerSettingsPage(); break;
      case SettingsPage::Hotkey:         DrawHotkeySettingsPage(); break;
      case SettingsPage::Achievements:   DrawAchievementsSettingsPage(); break;
      case SettingsPage::Advanced:       DrawAdvancedSettingsPage(); break;
      default: break;
    }
  }
  EndFullscreenWindow();

  // Unified enlarged footer with realistic Switch controllers + official Kenney Switch prompts
  ImDrawList* foot_dl = ImGui::GetForegroundDrawList();
  foot_dl->AddLine(pt(28, 655), pt(1252, 655), ink(ImGuiFullscreen::ModAlpha(UIBackgroundLineColor, 0.65f)));
  DrawSwitchControllersBar(foot_dl, 32.0f);
  if (anniversary)
    ImGuiFullscreen::DrawAnniversaryStripes(foot_dl, pt(1174, 656), LayoutScale(64));
  const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
  const ImU32 fg = ink(UIBackgroundTextColor);
  const std::array<NXUIAssets::PromptItem, 5> igp = {{
    {NXUIAssets::PromptIcon::L, "Prev"},
    {NXUIAssets::PromptIcon::R, "Next"},
    {NXUIAssets::PromptIcon::DPad, "Navigate"},
    {swapped ? NXUIAssets::PromptIcon::A : NXUIAssets::PromptIcon::B, "Back"},
    {swapped ? NXUIAssets::PromptIcon::B : NXUIAssets::PromptIcon::A, "Select"},
  }};
  float ipx = LayoutScale(anniversary ? 1152.0f : 1248.0f);
  for (int pi = static_cast<int>(igp.size()) - 1; pi >= 0; pi--)
  {
    ipx -= NXUIAssets::MeasurePromptItem(igp[pi].icon, igp[pi].label, 17.5f, 28.0f);
    NXUIAssets::DrawPromptItem(foot_dl, igp[pi].icon, igp[pi].label, ImVec2(ipx, LayoutScale(687.0f)),
                               17.5f, 28.0f, false, fg, fg);
    ipx -= LayoutScale(22.0f);
  }
  SetFullscreenFooterText("");
  return;
#endif

  ImGuiIO& io = ImGui::GetIO();
  ImVec2 heading_size = ImVec2(
    io.DisplaySize.x, LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f + 2.0f));

  const float bg_alpha = System::IsValid() ? (s_settings_page == SettingsPage::PostProcessing ? 0.50f : 0.90f) : 1.0f;

  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), heading_size, "settings_category",
                            ImVec4(UIPrimaryColor.x, UIPrimaryColor.y, UIPrimaryColor.z, bg_alpha)))
  {
    static constexpr float ITEM_WIDTH = 25.0f;

    static constexpr const char* global_icons[] = {
      ICON_FA_TV,           ICON_FA_DICE_D20,    ICON_FA_COGS,   ICON_PF_MICROCHIP,
      ICON_PF_PICTURE,      ICON_FA_MAGIC,       ICON_PF_SOUND,  ICON_PF_GAMEPAD_ALT,
      ICON_PF_KEYBOARD_ALT, ICON_PF_MEMORY_CARD, ICON_FA_TROPHY, ICON_FA_EXCLAMATION_TRIANGLE};
    static constexpr const char* per_game_icons[] = {ICON_FA_PARAGRAPH,   ICON_FA_HDD,    ICON_FA_COGS,
                                                     ICON_PF_PICTURE,     ICON_PF_SOUND,  ICON_PF_GAMEPAD_ALT,
                                                     ICON_PF_MEMORY_CARD, ICON_FA_TROPHY, ICON_FA_EXCLAMATION_TRIANGLE};
    static constexpr SettingsPage global_pages[] = {
      SettingsPage::Interface, SettingsPage::Console,        SettingsPage::Emulation,    SettingsPage::BIOS,
      SettingsPage::Display,   SettingsPage::PostProcessing, SettingsPage::Audio,        SettingsPage::Controller,
      SettingsPage::Hotkey,    SettingsPage::MemoryCards,    SettingsPage::Achievements, SettingsPage::Advanced};
    static constexpr SettingsPage per_game_pages[] = {
      SettingsPage::Summary,     SettingsPage::Console,      SettingsPage::Emulation,
      SettingsPage::Display,     SettingsPage::Audio,        SettingsPage::Controller,
      SettingsPage::MemoryCards, SettingsPage::Achievements, SettingsPage::Advanced};
    static constexpr std::array<const char*, static_cast<u32>(SettingsPage::Count)> titles = {
      {FSUI_NSTR("Summary"),
#ifdef __SWITCH__
       FSUI_NSTR("Appearance"),
#else
       FSUI_NSTR("Interface Settings"),
#endif
        FSUI_NSTR("Console Settings"),
       FSUI_NSTR("Emulation Settings"), FSUI_NSTR("BIOS Settings"), FSUI_NSTR("Controller Settings"),
       FSUI_NSTR("Hotkey Settings"), FSUI_NSTR("Memory Card Settings"), FSUI_NSTR("Graphics Settings"),
       FSUI_NSTR("Post-Processing Settings"), FSUI_NSTR("Audio Settings"), FSUI_NSTR("Achievements Settings"),
       FSUI_NSTR("Advanced Settings")}};

    const bool game_settings = IsEditingGameSettings(GetEditingSettingsInterface());
    const u32 count =
      game_settings ? static_cast<u32>(std::size(per_game_pages)) : static_cast<u32>(std::size(global_pages));
    const char* const* icons = game_settings ? per_game_icons : global_icons;
    const SettingsPage* pages = game_settings ? per_game_pages : global_pages;
    u32 index = 0;
    for (u32 i = 0; i < count; i++)
    {
      if (pages[i] == s_settings_page)
      {
        index = i;
        break;
      }
    }

    BeginNavBar();

    if (!ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup))
    {
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, true) ||
          ImGui::IsKeyPressed(ImGuiKey_NavGamepadTweakSlow, true) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true))
      {
        index = (index == 0) ? (count - 1) : (index - 1);
        s_settings_page = pages[index];
        QueueResetFocus();
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, true) ||
               ImGui::IsKeyPressed(ImGuiKey_NavGamepadTweakFast, true) ||
               ImGui::IsKeyPressed(ImGuiKey_RightArrow, true))
      {
        index = (index + 1) % count;
        s_settings_page = pages[index];
        QueueResetFocus();
      }
    }

    if (NavButton(ICON_FA_BACKWARD, true, true))
      ReturnToPreviousWindow();

    if (s_game_settings_entry)
      NavTitle(s_game_settings_entry->title.c_str());
    else
      NavTitle(Host::TranslateToCString(TR_CONTEXT, titles[static_cast<u32>(pages[index])]));

    RightAlignNavButtons(count, ITEM_WIDTH, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);

    for (u32 i = 0; i < count; i++)
    {
      if (NavButton(icons[i], i == index, true, ITEM_WIDTH, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
      {
        s_settings_page = pages[i];
      }
    }

    EndNavBar();
  }

  EndFullscreenWindow();

  // we have to do this here, because otherwise it uses target, and jumps a frame later.
  if (IsFocusResetQueued())
    ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));

  if (BeginFullscreenWindow(
        ImVec2(0.0f, heading_size.y),
        ImVec2(io.DisplaySize.x, io.DisplaySize.y - heading_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT)),
        TinyString::from_format("settings_page_{}", static_cast<u32>(s_settings_page)).c_str(),
        ImVec4(UIBackgroundColor.x, UIBackgroundColor.y, UIBackgroundColor.z, bg_alpha)))
  {
    ResetFocusHere();

    if (ImGui::IsWindowFocused() && WantsToCloseMenu())
      ReturnToPreviousWindow();

    auto lock = Host::GetSettingsLock();

#ifdef __SWITCH__
    if (IsEditingGameSettings(GetEditingSettingsInterface()))
    {
      const std::string& gtitle = s_game_settings_entry ? s_game_settings_entry->title : System::GetGameTitle();
      const std::string& gserial = s_game_settings_entry ? s_game_settings_entry->serial : System::GetGameSerial();
      ImGuiFullscreen::BeginMenuButtons();
      ImDrawList* bdl = ImGui::GetWindowDrawList();
      const ImVec2 bp = ImGui::GetCursorScreenPos();
      const float bw = ImGui::GetContentRegionAvail().x;
      const float bh = LayoutScale(50.0f);
      bdl->AddRectFilled(bp, bp + ImVec2(bw, bh), ImGui::GetColorU32(UISecondaryWeakColor), LayoutScale(8.0f));
      bdl->AddRect(bp, bp + ImVec2(bw, bh), ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(8.0f), 0, LayoutScale(1.4f));
      bdl->AddRectFilled(bp, bp + ImVec2(LayoutScale(5.0f), bh), ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(3.0f));
      const std::string banner = fmt::format(ICON_FA_INFO_CIRCLE "  Per-Game Overrides  —  {} ({})", gtitle, gserial);
      bdl->PushClipRect(bp + ImVec2(LayoutScale(14.0f), 0.0f), bp + ImVec2(bw - LayoutScale(14.0f), bh), true);
      bdl->AddText(g_medium_font, LayoutScale(17.0f),
                   ImVec2(std::floor(bp.x + LayoutScale(16.0f) + 0.5f), std::floor(bp.y + (bh - LayoutScale(17.0f)) * 0.5f + 0.5f)),
                   ImGui::GetColorU32(UIPrimaryTextColor), banner.c_str());
      bdl->PopClipRect();
      ImGui::Dummy(ImVec2(bw, bh + LayoutScale(4.0f)));
      if (ImGuiFullscreen::MenuButton(ICON_FA_UNDO "  Reset Game Overrides",
                                      "Clear all per-game settings and return to global defaults."))
      {
        DoClearGameSettings();
      }
      ImGuiFullscreen::EndMenuButtons();
    }
#endif

    switch (s_settings_page)
    {
      case SettingsPage::Summary:
        DrawSummarySettingsPage();
        break;

      case SettingsPage::Interface:
        DrawInterfaceSettingsPage();
        break;

      case SettingsPage::BIOS:
        DrawBIOSSettingsPage();
        break;

      case SettingsPage::Emulation:
        DrawEmulationSettingsPage();
        break;

      case SettingsPage::Console:
        DrawConsoleSettingsPage();
        break;

      case SettingsPage::Display:
        DrawDisplaySettingsPage();
        break;

      case SettingsPage::PostProcessing:
        DrawPostProcessingSettingsPage();
        break;

      case SettingsPage::Audio:
        DrawAudioSettingsPage();
        break;

      case SettingsPage::MemoryCards:
        DrawMemoryCardSettingsPage();
        break;

      case SettingsPage::Controller:
        DrawControllerSettingsPage();
        break;

      case SettingsPage::Hotkey:
        DrawHotkeySettingsPage();
        break;

      case SettingsPage::Achievements:
        DrawAchievementsSettingsPage();
        break;

      case SettingsPage::Advanced:
        DrawAdvancedSettingsPage();
        break;

      default:
        break;
    }
  }

  EndFullscreenWindow();

  if (IsGamepadInputSource())
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_XBOX_DPAD_LEFT_RIGHT, FSUI_VSTR("Change Page")),
                                       std::make_pair(ICON_PF_XBOX_DPAD_UP_DOWN, FSUI_VSTR("Navigate")),
                                       std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                                       std::make_pair(CancelKeyIcon(), FSUI_VSTR("Back"))});
  }
  else
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_ARROW_LEFT ICON_PF_ARROW_RIGHT, FSUI_VSTR("Change Page")),
                                       std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN, FSUI_VSTR("Navigate")),
                                       std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")),
                                       std::make_pair(ICON_PF_ESC, FSUI_VSTR("Back"))});
  }
}

void FullscreenUI::DrawSummarySettingsPage()
{
  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Details"));

#ifdef __SWITCH__
  if (s_game_settings_entry)
  {
    const auto info_row = [](const char* icon_label, const char* title, const std::string_view value) {
      const std::string val_str(value);
      if (MenuButton(icon_label, val_str.c_str(), true))
        ImGuiFullscreen::OpenInfoMessageDialog(title, val_str);
    };
    info_row(FSUI_ICONSTR(ICON_FA_WINDOW_MAXIMIZE, "Title"), FSUI_STR("Title").c_str(), s_game_settings_entry->title);
    info_row(FSUI_ICONSTR(ICON_FA_PAGER, "Serial"), FSUI_STR("Serial").c_str(), s_game_settings_entry->serial);
    info_row(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Type"), FSUI_STR("Type").c_str(),
             GameList::GetEntryTypeDisplayName(s_game_settings_entry->type));
    info_row(FSUI_ICONSTR(ICON_FA_BOX, "Region"), FSUI_STR("Region").c_str(),
             Settings::GetDiscRegionDisplayName(s_game_settings_entry->region));
    info_row(FSUI_ICONSTR(ICON_FA_STAR, "Compatibility Rating"), FSUI_STR("Compatibility Rating").c_str(),
             GameDatabase::GetCompatibilityRatingDisplayName(s_game_settings_entry->compatibility));
    info_row(FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Path"), FSUI_STR("Path").c_str(), s_game_settings_entry->path);
  }
#else
  if (s_game_settings_entry)
  {
    if (MenuButton(FSUI_ICONSTR(ICON_FA_WINDOW_MAXIMIZE, "Title"), s_game_settings_entry->title.c_str(), true))
      CopyTextToClipboard(FSUI_STR("Game title copied to clipboard."), s_game_settings_entry->title);
    if (MenuButton(FSUI_ICONSTR(ICON_FA_PAGER, "Serial"), s_game_settings_entry->serial.c_str(), true))
      CopyTextToClipboard(FSUI_STR("Game serial copied to clipboard."), s_game_settings_entry->serial);
    if (MenuButton(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Type"),
                   GameList::GetEntryTypeDisplayName(s_game_settings_entry->type), true))
    {
      CopyTextToClipboard(FSUI_STR("Game type copied to clipboard."),
                          GameList::GetEntryTypeDisplayName(s_game_settings_entry->type));
    }
    if (MenuButton(FSUI_ICONSTR(ICON_FA_BOX, "Region"),
                   Settings::GetDiscRegionDisplayName(s_game_settings_entry->region), true))
    {
      CopyTextToClipboard(FSUI_STR("Game region copied to clipboard."),
                          Settings::GetDiscRegionDisplayName(s_game_settings_entry->region));
    }
    if (MenuButton(FSUI_ICONSTR(ICON_FA_STAR, "Compatibility Rating"),
                   GameDatabase::GetCompatibilityRatingDisplayName(s_game_settings_entry->compatibility), true))
    {
      CopyTextToClipboard(FSUI_STR("Game compatibility rating copied to clipboard."),
                          GameDatabase::GetCompatibilityRatingDisplayName(s_game_settings_entry->compatibility));
    }
    if (MenuButton(FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Path"), s_game_settings_entry->path.c_str(), true))
    {
      CopyTextToClipboard(FSUI_STR("Game path copied to clipboard."), s_game_settings_entry->path);
    }
  }
#endif
  else
  {
    MenuButton(FSUI_ICONSTR(ICON_FA_BAN, "Details unavailable for game not scanned in game list."), "");
  }

  MenuHeading(FSUI_CSTR("Options"));

  if (MenuButton(FSUI_ICONSTR(ICON_FA_COPY, "Copy Settings"),
                 FSUI_CSTR("Copies the current global settings to this game.")))
  {
    DoCopyGameSettings();
  }
  if (MenuButton(FSUI_ICONSTR(ICON_FA_TRASH, "Clear Settings"), FSUI_CSTR("Clears all settings set for this game.")))
  {
    DoClearGameSettings();
  }

  EndMenuButtons();
}

void FullscreenUI::DrawInterfaceSettingsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Behavior"));

  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_PAUSE, "Pause On Start"),
                    FSUI_CSTR("Pauses the emulator when a game is started."), "Main", "StartPaused", false);
#ifndef __SWITCH__
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_VIDEO, "Pause On Focus Loss"),
                    FSUI_CSTR("Pauses the emulator when you minimize the window or switch to another "
                              "application, and unpauses when you switch back."),
                    "Main", "PauseOnFocusLoss", false);
#endif
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_POWER_OFF, "Confirm Power Off"),
    FSUI_CSTR("Determines whether a prompt will be displayed to confirm shutting down the emulator/game "
              "when the hotkey is pressed."),
    "Main", "ConfirmPowerOff", true);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_SAVE, "Save State On Exit"),
                    FSUI_CSTR("Automatically saves the emulator state when powering down or exiting. You can then "
                              "resume directly from where you left off next time."),
                    "Main", "SaveStateOnExit", true);
#ifndef __SWITCH__
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_WINDOW_MAXIMIZE, "Start Fullscreen"),
                    FSUI_CSTR("Automatically switches to fullscreen mode when the program is started."), "Main",
                    "StartFullscreen", false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_MOUSE, "Double-Click Toggles Fullscreen"),
                    FSUI_CSTR("Switches between full screen and windowed when the window is double-clicked."), "Main",
                    "DoubleClickTogglesFullscreen", true);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_MOUSE_POINTER, "Hide Cursor In Fullscreen"),
                    FSUI_CSTR("Hides the mouse pointer/cursor when the emulator is in fullscreen mode."), "Main",
                    "HideCursorInFullscreen", true);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_MAGIC, "Inhibit Screensaver"),
    FSUI_CSTR("Prevents the screen saver from activating and the host from sleeping while emulation is running."),
    "Main", "InhibitScreensaver", true);
#endif
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_COGS, "Apply Per-Game Settings"),
    FSUI_CSTR("When enabled, per-game settings will be applied, and incompatible enhancements will be disabled."),
    "Main", "ApplyGameSettings", true);
#ifdef __SWITCH__
  MenuHeading("Appearance");
  if (MenuButtonWithValue(ICON_FA_PAINT_BRUSH " Theme", "Apply a theme throughout DuckStation.",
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
    });
  }
  if (DrawToggleSetting(bsi, "Reduce interface animations", "Minimize menu transitions, fades, and floating symbols.",
                        "Main", "NXReduceAnimations", false))
  {
    s_reduce_animations = bsi->GetBoolValue("Main", "NXReduceAnimations", false);
    ImGuiFullscreen::SetReduceAnimations(s_reduce_animations);
  }
  if (DrawToggleSetting(bsi, "Decorative animations", "Gently float and rotate PlayStation symbols across the background.",
                        "Main", "NXAmbientBackground", true))
    s_animate_symbols = bsi->GetBoolValue("Main", "NXAmbientBackground", true);
  DrawToggleSetting(bsi, "Startup animation", "Show the DuckStation presentation when opening the launcher.",
                    "Main", "NXStartupPresentation", true);
  MenuHeading("Audio Personalization");
  if (DrawToggleSetting(bsi, ICON_FA_HEADPHONES "  Background music",
                        "Play the original ambient soundtrack ('Glass Horizon') on the dashboard.",
                        "NXAudio", "MusicEnabled", true))
    ApplyNXAudioSettings(bsi);
  if (bsi->GetBoolValue("NXAudio", "MusicEnabled", true))
  {
    s32 mv = std::clamp(bsi->GetIntValue("NXAudio", "MusicVolume", 50), 0, 100);
    if (RangeButton(ICON_FA_VOLUME_DOWN "  Music volume", "Adjust dashboard background music volume.",
                    &mv, 0, 100, 5, "%d%%"))
    {
      bsi->SetIntValue("NXAudio", "MusicVolume", mv);
      SetSettingsChanged(bsi);
      ApplyNXAudioSettings(bsi);
    }
  }
  if (DrawToggleSetting(bsi, ICON_FA_VOLUME_UP "  Navigation sounds",
                        "Play subtle sounds when moving, confirming, toggling, and opening menus.",
                        "NXAudio", "SfxEnabled", true))
  {
    ApplyNXAudioSettings(bsi);
    SwitchUIAudio::PlaySfx(bsi->GetBoolValue("NXAudio", "SfxEnabled", true) ? SwitchUIAudio::Sfx::ToggleOn
                                                                            : SwitchUIAudio::Sfx::ToggleOff);
  }
  if (bsi->GetBoolValue("NXAudio", "SfxEnabled", true))
  {
    s32 sv = std::clamp(bsi->GetIntValue("NXAudio", "SfxVolume", 65), 0, 100);
    if (RangeButton(ICON_FA_VOLUME_UP "  Navigation sound volume", "Adjust UI navigation effect volume.",
                    &sv, 0, 100, 5, "%d%%"))
    {
      bsi->SetIntValue("NXAudio", "SfxVolume", sv);
      SetSettingsChanged(bsi);
      ApplyNXAudioSettings(bsi);
    }
  }
  if (DrawToggleSetting(bsi, ICON_FA_TROPHY "  Achievement sounds",
                        "Play celebratory chimes when unlocking trophies and Platinum mastery.",
                        "NXAudio", "AchievementSfxEnabled", true))
  {
    ApplyNXAudioSettings(bsi);
    if (bsi->GetBoolValue("NXAudio", "AchievementSfxEnabled", true))
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Trophy);
  }
#else
  if (DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_PAINT_BRUSH, "Use Light Theme"),
                        FSUI_CSTR("Uses a light coloured theme instead of the default dark theme."), "Main",
                        "UseLightFullscreenUITheme", false))
  {
    ImGuiFullscreen::SetTheme(bsi->GetBoolValue("Main", "UseLightFullscreenUITheme", false));
  }
#endif

  if (DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_SYNC, "Swap confirm and back button"),
                        FSUI_CSTR("In menu swap the face buttons used for confirmation and returning."), "Main",
                        "FullscreenGUISwapConfirmCancel", DEFAULT_SWAP_CONFIRM_CANCEL))
  {
    ImGuiManager::SetSwapConfirmCancel(
      bsi->GetBoolValue("Main", "FullscreenGUISwapConfirmCancel", DEFAULT_SWAP_CONFIRM_CANCEL));
  }

#ifndef __SWITCH__
  {
    // Have to do this the annoying way, because it's host-derived.
    const auto language_list = Host::GetAvailableLanguageList();
    TinyString current_language = bsi->GetTinyStringValue("Main", "Language", "");
    const char* current_language_name = "Unknown";
    for (const auto& [language, code] : language_list)
    {
      if (current_language == code)
        current_language_name = language;
    }
    if (MenuButtonWithValue(FSUI_ICONSTR(ICON_FA_LANGUAGE, "UI Language"),
                            FSUI_CSTR("Chooses the language used for UI elements."), current_language_name))
    {
      ImGuiFullscreen::ChoiceDialogOptions options;
      for (const auto& [language, code] : language_list)
        options.emplace_back(fmt::format("{} [{}]", language, code), (current_language == code));
      OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_LANGUAGE, "UI Language"), false, std::move(options),
                       [language_list](s32 index, const std::string& title, bool checked) {
                         if (static_cast<u32>(index) >= language_list.size())
                           return;

                         Host::RunOnCPUThread(
                           [language = language_list[index].second]() { Host::ChangeLanguage(language); });
                         ImGuiFullscreen::CloseChoiceDialog();
                       });
    }
  }
#endif

#ifdef ENABLE_DISCORD_PRESENCE
  MenuHeading(FSUI_CSTR("Integration"));
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_CHARGING_STATION, "Enable Discord Presence"),
                    FSUI_CSTR("Shows the game you are currently playing as part of your profile in Discord."), "Main",
                    "EnableDiscordPresence", false);
#endif

  MenuHeading(FSUI_CSTR("On-Screen Display"));
  DrawIntSpinBoxSetting(bsi, FSUI_ICONSTR(ICON_FA_SEARCH, "OSD Scale"),
                        FSUI_CSTR("Determines how large the on-screen messages and monitor are."), "Display",
                        "OSDScale", 100, 25, 500, 1, "%d%%");
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_LIST, "Show OSD Messages"),
                    FSUI_CSTR("Shows on-screen-display messages when events occur."), "Display", "ShowOSDMessages",
                    true);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_CLOCK, "Show Speed"),
    FSUI_CSTR(
      "Shows the current emulation speed of the system in the top-right corner of the display as a percentage."),
    "Display", "ShowSpeed", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_RULER, "Show FPS"),
    FSUI_CSTR("Shows the number of frames (or v-syncs) displayed per second by the system in the top-right "
              "corner of the display."),
    "Display", "ShowFPS", false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_BARS, "Show GPU Statistics"),
                    FSUI_CSTR("Shows information about the emulated GPU in the top-right corner of the display."),
                    "Display", "ShowGPUStatistics", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_STOPWATCH, "Show Latency Statistics"),
    FSUI_CSTR("Shows information about input and audio latency in the top-right corner of the display."), "Display",
    "ShowLatencyStatistics", false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_BATTERY_HALF, "Show CPU Usage"),
                    FSUI_CSTR("Shows the host's CPU usage based on threads in the top-right corner of the display."),
                    "Display", "ShowCPU", false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_SPINNER, "Show GPU Usage"),
                    FSUI_CSTR("Shows the host's GPU usage in the top-right corner of the display."), "Display",
                    "ShowGPU", false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_RULER_HORIZONTAL, "Show Frame Times"),
                    FSUI_CSTR("Shows a visual history of frame times in the upper-left corner of the display."),
                    "Display", "ShowFrameTimes", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_RULER_VERTICAL, "Show Resolution"),
    FSUI_CSTR("Shows the current rendering resolution of the system in the top-right corner of the display."),
    "Display", "ShowResolution", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_GAMEPAD, "Show Controller Input"),
    FSUI_CSTR("Shows the current controller state of the system in the bottom-left corner of the display."), "Display",
    "ShowInputs", false);

  EndMenuButtons();
}

void FullscreenUI::DrawBIOSSettingsPage()
{
  static constexpr const std::array config_keys = {"", "PathNTSCJ", "PathNTSCU", "PathPAL"};

  SettingsInterface* bsi = GetEditingSettingsInterface();
  const bool game_settings = IsEditingGameSettings(bsi);

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("BIOS Selection"));

  for (u32 i = 0; i < static_cast<u32>(ConsoleRegion::Count); i++)
  {
    const ConsoleRegion region = static_cast<ConsoleRegion>(i);
    if (region == ConsoleRegion::Auto)
      continue;

    TinyString title;
    title.format(FSUI_FSTR("BIOS for {}"), Settings::GetConsoleRegionDisplayName(region));

    const std::optional<SmallString> filename(bsi->GetOptionalSmallStringValue(
      "BIOS", config_keys[i], game_settings ? std::nullopt : std::optional<const char*>("")));

    if (MenuButtonWithValue(title,
                            SmallString::from_format(FSUI_FSTR("BIOS to use when emulating {} consoles."),
                                                     Settings::GetConsoleRegionDisplayName(region)),
                            filename.has_value() ? (filename->empty() ? FSUI_CSTR("Auto-Detect") : filename->c_str()) :
                                                   FSUI_CSTR("Use Global Setting")))
    {
      ImGuiFullscreen::ChoiceDialogOptions options;
      auto images = BIOS::FindBIOSImagesInDirectory(EmuFolders::Bios.c_str());
      options.reserve(images.size() + 2);
      if (IsEditingGameSettings(bsi))
        options.emplace_back(FSUI_STR("Use Global Setting"), !filename.has_value());
      options.emplace_back(FSUI_STR("Auto-Detect"), filename.has_value() && filename->empty());
      for (auto& [path, info] : images)
      {
        const bool selected = (filename.has_value() && filename.value() == path);
        options.emplace_back(std::move(path), selected);
      }

      OpenChoiceDialog(title, false, std::move(options),
                       [game_settings, i](s32 index, const std::string& path, bool checked) {
                         if (index >= 0)
                         {
                           auto lock = Host::GetSettingsLock();
                           SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
                           if (game_settings && index == 0)
                             bsi->DeleteValue("BIOS", config_keys[i]);
                           else
                             bsi->SetStringValue("BIOS", config_keys[i], path.c_str());
                           SetSettingsChanged(bsi);
                         }
                         CloseChoiceDialog();
                       });
    }
  }

  DrawFolderSetting(bsi, FSUI_CSTR("BIOS Directory"), "BIOS", "SearchDirectory", EmuFolders::Bios);

  MenuHeading(FSUI_CSTR("Patches"));

  DrawToggleSetting(bsi, FSUI_CSTR("Enable Fast Boot"),
                    FSUI_CSTR("Patches the BIOS to skip the boot animation. Safe to enable."), "BIOS", "PatchFastBoot",
                    Settings::DEFAULT_FAST_BOOT_VALUE);
  DrawToggleSetting(bsi, FSUI_CSTR("Enable TTY Logging"),
                    FSUI_CSTR("Logs BIOS calls to printf(). Not all games contain debugging messages."), "BIOS",
                    "TTYLogging", false);

  EndMenuButtons();
}

void FullscreenUI::DrawConsoleSettingsPage()
{
  static constexpr const std::array cdrom_read_speeds = {
    FSUI_NSTR("None (Double Speed)"), FSUI_NSTR("2x (Quad Speed)"), FSUI_NSTR("3x (6x Speed)"),
    FSUI_NSTR("4x (8x Speed)"),       FSUI_NSTR("5x (10x Speed)"),  FSUI_NSTR("6x (12x Speed)"),
    FSUI_NSTR("7x (14x Speed)"),      FSUI_NSTR("8x (16x Speed)"),  FSUI_NSTR("9x (18x Speed)"),
    FSUI_NSTR("10x (20x Speed)"),
  };

  static constexpr const std::array cdrom_seek_speeds = {
    FSUI_NSTR("Infinite/Instantaneous"),
    FSUI_NSTR("None (Normal Speed)"),
    FSUI_NSTR("2x"),
    FSUI_NSTR("3x"),
    FSUI_NSTR("4x"),
    FSUI_NSTR("5x"),
    FSUI_NSTR("6x"),
    FSUI_NSTR("7x"),
    FSUI_NSTR("8x"),
    FSUI_NSTR("9x"),
    FSUI_NSTR("10x"),
  };

  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Console Settings"));

  DrawEnumSetting(bsi, FSUI_ICONSTR(ICON_FA_GLOBE, "Region"), FSUI_CSTR("Determines the emulated hardware type."),
                  "Console", "Region", Settings::DEFAULT_CONSOLE_REGION, &Settings::ParseConsoleRegionName,
                  &Settings::GetConsoleRegionName, &Settings::GetConsoleRegionDisplayName, ConsoleRegion::Count);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_MEMORY, " Enable 8MB RAM"),
    FSUI_CSTR("Enables an additional 6MB of RAM to obtain a total of 2+6 = 8MB, usually present on dev consoles."),
    "Console", "Enable8MBRAM", false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_MAGIC, "Disable All Enhancements"),
                    FSUI_CSTR("Temporarily disables all enhancements, useful when testing."), "Main",
                    "DisableAllEnhancements", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_FROWN, "Enable Cheats"),
    FSUI_CSTR("Automatically loads and applies cheats on game start. Cheats can break games and saves."), "Console",
    "EnableCheats", false);

  MenuHeading(FSUI_CSTR("CPU Emulation"));

  DrawEnumSetting(bsi, FSUI_ICONSTR(ICON_FA_BOLT, "Execution Mode"),
                  FSUI_CSTR("Determines how the emulated CPU executes instructions."), "CPU", "ExecutionMode",
                  Settings::DEFAULT_CPU_EXECUTION_MODE, &Settings::ParseCPUExecutionMode,
                  &Settings::GetCPUExecutionModeName, &Settings::GetCPUExecutionModeDisplayName,
                  CPUExecutionMode::Count);

  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_TACHOMETER_ALT, "Enable Overclocking"),
                    FSUI_CSTR("When this option is chosen, the clock speed set below will be used."), "CPU",
                    "OverclockEnable", false);

  const bool oc_enable = GetEffectiveBoolSetting(bsi, "CPU", "OverclockEnable", false);
  if (oc_enable)
  {
    u32 oc_numerator = GetEffectiveUIntSetting(bsi, "CPU", "OverclockNumerator", 1);
    u32 oc_denominator = GetEffectiveUIntSetting(bsi, "CPU", "OverclockDenominator", 1);
    s32 oc_percent = static_cast<s32>(Settings::CPUOverclockFractionToPercent(oc_numerator, oc_denominator));
    if (RangeButton(FSUI_CSTR("Overclocking Percentage"),
                    FSUI_CSTR("Selects the percentage of the normal clock speed the emulated hardware will run at."),
                    &oc_percent, 10, 1000, 10, "%d%%"))
    {
      Settings::CPUOverclockPercentToFraction(oc_percent, &oc_numerator, &oc_denominator);
      bsi->SetUIntValue("CPU", "OverclockNumerator", oc_numerator);
      bsi->SetUIntValue("CPU", "OverclockDenominator", oc_denominator);
      SetSettingsChanged(bsi);
    }
  }

  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_MICROCHIP, "Enable Recompiler ICache"),
                    FSUI_CSTR("Makes games run closer to their console framerate, at a small cost to performance."),
                    "CPU", "RecompilerICache", false);

  MenuHeading(FSUI_CSTR("CD-ROM Emulation"));

  DrawIntListSetting(
    bsi, FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Read Speedup"),
    FSUI_CSTR(
      "Speeds up CD-ROM reads by the specified factor. May improve loading speeds in some games, and break others."),
    "CDROM", "ReadSpeedup", 1, cdrom_read_speeds.data(), cdrom_read_speeds.size(), true, 1);
  DrawIntListSetting(
    bsi, FSUI_ICONSTR(ICON_FA_SEARCH, "Seek Speedup"),
    FSUI_CSTR(
      "Speeds up CD-ROM seeks by the specified factor. May improve loading speeds in some games, and break others."),
    "CDROM", "SeekSpeedup", 1, cdrom_seek_speeds.data(), cdrom_seek_speeds.size(), true);

  DrawIntRangeSetting(
    bsi, FSUI_ICONSTR(ICON_FA_FAST_FORWARD, "Readahead Sectors"),
    FSUI_CSTR("Reduces hitches in emulation by reading/decompressing CD data asynchronously on a worker thread."),
    "CDROM", "ReadaheadSectors", Settings::DEFAULT_CDROM_READAHEAD_SECTORS, 0, 32, FSUI_CSTR("%d sectors"));

  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_DOWNLOAD, "Preload Images to RAM"),
    FSUI_CSTR("Loads the game image into RAM. Useful for network paths that may become unreliable during gameplay."),
    "CDROM", "LoadImageToRAM", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_VEST_PATCHES, "Apply Image Patches"),
    FSUI_CSTR("Automatically applies patches to disc images when they are present, currently only PPF is supported."),
    "CDROM", "LoadImagePatches", false);

  EndMenuButtons();
}

void FullscreenUI::DrawEmulationSettingsPage()
{
  static constexpr const std::array emulation_speed_values = {
    0.0f,  0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 1.25f, 1.5f,
    1.75f, 2.0f, 2.5f, 3.0f, 3.5f, 4.0f, 4.5f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f,  10.0f,
  };
  static constexpr const std::array emulation_speed_titles = {
    FSUI_NSTR("Unlimited"),
    "10% [6 FPS (NTSC) / 5 FPS (PAL)]",
    FSUI_NSTR("20% [12 FPS (NTSC) / 10 FPS (PAL)]"),
    FSUI_NSTR("30% [18 FPS (NTSC) / 15 FPS (PAL)]"),
    FSUI_NSTR("40% [24 FPS (NTSC) / 20 FPS (PAL)]"),
    FSUI_NSTR("50% [30 FPS (NTSC) / 25 FPS (PAL)]"),
    FSUI_NSTR("60% [36 FPS (NTSC) / 30 FPS (PAL)]"),
    FSUI_NSTR("70% [42 FPS (NTSC) / 35 FPS (PAL)]"),
    FSUI_NSTR("80% [48 FPS (NTSC) / 40 FPS (PAL)]"),
    FSUI_NSTR("90% [54 FPS (NTSC) / 45 FPS (PAL)]"),
    FSUI_NSTR("100% [60 FPS (NTSC) / 50 FPS (PAL)]"),
    FSUI_NSTR("125% [75 FPS (NTSC) / 62 FPS (PAL)]"),
    FSUI_NSTR("150% [90 FPS (NTSC) / 75 FPS (PAL)]"),
    FSUI_NSTR("175% [105 FPS (NTSC) / 87 FPS (PAL)]"),
    FSUI_NSTR("200% [120 FPS (NTSC) / 100 FPS (PAL)]"),
    FSUI_NSTR("250% [150 FPS (NTSC) / 125 FPS (PAL)]"),
    FSUI_NSTR("300% [180 FPS (NTSC) / 150 FPS (PAL)]"),
    FSUI_NSTR("350% [210 FPS (NTSC) / 175 FPS (PAL)]"),
    FSUI_NSTR("400% [240 FPS (NTSC) / 200 FPS (PAL)]"),
    FSUI_NSTR("450% [270 FPS (NTSC) / 225 FPS (PAL)]"),
    FSUI_NSTR("500% [300 FPS (NTSC) / 250 FPS (PAL)]"),
    FSUI_NSTR("600% [360 FPS (NTSC) / 300 FPS (PAL)]"),
    FSUI_NSTR("700% [420 FPS (NTSC) / 350 FPS (PAL)]"),
    FSUI_NSTR("800% [480 FPS (NTSC) / 400 FPS (PAL)]"),
    FSUI_NSTR("900% [540 FPS (NTSC) / 450 FPS (PAL)]"),
    FSUI_NSTR("1000% [600 FPS (NTSC) / 500 FPS (PAL)]"),
  };

  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Speed Control"));
  DrawFloatListSetting(
    bsi, FSUI_ICONSTR(ICON_FA_STOPWATCH, "Emulation Speed"),
    FSUI_CSTR("Sets the target emulation speed. It is not guaranteed that this speed will be reached on all systems."),
    "Main", "EmulationSpeed", 1.0f, emulation_speed_titles.data(), emulation_speed_values.data(),
    emulation_speed_titles.size(), true);
  DrawFloatListSetting(
    bsi, FSUI_ICONSTR(ICON_FA_BOLT, "Fast Forward Speed"),
    FSUI_CSTR("Sets the fast forward speed. It is not guaranteed that this speed will be reached on all systems."),
    "Main", "FastForwardSpeed", 0.0f, emulation_speed_titles.data(), emulation_speed_values.data(),
    emulation_speed_titles.size(), true);
  DrawFloatListSetting(
    bsi, FSUI_ICONSTR(ICON_FA_BOLT, "Turbo Speed"),
    FSUI_CSTR("Sets the turbo speed. It is not guaranteed that this speed will be reached on all systems."), "Main",
    "TurboSpeed", 2.0f, emulation_speed_titles.data(), emulation_speed_values.data(), emulation_speed_titles.size(),
    true);

  MenuHeading(FSUI_CSTR("Latency Control"));
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_TV, "Vertical Sync (VSync)"),
                    FSUI_CSTR("Synchronizes presentation of the console's frames to the host. GSync/FreeSync users "
                              "should enable Optimal Frame Pacing instead."),
                    "Display", "VSync", false);

  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_LIGHTBULB, "Sync To Host Refresh Rate"),
    FSUI_CSTR("Adjusts the emulation speed so the console's refresh rate matches the host when VSync is enabled."),
    "Main", "SyncToHostRefreshRate", false);

  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_TACHOMETER_ALT, "Optimal Frame Pacing"),
    FSUI_CSTR("Ensures every frame generated is displayed for optimal pacing. Enable for variable refresh displays, "
              "such as GSync/FreeSync. Disable if you are having speed or sound issues."),
    "Display", "OptimalFramePacing", false);

  const bool optimal_frame_pacing_active = GetEffectiveBoolSetting(bsi, "Display", "OptimalFramePacing", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_STOPWATCH_20, "Reduce Input Latency"),
    FSUI_CSTR("Reduces input latency by delaying the start of frame until closer to the presentation time."), "Display",
    "PreFrameSleep", false, optimal_frame_pacing_active);
  const bool pre_frame_sleep_active =
    (optimal_frame_pacing_active && GetEffectiveBoolSetting(bsi, "Display", "PreFrameSleep", false));
  DrawFloatRangeSetting(
    bsi, FSUI_ICONSTR(ICON_FA_BATTERY_FULL, "Frame Time Buffer"),
    FSUI_CSTR("Specifies the amount of buffer time added, which reduces the additional sleep time introduced."),
    "Display", "PreFrameSleepBuffer", Settings::DEFAULT_DISPLAY_PRE_FRAME_SLEEP_BUFFER, 0.0f, 20.0f, "%.1f", 1.0f,
    pre_frame_sleep_active);

  MenuHeading(FSUI_CSTR("Runahead/Rewind"));

  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_BACKWARD, "Enable Rewinding"),
                    FSUI_CSTR("Saves state periodically so you can rewind any mistakes while playing."), "Main",
                    "RewindEnable", false);
  DrawFloatRangeSetting(
    bsi, FSUI_ICONSTR(ICON_FA_SAVE, "Rewind Save Frequency"),
    FSUI_CSTR("How often a rewind state will be created. Higher frequencies have greater system requirements."), "Main",
    "RewindFrequency", 10.0f, 0.0f, 3600.0f, FSUI_CSTR("%.2f Seconds"));
  DrawIntRangeSetting(
    bsi, FSUI_ICONSTR(ICON_FA_GLASS_WHISKEY, "Rewind Save Slots"),
    FSUI_CSTR("How many saves will be kept for rewinding. Higher values have greater memory requirements."), "Main",
    "RewindSaveSlots", 10, 1, 10000, FSUI_CSTR("%d Frames"));

  const s32 runahead_frames = GetEffectiveIntSetting(bsi, "Main", "RunaheadFrameCount", 0);
  const bool runahead_enabled = (runahead_frames > 0);
  const bool rewind_enabled = GetEffectiveBoolSetting(bsi, "Main", "RewindEnable", false);

  static constexpr const std::array runahead_options = {
    FSUI_NSTR("Disabled"), FSUI_NSTR("1 Frame"),  FSUI_NSTR("2 Frames"), FSUI_NSTR("3 Frames"),
    FSUI_NSTR("4 Frames"), FSUI_NSTR("5 Frames"), FSUI_NSTR("6 Frames"), FSUI_NSTR("7 Frames"),
    FSUI_NSTR("8 Frames"), FSUI_NSTR("9 Frames"), FSUI_NSTR("10 Frames")};

  DrawIntListSetting(
    bsi, FSUI_ICONSTR(ICON_FA_RUNNING, "Runahead"),
    FSUI_CSTR(
      "Simulates the system ahead of time and rolls back/replays to reduce input lag. Very high system requirements."),
    "Main", "RunaheadFrameCount", 0, runahead_options.data(), runahead_options.size(), true);

  TinyString rewind_summary;
  if (runahead_enabled)
  {
    rewind_summary = FSUI_VSTR("Rewind is disabled because runahead is enabled. Runahead will significantly increase "
                               "system requirements.");
  }
  else if (rewind_enabled)
  {
    const u32 resolution_scale = GetEffectiveUIntSetting(bsi, "GPU", "ResolutionScale", 1);
    const float rewind_frequency = GetEffectiveFloatSetting(bsi, "Main", "RewindFrequency", 10.0f);
    const s32 rewind_save_slots = GetEffectiveIntSetting(bsi, "Main", "RewindSaveSlots", 10);
    const float duration =
      ((rewind_frequency <= std::numeric_limits<float>::epsilon()) ? (1.0f / 60.0f) : rewind_frequency) *
      static_cast<float>(rewind_save_slots);

    u64 ram_usage, vram_usage;
    System::CalculateRewindMemoryUsage(rewind_save_slots, resolution_scale, &ram_usage, &vram_usage);
    rewind_summary.format(
      FSUI_FSTR("Rewind for {0} frames, lasting {1:.2f} seconds will require up to {2} MB of RAM and {3} MB of VRAM."),
      rewind_save_slots, duration, ram_usage / 1048576, vram_usage / 1048576);
  }
  else
  {
    rewind_summary = FSUI_VSTR("Rewind is not enabled. Please note that enabling rewind may significantly increase "
                               "system requirements.");
  }

  ActiveButton(rewind_summary, false, false, ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font);

  EndMenuButtons();
}

void FullscreenUI::CopyGlobalControllerSettingsToGame()
{
  SettingsInterface* dsi = GetEditingSettingsInterface(true);
  SettingsInterface* ssi = GetEditingSettingsInterface(false);

  InputManager::CopyConfiguration(dsi, *ssi, true, true, false);
  SetSettingsChanged(dsi);

  ShowToast(std::string(), FSUI_STR("Per-game controller configuration initialized with global settings."));
}

void FullscreenUI::DoLoadInputProfile()
{
  std::vector<std::string> profiles = InputManager::GetInputProfileNames();
  if (profiles.empty())
  {
    ShowToast(std::string(), FSUI_STR("No input profiles available."));
    return;
  }

  ImGuiFullscreen::ChoiceDialogOptions coptions;
  coptions.reserve(profiles.size());
  for (std::string& name : profiles)
    coptions.emplace_back(std::move(name), false);
  OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Load Profile"), false, std::move(coptions),
                   [](s32 index, const std::string& title, bool checked) {
                     if (index < 0)
                       return;

                     INISettingsInterface ssi(System::GetInputProfilePath(title));
                     if (!ssi.Load())
                     {
                       ShowToast(std::string(), fmt::format(FSUI_FSTR("Failed to load '{}'."), title));
                       CloseChoiceDialog();
                       return;
                     }

                     auto lock = Host::GetSettingsLock();
                     SettingsInterface* dsi = GetEditingSettingsInterface();
                     InputManager::CopyConfiguration(dsi, ssi, true, true, IsEditingGameSettings(dsi));
                     SetSettingsChanged(dsi);
                     ShowToast(std::string(), fmt::format(FSUI_FSTR("Input profile '{}' loaded."), title));
                     CloseChoiceDialog();
                   });
}

void FullscreenUI::DoSaveInputProfile(const std::string& name)
{
  INISettingsInterface dsi(System::GetInputProfilePath(name));

  auto lock = Host::GetSettingsLock();
  SettingsInterface* ssi = GetEditingSettingsInterface();
  InputManager::CopyConfiguration(&dsi, *ssi, true, true, IsEditingGameSettings(ssi));
  if (dsi.Save())
    ShowToast(std::string(), fmt::format(FSUI_FSTR("Input profile '{}' saved."), name));
  else
    ShowToast(std::string(), fmt::format(FSUI_FSTR("Failed to save input profile '{}'."), name));
}

void FullscreenUI::DoSaveNewInputProfile()
{
  OpenInputStringDialog(FSUI_ICONSTR(ICON_FA_SAVE, "Save Profile"),
                        FSUI_STR("Enter the name of the input profile you wish to create."), std::string(),
                        FSUI_ICONSTR(ICON_FA_FOLDER_PLUS, "Create"), [](std::string title) {
                          if (!title.empty())
                            DoSaveInputProfile(title);
                        });
}

void FullscreenUI::DoSaveInputProfile()
{
  std::vector<std::string> profiles = InputManager::GetInputProfileNames();
  if (profiles.empty())
  {
    DoSaveNewInputProfile();
    return;
  }

  ImGuiFullscreen::ChoiceDialogOptions coptions;
  coptions.reserve(profiles.size() + 1);
  coptions.emplace_back(FSUI_STR("Create New..."), false);
  for (std::string& name : profiles)
    coptions.emplace_back(std::move(name), false);
  OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_SAVE, "Save Profile"), false, std::move(coptions),
                   [](s32 index, const std::string& title, bool checked) {
                     if (index < 0)
                       return;

                     if (index > 0)
                     {
                       DoSaveInputProfile(title);
                       CloseChoiceDialog();
                     }
                     else
                     {
                       CloseChoiceDialog();
                       DoSaveNewInputProfile();
                     }
                   });
}

void FullscreenUI::ResetControllerSettings()
{
  SettingsInterface* dsi = GetEditingSettingsInterface();

  Settings::SetDefaultControllerConfig(*dsi);
  ShowToast(std::string(), FSUI_STR("Controller settings reset to default."));
}

void FullscreenUI::DrawControllerSettingsPage()
{
  BeginMenuButtons();

  SettingsInterface* bsi = GetEditingSettingsInterface();
  const bool game_settings = IsEditingGameSettings(bsi);


#ifdef __SWITCH__
  using Layout=SwitchInputPolicy::Layout;
  static unsigned edit_player=0;
  static Layout edit_layout=Layout::Full;
  static bool show_advanced=false;
  const auto* game=s_game_settings_entry ? GameDatabase::GetEntryForSerial(s_game_settings_entry->serial) :
                      (game_settings ? System::GetGameDatabaseEntry() : nullptr);
  const unsigned max_players=game?std::clamp<unsigned>(game->max_players,1,8):8;
  const std::string_view preset_serial=game?std::string_view(game->serial):std::string_view{};
  const auto preset=SwitchInputPolicy::GamePreset(preset_serial);
  edit_player=std::min(edit_player,max_players-1);
  const std::string profile=SwitchInputSource::ProfileSection(edit_player,edit_layout);
  MenuHeading("Native Switch controllers");
  if(MenuButton(ICON_FA_GAMEPAD " Connect Controllers", "Open Change Grip / Order on the Switch."))
    Host::RunOnCPUThread([](){SwitchInputSource::ConnectControllers(true);});
  DrawToggleSetting(bsi,"Automatic player ports and multitap",
    "Use the identified game's player limit. Keeps controller type choices and saved mappings.",
    "SwitchInput","AutoPlayers",true);
  DrawToggleSetting(bsi, "Pause on controller disconnect", "Pause when the first player disconnects during a game.",
                    "SwitchInput", "PauseOnDisconnect", true);
  if(MenuButtonWithValue("Player order", "Preferences follow this player slot when controllers are replaced.",
       fmt::format("Player {}",edit_player+1).c_str())) {
    ImGuiFullscreen::ChoiceDialogOptions options;
    for(unsigned i=0;i<max_players;i++) options.emplace_back(fmt::format("Player {}",i+1),i==edit_player);
    OpenChoiceDialog("Choose player",false,std::move(options),[](s32 i,const std::string&,bool){
      if(i>=0) edit_player=i;
      CloseChoiceDialog();
    });
  }
  if(MenuButtonWithValue("Controller layout", "Full controllers, left Joy-Con and right Joy-Con keep separate preferences.",
      SwitchInputPolicy::LayoutName(edit_layout))) {
    OpenChoiceDialog("Choose layout",false,{{"Paired Joy-Cons / full controller",edit_layout==Layout::Full},
      {"Left Joy-Con, sideways",edit_layout==Layout::Left},{"Right Joy-Con, sideways",edit_layout==Layout::Right}},
      [](s32 i,const std::string&,bool){if(i>=0) edit_layout=static_cast<Layout>(i);CloseChoiceDialog();});
  }
  const std::string type_section=fmt::format("SwitchPlayer{}",edit_player+1);
  if(MenuButtonWithValue("PlayStation controller type", "Automatic preserves the existing game/controller compatibility setting.",
      bsi->GetStringValue(type_section.c_str(),"Type","Automatic").c_str())) {
    OpenChoiceDialog("PlayStation controller type",false,{{"Automatic / existing setting",false},
      {"Digital Controller",false},{"Analog Controller (DualShock)",false},{"Disconnected",false}},
      [game_settings,type_section](s32 i,const std::string&,bool){
        if(i>=0) {auto lock=Host::GetSettingsLock();auto* si=GetEditingSettingsInterface(game_settings);
          if(i==0) si->DeleteValue(type_section.c_str(),"Type");
          else si->SetStringValue(type_section.c_str(),"Type",i==1?"DigitalController":i==2?"AnalogController":"None");
          SetSettingsChanged(si);
        } CloseChoiceDialog();
      });
  }
  if (edit_layout == Layout::Left) {
    ActiveButton(SwitchInputPolicy::PresetName(preset),false,false);
    ActiveButton(preset==SwitchInputPolicy::Preset::TimeBusters?
      "SL/SR = L2/R2; corner shoulders = L1/R1. One stick cannot control both characters at once.":
      "SL/SR = L1/R1; L/ZL = L2/R2. Face buttons match physical positions.",false,false);
    ActiveButton("The sideways stick drives the left analog stick and D-pad. Right analog stick is unavailable.",false,false);
    ActiveButton("L3 = Select, Minus = Start. Press Minus + L3 for Quick Menu.",false,false);
  } else if (edit_layout == Layout::Right) {
    ActiveButton(SwitchInputPolicy::PresetName(preset),false,false);
    ActiveButton(preset==SwitchInputPolicy::Preset::TimeBusters?
      "SL/SR = L2/R2; corner shoulders = L1/R1. One stick cannot control both characters at once.":
      "SL/SR = L1/R1; R/ZR = L2/R2. Face buttons match physical positions.",false,false);
    ActiveButton("The sideways stick drives the left analog stick and D-pad. Right analog stick is unavailable.",false,false);
    ActiveButton("R3 = Select, Plus = Start. Press Plus + R3 for Quick Menu.",false,false);
  }
  else
    ActiveButton("Face positions match PS1. Press L3 + R3 for Quick Menu.",false,false);
  const auto* info=Controller::GetControllerInfo(ControllerType::AnalogController);
  if(MenuButton("Reset this layout to automatic defaults", "Only this player's selected layout is reset. Other settings are kept.")) {
    for(const auto& binding:info->bindings)
      bsi->SetStringValue(profile.c_str(),binding.name,
        SwitchInputSource::DefaultBinding(binding.generic_mapping,edit_player,edit_layout,preset_serial).c_str());
    SetSettingsChanged(bsi);
  }
  if(game_settings&&MenuButton("Reset game mapping overrides", "Remove this game's Switch mappings for every player; inherit global preferences.")) {
    for(unsigned player=0;player<8;player++) for(auto layout:{Layout::Full,Layout::Left,Layout::Right})
      bsi->ClearSection(SwitchInputSource::ProfileSection(player,layout).c_str());
    // Disable legacy per-game bindings without deleting the old configuration.
    bsi->SetBoolValue("ControllerPorts","UseGameSettingsForController",false);
    bsi->SetBoolValue("Pad","UseGameSettingsForController",false);
    SetSettingsChanged(bsi);
  }
  MenuHeading(game_settings?"This game's mappings (otherwise inherit global)":"Global mappings (otherwise automatic)");
  // Values describe physical positions after native orientation normalization.
  // No connection/device identifier is persisted; all bindings use player order.
  static constexpr const char* keys[]={"B","A","Y","X","L","R","ZL","ZR","Plus","Minus",
    "DPadUp","DPadRight","DPadDown","DPadLeft","-LeftX","+LeftX","-LeftY","+LeftY",
    "LStick","RStick","-RightX","+RightX","-RightY","+RightY"};
  static constexpr const char* labels[]={"Bottom face","Right face","Left face","Top face",
    "L / SL","R / SR","ZL / upper corner shoulder","ZR / lower corner shoulder",
    "Start (+/-)","Select (Minus / single stick click)",
    "D-pad / single stick up","D-pad / single stick right","D-pad / single stick down","D-pad / single stick left",
    "Left stick left","Left stick right","Left stick up","Left stick down",
    "Left stick click (full controller)","Right stick click (full controller)",
    "Right stick left","Right stick right","Right stick up","Right stick down"};
  for(const auto& binding:info->bindings) {
    const std::string key=binding.name;
    const std::string current=bsi->GetStringValue(profile.c_str(),key.c_str(),"Inherit");
    if(MenuButtonWithValue(fmt::format("{}##{}",Host::TranslateToCString(info->name,binding.display_name),profile).c_str(),
         nullptr,current.empty()?"Unbound":current.c_str(),true,LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY)) {
      ImGuiFullscreen::ChoiceDialogOptions options={{"Inherit global / automatic",false},{"Unbound",false}};
      const unsigned count=edit_layout==Layout::Full?std::size(keys):18;
      for(unsigned i=0;i<count;i++) options.emplace_back(labels[i],false);
      OpenChoiceDialog("Assign a physical control",false,std::move(options),
        [game_settings,profile,key,player=edit_player](s32 i,const std::string&,bool){
          if(i>=0) { auto lock=Host::GetSettingsLock();auto* si=GetEditingSettingsInterface(game_settings);
            if(i==0) si->DeleteValue(profile.c_str(),key.c_str());
            else si->SetStringValue(profile.c_str(),key.c_str(),i==1?"":fmt::format("P{}/{}",player,keys[i-2]).c_str());
            SetSettingsChanged(si);
          } CloseChoiceDialog();
        });
    }
  }
  if(MenuButton(show_advanced?"Hide advanced controller settings":"Advanced controller settings",
      "Existing controller profiles, analog options, macros and manual multitap configuration."))
    show_advanced=!show_advanced;
  if(!show_advanced) { EndMenuButtons(); return; }
#endif

  MenuHeading(FSUI_CSTR("Configuration"));

  if (IsEditingGameSettings(bsi))
  {
    if (DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_COG, "Per-Game Configuration"),
                          FSUI_CSTR("Uses game-specific settings for controllers for this game."), "ControllerPorts",
                          "UseGameSettingsForController", false, IsEditingGameSettings(bsi), false))
    {
      // did we just enable per-game for the first time?
      if (bsi->GetBoolValue("ControllerPorts", "UseGameSettingsForController", false) &&
          !bsi->GetBoolValue("Pad", "GameSettingsInitialized", false))
      {
        bsi->SetBoolValue("Pad", "GameSettingsInitialized", true);
        CopyGlobalControllerSettingsToGame();
      }
    }
  }

  if (IsEditingGameSettings(bsi) && !bsi->GetBoolValue("ControllerPorts", "UseGameSettingsForController", false))
  {
    // nothing to edit..
    EndMenuButtons();
    return;
  }

  if (IsEditingGameSettings(bsi))
  {
    if (MenuButton(FSUI_ICONSTR(ICON_FA_COPY, "Copy Global Settings"),
                   FSUI_CSTR("Copies the global controller configuration to this game.")))
      CopyGlobalControllerSettingsToGame();
  }
  else
  {
    if (MenuButton(FSUI_ICONSTR(ICON_FA_DUMPSTER_FIRE, "Reset Settings"),
                   FSUI_CSTR("Resets all configuration to defaults (including bindings).")))
    {
      ResetControllerSettings();
    }
  }

  if (MenuButton(FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Load Profile"),
                 FSUI_CSTR("Replaces these settings with a previously saved input profile.")))
  {
    DoLoadInputProfile();
  }
  if (MenuButton(FSUI_ICONSTR(ICON_FA_SAVE, "Save Profile"),
                 FSUI_CSTR("Stores the current settings to an input profile.")))
  {
    DoSaveInputProfile();
  }

  MenuHeading(FSUI_CSTR("Input Sources"));

#ifdef ENABLE_SDL2
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_COG, "Enable SDL Input Source"),
                    FSUI_CSTR("The SDL input source supports most controllers."), "InputSources", "SDL", true, true,
                    false);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_WIFI, "SDL DualShock 4 / DualSense Enhanced Mode"),
                    FSUI_CSTR("Provides vibration and LED control support over Bluetooth."), "InputSources",
                    "SDLControllerEnhancedMode", false, bsi->GetBoolValue("InputSources", "SDL", true), false);
#endif
#ifdef _WIN32
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_COG, "Enable XInput Input Source"),
                    FSUI_CSTR("The XInput source provides support for XBox 360/XBox One/XBox Series controllers."),
                    "InputSources", "XInput", false);
#endif

  MenuHeading(FSUI_CSTR("Multitap"));
  DrawEnumSetting(bsi, FSUI_ICONSTR(ICON_FA_PLUS_SQUARE, "Multitap Mode"),
                  FSUI_CSTR("Enables an additional three controller slots on each port. Not supported in all games."),
                  "ControllerPorts", "MultitapMode", Settings::DEFAULT_MULTITAP_MODE, &Settings::ParseMultitapModeName,
                  &Settings::GetMultitapModeName, &Settings::GetMultitapModeDisplayName, MultitapMode::Count);

  // load mtap settings
  MultitapMode mtap_mode = g_settings.multitap_mode;
  if (IsEditingGameSettings(bsi))
  {
    mtap_mode = Settings::ParseMultitapModeName(bsi->GetTinyStringValue("ControllerPorts", "MultitapMode", "").c_str())
                  .value_or(g_settings.multitap_mode);
  }
  const std::array<bool, 2> mtap_enabled = {
    {(mtap_mode == MultitapMode::Port1Only || mtap_mode == MultitapMode::BothPorts),
     (mtap_mode == MultitapMode::Port2Only || mtap_mode == MultitapMode::BothPorts)}};

  // we reorder things a little to make it look less silly for mtap
  static constexpr const std::array<char, 4> mtap_slot_names = {{'A', 'B', 'C', 'D'}};
  static constexpr const std::array<u32, NUM_CONTROLLER_AND_CARD_PORTS> mtap_port_order = {{0, 2, 3, 4, 1, 5, 6, 7}};

  // create the ports
  for (u32 global_slot : mtap_port_order)
  {
    const auto [mtap_port, mtap_slot] = Controller::ConvertPadToPortAndSlot(global_slot);
    const bool is_mtap_port = Controller::PortAndSlotIsMultitap(mtap_port, mtap_slot);
    if (is_mtap_port && !mtap_enabled[mtap_port])
      continue;

    if (mtap_enabled[mtap_port])
    {
      MenuHeading(TinyString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_PLUG, "Controller Port {}{}")),
                                          mtap_port + 1, mtap_slot_names[mtap_slot]));
    }
    else
    {
      MenuHeading(
        TinyString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_PLUG, "Controller Port {}")), mtap_port + 1));
    }

    const TinyString section = TinyString::from_format("Pad{}", global_slot + 1);
    const TinyString type =
      bsi->GetTinyStringValue(section.c_str(), "Type", Controller::GetDefaultPadType(global_slot));
    const Controller::ControllerInfo* ci = Controller::GetControllerInfo(type);
    if (MenuButton(TinyString::from_format("{}##type{}", FSUI_ICONSTR(ICON_FA_GAMEPAD, "Controller Type"), global_slot),
                   ci ? Host::TranslateToCString("ControllerType", ci->display_name) : FSUI_CSTR("Unknown")))
    {
      std::vector<std::pair<std::string, std::string>> raw_options(Controller::GetControllerTypeNames());
      ImGuiFullscreen::ChoiceDialogOptions options;
      options.reserve(raw_options.size());
      for (auto& it : raw_options)
      {
        options.emplace_back(std::move(it.second), type == it.first);
      }
      OpenChoiceDialog(TinyString::from_format(FSUI_FSTR("Port {} Controller Type"), global_slot + 1), false,
                       std::move(options),
                       [game_settings, section,
                        raw_options = std::move(raw_options)](s32 index, const std::string& title, bool checked) {
                         if (index < 0)
                           return;

                         auto lock = Host::GetSettingsLock();
                         SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
                         bsi->SetStringValue(section.c_str(), "Type", raw_options[index].first.c_str());
                         SetSettingsChanged(bsi);
                         CloseChoiceDialog();
                       });
    }

    if (!ci || ci->bindings.empty())
      continue;

    if (MenuButton(FSUI_ICONSTR(ICON_FA_MAGIC, "Automatic Mapping"),
                   FSUI_CSTR("Attempts to map the selected port to a chosen controller.")))
    {
      StartAutomaticBinding(global_slot);
    }

    for (const Controller::ControllerBindingInfo& bi : ci->bindings)
    {
      DrawInputBindingButton(bsi, bi.type, section.c_str(), bi.name,
                             Host::TranslateToCString(ci->name, bi.display_name), bi.icon_name, true);
    }

    if (mtap_enabled[mtap_port])
    {
      MenuHeading(SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_MICROCHIP, "Controller Port {}{} Macros")),
                                           mtap_port + 1, mtap_slot_names[mtap_slot]));
    }
    else
    {
      MenuHeading(SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_MICROCHIP, "Controller Port {} Macros")),
                                           mtap_port + 1));
    }

    for (u32 macro_index = 0; macro_index < InputManager::NUM_MACRO_BUTTONS_PER_CONTROLLER; macro_index++)
    {
      DrawInputBindingButton(bsi, InputBindingInfo::Type::Macro, section.c_str(),
                             TinyString::from_format("Macro{}", macro_index + 1),
                             TinyString::from_format(FSUI_FSTR("Macro {} Trigger"), macro_index + 1), nullptr);

      SmallString binds_string =
        bsi->GetSmallStringValue(section.c_str(), fmt::format("Macro{}Binds", macro_index + 1).c_str());
      TinyString pretty_binds_string;
      if (!binds_string.empty())
      {
        for (const std::string_view& bind : StringUtil::SplitString(binds_string, '&', true))
        {
          const char* dispname = nullptr;
          for (const Controller::ControllerBindingInfo& bi : ci->bindings)
          {
            if (bind == bi.name)
            {
              dispname = bi.icon_name ? bi.icon_name : Host::TranslateToCString(ci->name, bi.display_name);
              break;
            }
          }
          pretty_binds_string.append_format("{}{}", pretty_binds_string.empty() ? "" : " ", dispname);
        }
      }
      if (MenuButtonWithValue(
            TinyString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_KEYBOARD, "Macro {} Buttons")), macro_index + 1),
            nullptr, pretty_binds_string.empty() ? FSUI_CSTR("-") : pretty_binds_string.c_str(), true,
            LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
      {
        std::vector<std::string_view> buttons_split(StringUtil::SplitString(binds_string, '&', true));
        ImGuiFullscreen::ChoiceDialogOptions options;
        for (const Controller::ControllerBindingInfo& bi : ci->bindings)
        {
          if (bi.type != InputBindingInfo::Type::Button && bi.type != InputBindingInfo::Type::Axis &&
              bi.type != InputBindingInfo::Type::HalfAxis)
          {
            continue;
          }
          options.emplace_back(Host::TranslateToString(ci->name, bi.display_name),
                               std::any_of(buttons_split.begin(), buttons_split.end(),
                                           [bi](const std::string_view& it) { return (it == bi.name); }));
        }

        OpenChoiceDialog(
          TinyString::from_format(FSUI_FSTR("Select Macro {} Binds"), macro_index + 1), true, std::move(options),
          [game_settings, section, macro_index, ci](s32 index, const std::string& title, bool checked) {
            // convert display name back to bind name
            std::string_view to_modify;
            for (const Controller::ControllerBindingInfo& bi : ci->bindings)
            {
              if (title == Host::TranslateToStringView(ci->name, bi.display_name))
              {
                to_modify = bi.name;
                break;
              }
            }
            if (to_modify.empty())
            {
              // wtf?
              return;
            }

            auto lock = Host::GetSettingsLock();
            SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
            const TinyString key = TinyString::from_format("Macro{}Binds", macro_index + 1);

            std::string binds_string = bsi->GetStringValue(section.c_str(), key.c_str());
            std::vector<std::string_view> buttons_split(StringUtil::SplitString(binds_string, '&', true));
            auto it = std::find(buttons_split.begin(), buttons_split.end(), to_modify);
            if (checked)
            {
              if (it == buttons_split.end())
                buttons_split.push_back(to_modify);
            }
            else
            {
              if (it != buttons_split.end())
                buttons_split.erase(it);
            }

            binds_string = StringUtil::JoinString(buttons_split.begin(), buttons_split.end(), " & ");
            if (binds_string.empty())
              bsi->DeleteValue(section.c_str(), key.c_str());
            else
              bsi->SetStringValue(section.c_str(), key.c_str(), binds_string.c_str());
          });
      }

      const TinyString freq_key = TinyString::from_format("Macro{}Frequency", macro_index + 1);
      const SmallString freq_title =
        SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_LIGHTBULB, "Macro {} Frequency")), macro_index + 1);
      s32 frequency = bsi->GetIntValue(section.c_str(), freq_key.c_str(), 0);
      SmallString freq_summary;
      if (frequency == 0)
        freq_summary = FSUI_VSTR("Disabled");
      else
        freq_summary.format(FSUI_FSTR("{} Frames"), frequency);
#ifdef __SWITCH__
      if (RangeButton(freq_title, nullptr, &frequency, 0, 60, 1, FSUI_CSTR("Toggle every %d frames")))
      {
        if (frequency == 0)
          bsi->DeleteValue(section.c_str(), freq_key.c_str());
        else
          bsi->SetIntValue(section.c_str(), freq_key.c_str(), frequency);
      }
#else
      if (MenuButtonWithValue(freq_title, nullptr, freq_summary, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
        ImGui::OpenPopup(freq_title);

      ImGui::SetNextWindowSize(LayoutScale(500.0f, 180.0f));

      ImGui::PushFont(g_large_font);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                                  ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

      if (ImGui::BeginPopupModal(freq_title, nullptr,
                                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
      {
        ImGui::SetNextItemWidth(LayoutScale(450.0f));
        if (ImGui::SliderInt("##value", &frequency, 0, 60, FSUI_CSTR("Toggle every %d frames"),
                             ImGuiSliderFlags_NoInput))
        {
          if (frequency == 0)
            bsi->DeleteValue(section.c_str(), freq_key.c_str());
          else
            bsi->SetIntValue(section.c_str(), freq_key.c_str(), frequency);
        }

        BeginMenuButtons();
        if (MenuButton(FSUI_CSTR("OK"), nullptr, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
          ImGui::CloseCurrentPopup();
        EndMenuButtons();

        ImGui::EndPopup();
      }

      ImGui::PopStyleVar(3);
      ImGui::PopFont();
#endif
    }

    if (!ci->settings.empty())
    {
      if (mtap_enabled[mtap_port])
      {
        MenuHeading(
          SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_SLIDERS_H, "Controller Port {}{} Settings")),
                                   mtap_port + 1, mtap_slot_names[mtap_slot]));
      }
      else
      {
        MenuHeading(SmallString::from_format(
          fmt::runtime(FSUI_ICONSTR(ICON_FA_SLIDERS_H, "Controller Port {} Settings")), mtap_port + 1));
      }

      for (const SettingInfo& si : ci->settings)
      {
        TinyString title;
        title.format(ICON_FA_COG "{}", Host::TranslateToStringView(ci->name, si.display_name));
        const char* description = Host::TranslateToCString(ci->name, si.description);
        switch (si.type)
        {
          case SettingInfo::Type::Boolean:
            DrawToggleSetting(bsi, title, description, section.c_str(), si.name, si.BooleanDefaultValue(), true, false);
            break;
          case SettingInfo::Type::Integer:
            DrawIntRangeSetting(bsi, title, description, section.c_str(), si.name, si.IntegerDefaultValue(),
                                si.IntegerMinValue(), si.IntegerMaxValue(), si.format, true);
            break;
          case SettingInfo::Type::IntegerList:
            DrawIntListSetting(bsi, title, description, section.c_str(), si.name, si.IntegerDefaultValue(), si.options,
                               0, true, si.IntegerMinValue(), true, LAYOUT_MENU_BUTTON_HEIGHT, g_large_font,
                               g_medium_font, ci->name);
            break;
          case SettingInfo::Type::Float:
            DrawFloatSpinBoxSetting(bsi, title, description, section.c_str(), si.name, si.FloatDefaultValue(),
                                    si.FloatMinValue(), si.FloatMaxValue(), si.FloatStepValue(), si.multiplier,
                                    si.format, true);
            break;
          default:
            break;
        }
      }
    }
  }

  EndMenuButtons();
}

void FullscreenUI::DrawHotkeySettingsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  const HotkeyInfo* last_category = nullptr;
  for (const HotkeyInfo* hotkey : s_hotkey_list_cache)
  {
    if (!last_category || std::strcmp(hotkey->category, last_category->category) != 0)
    {
      MenuHeading(Host::TranslateToCString("Hotkeys", hotkey->category));
      last_category = hotkey;
    }

    DrawInputBindingButton(bsi, InputBindingInfo::Type::Button, "Hotkeys", hotkey->name,
                           Host::TranslateToCString("Hotkeys", hotkey->display_name), nullptr, false);
  }

  EndMenuButtons();
}

#ifdef __SWITCH__
#include "fullscreen_ui_cards.inl"
#endif
void FullscreenUI::DrawMemoryCardSettingsPage()
{
  static constexpr const std::array type_keys = {"Card1Type", "Card2Type"};
  static constexpr const std::array path_keys = {"Card1Path", "Card2Path"};

  SettingsInterface* bsi = GetEditingSettingsInterface();
  const bool game_settings = IsEditingGameSettings(bsi);

  BeginMenuButtons();

#ifdef __SWITCH__
  if(DrawNXCardManager()) {EndMenuButtons();return;}
#endif
  MenuHeading(FSUI_CSTR("Settings and Operations"));
  DrawFolderSetting(bsi, FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Memory Card Directory"), "MemoryCards", "Directory",
                    EmuFolders::MemoryCards);

  if (!game_settings && MenuButton(FSUI_ICONSTR(ICON_FA_MAGIC, "Reset Memory Card Directory"),
                                   FSUI_CSTR("Resets memory card directory to default (user directory).")))
  {
    bsi->SetStringValue("MemoryCards", "Directory", "memcards");
    SetSettingsChanged(bsi);
  }

  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_SEARCH, "Use Single Card For Multi-Disc Games"),
                    FSUI_CSTR("When playing a multi-disc game and using per-game (title) memory cards, "
                              "use a single memory card for all discs."),
                    "MemoryCards", "UsePlaylistTitle", true);

  for (u32 i = 0; i < 2; i++)
  {
    MenuHeading(TinyString::from_format(FSUI_FSTR("Memory Card Port {}"), i + 1));

    const MemoryCardType default_type =
      (i == 0) ? Settings::DEFAULT_MEMORY_CARD_1_TYPE : Settings::DEFAULT_MEMORY_CARD_2_TYPE;
    DrawEnumSetting(
      bsi, TinyString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_SD_CARD, "Memory Card {} Type")), i + 1),
      SmallString::from_format(FSUI_FSTR("Sets which sort of memory card image will be used for slot {}."), i + 1),
      "MemoryCards", type_keys[i], default_type, &Settings::ParseMemoryCardTypeName, &Settings::GetMemoryCardTypeName,
      &Settings::GetMemoryCardTypeDisplayName, MemoryCardType::Count);

    const MemoryCardType effective_type =
      Settings::ParseMemoryCardTypeName(
        GetEffectiveTinyStringSetting(bsi, "MemoryCards", type_keys[i], Settings::GetMemoryCardTypeName(default_type))
          .c_str())
        .value_or(default_type);
    const bool is_shared = (effective_type == MemoryCardType::Shared);
    std::optional<SmallString> path_value(bsi->GetOptionalSmallStringValue(
      "MemoryCards", path_keys[i],
      IsEditingGameSettings(bsi) ? std::nullopt :
                                   std::optional<const char*>((i == 0) ? "shared_card_1.mcd" : "shared_card_2.mcd")));

    TinyString title;
    title.format("{}##card_name_{}", FSUI_ICONSTR(ICON_FA_FILE, "Shared Card Name"), i);
    if (MenuButtonWithValue(title,
                            FSUI_CSTR("The selected memory card image will be used in shared mode for this slot."),
                            path_value.has_value() ? path_value->c_str() : FSUI_CSTR("Use Global Setting"), is_shared))
    {
      ImGuiFullscreen::ChoiceDialogOptions options;
      std::vector<std::string> names;
      if (IsEditingGameSettings(bsi))
        options.emplace_back("Use Global Setting", !path_value.has_value());
      if (path_value.has_value() && !path_value->empty())
      {
        options.emplace_back(fmt::format("{} (Current)", path_value.value()), true);
        names.emplace_back(path_value.value().view());
      }

      FileSystem::FindResultsArray results;
      FileSystem::FindFiles(EmuFolders::MemoryCards.c_str(), "*.mcd",
                            FILESYSTEM_FIND_FILES | FILESYSTEM_FIND_HIDDEN_FILES | FILESYSTEM_FIND_RELATIVE_PATHS,
                            &results);
      for (FILESYSTEM_FIND_DATA& ffd : results)
      {
        const bool selected = (path_value.has_value() && path_value.value() == ffd.FileName);
        options.emplace_back(std::move(ffd.FileName), selected);
      }

      OpenChoiceDialog(
        title, false, std::move(options),
        [game_settings = IsEditingGameSettings(bsi), i](s32 index, const std::string& title, bool checked) {
          if (index < 0)
            return;

          auto lock = Host::GetSettingsLock();
          SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
          if (game_settings && index == 0)
          {
            bsi->DeleteValue("MemoryCards", path_keys[i]);
          }
          else
          {
            if (game_settings)
              index--;
            bsi->SetStringValue("MemoryCards", path_keys[i], title.c_str());
          }
          SetSettingsChanged(bsi);
          CloseChoiceDialog();
        });
    }
  }

  EndMenuButtons();
}

#ifdef __SWITCH__
#include "fullscreen_ui_quick_graphics.inl"
#endif
void FullscreenUI::DrawDisplaySettingsPage()
{
  static constexpr const std::array resolution_scales = {
    FSUI_NSTR("Automatic based on window size"),
    FSUI_NSTR("1x"),
    FSUI_NSTR("2x"),
    FSUI_NSTR("3x (for 720p)"),
    FSUI_NSTR("4x"),
    FSUI_NSTR("5x (for 1080p)"),
    FSUI_NSTR("6x (for 1440p)"),
    FSUI_NSTR("7x"),
    FSUI_NSTR("8x"),
    FSUI_NSTR("9x (for 4K)"),
    FSUI_NSTR("10x"),
    FSUI_NSTR("11x"),
    FSUI_NSTR("12x"),
    FSUI_NSTR("13x"),
    FSUI_NSTR("14x"),
    FSUI_NSTR("15x"),
    FSUI_NSTR("16x"),
  };

  SettingsInterface* bsi = GetEditingSettingsInterface();
  const bool game_settings = IsEditingGameSettings(bsi);

  BeginMenuButtons();

#ifdef __SWITCH__
  DrawNXGraphicsPresets(bsi);
  if(s_nx_quick_graphics && game_settings) {
    DrawNXQuickGraphics(bsi);
    EndMenuButtons();return;
  }
#endif
  MenuHeading(FSUI_CSTR("Device Settings"));

  DrawEnumSetting(bsi, FSUI_CSTR("GPU Renderer"),
                  FSUI_CSTR("Chooses the backend to use for rendering the console/game visuals."), "GPU", "Renderer",
                  Settings::DEFAULT_GPU_RENDERER, &Settings::ParseRendererName, &Settings::GetRendererName,
                  &Settings::GetRendererDisplayName, GPURenderer::Count);

  const GPURenderer renderer =
    Settings::ParseRendererName(
      GetEffectiveTinyStringSetting(bsi, "GPU", "Renderer", Settings::GetRendererName(Settings::DEFAULT_GPU_RENDERER))
        .c_str())
      .value_or(Settings::DEFAULT_GPU_RENDERER);
  const bool is_hardware = (renderer != GPURenderer::Software);

#ifndef __SWITCH__
  std::optional<SmallString> strvalue =
    bsi->GetOptionalSmallStringValue("GPU", "Adapter", game_settings ? std::nullopt : std::optional<const char*>(""));

  if (MenuButtonWithValue(FSUI_CSTR("GPU Adapter"), FSUI_CSTR("Selects the GPU to use for rendering."),
                          strvalue.has_value() ? (strvalue->empty() ? FSUI_CSTR("Default") : strvalue->c_str()) :
                                                 FSUI_CSTR("Use Global Setting")))
  {
    GPUDevice::AdapterAndModeList aml(g_gpu_device->GetAdapterAndModeList());

    ImGuiFullscreen::ChoiceDialogOptions options;
    options.reserve(aml.adapter_names.size() + 2);
    if (game_settings)
      options.emplace_back(FSUI_STR("Use Global Setting"), !strvalue.has_value());
    options.emplace_back(FSUI_STR("Default"), strvalue.has_value() && strvalue->empty());
    for (std::string& mode : aml.adapter_names)
    {
      const bool checked = (strvalue.has_value() && strvalue.value() == mode);
      options.emplace_back(std::move(mode), checked);
    }

    auto callback = [game_settings](s32 index, const std::string& title, bool checked) {
      if (index < 0)
        return;

      const char* value;
      if (game_settings && index == 0)
        value = nullptr;
      else if ((!game_settings && index == 0) || (game_settings && index == 1))
        value = "";
      else
        value = title.c_str();

      SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
      if (!value)
        bsi->DeleteValue("GPU", "Adapter");
      else
        bsi->SetStringValue("GPU", "Adapter", value);
      SetSettingsChanged(bsi);
      ShowToast(std::string(), FSUI_STR("GPU adapter will be applied after restarting."), 10.0f);
      CloseChoiceDialog();
    };
    OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_TV, "GPU Adapter"), false, std::move(options), std::move(callback));
  }

  strvalue = bsi->GetOptionalSmallStringValue("GPU", "FullscreenMode",
                                              game_settings ? std::nullopt : std::optional<const char*>(""));

  if (MenuButtonWithValue(
        FSUI_CSTR("Fullscreen Resolution"), FSUI_CSTR("Selects the resolution to use in fullscreen modes."),
        strvalue.has_value() ? (strvalue->empty() ? FSUI_CSTR("Borderless Fullscreen") : strvalue->c_str()) :
                               FSUI_CSTR("Use Global Setting")))
  {
    GPUDevice::AdapterAndModeList aml(g_gpu_device->GetAdapterAndModeList());

    ImGuiFullscreen::ChoiceDialogOptions options;
    options.reserve(aml.fullscreen_modes.size() + 2);
    if (game_settings)
      options.emplace_back(FSUI_STR("Use Global Setting"), !strvalue.has_value());
    options.emplace_back(FSUI_STR("Borderless Fullscreen"), strvalue.has_value() && strvalue->empty());
    for (std::string& mode : aml.fullscreen_modes)
    {
      const bool checked = (strvalue.has_value() && strvalue.value() == mode);
      options.emplace_back(std::move(mode), checked);
    }

    auto callback = [game_settings](s32 index, const std::string& title, bool checked) {
      if (index < 0)
        return;

      const char* value;
      if (game_settings && index == 0)
        value = nullptr;
      else if ((!game_settings && index == 0) || (game_settings && index == 1))
        value = "";
      else
        value = title.c_str();

      SettingsInterface* bsi = GetEditingSettingsInterface(game_settings);
      if (!value)
        bsi->DeleteValue("GPU", "FullscreenMode");
      else
        bsi->SetStringValue("GPU", "FullscreenMode", value);
      SetSettingsChanged(bsi);
      ShowToast(std::string(), FSUI_STR("Resolution change will be applied after restarting."), 10.0f);
      CloseChoiceDialog();
    };
    OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_TV, "Fullscreen Resolution"), false, std::move(options), std::move(callback));
  }

#endif
  switch (renderer)
  {
#ifdef _WIN32
    case GPURenderer::HardwareD3D11:
    {
      DrawToggleSetting(
        bsi, FSUI_CSTR("Use Blit Swap Chain"),
        FSUI_CSTR("Uses a blit presentation model instead of flipping. This may be needed on some systems."), "Display",
        "UseBlitSwapChain", false);
    }
    break;
#endif

#ifdef ENABLE_VULKAN
    case GPURenderer::HardwareVulkan:
    {
      DrawToggleSetting(bsi, FSUI_CSTR("Threaded Presentation"),
                        FSUI_CSTR("Presents frames on a background thread when fast forwarding or vsync is disabled."),
                        "GPU", "ThreadedPresentation", true);
    }
    break;
#endif

    case GPURenderer::Software:
    {
      DrawToggleSetting(bsi, FSUI_CSTR("Threaded Rendering"),
                        FSUI_CSTR("Uses a second thread for drawing graphics. Speed boost, and safe to use."), "GPU",
                        "UseThread", true);
    }
    break;

    default:
      break;
  }

  if (renderer != GPURenderer::Software)
  {
    DrawToggleSetting(
      bsi, FSUI_CSTR("Use Software Renderer For Readbacks"),
      FSUI_CSTR("Runs the software renderer in parallel for VRAM readbacks. On some systems, this may result "
                "in greater performance."),
      "GPU", "UseSoftwareRendererForReadbacks", false);
  }

  MenuHeading(FSUI_CSTR("Rendering"));

  DrawIntListSetting(
    bsi, FSUI_CSTR("Internal Resolution"),
    FSUI_CSTR("Sharpens 3D geometry. Recommended: 1x-2x on stock Switch; higher costs GPU. (Default: 1x)"),
    "GPU", "ResolutionScale", 1, resolution_scales.data(), resolution_scales.size(), true, 0, is_hardware);

  DrawEnumSetting(
    bsi, FSUI_CSTR("Texture Filtering"),
    FSUI_CSTR("Smooths blocky PS1 textures on 3D objects. Bilinear softens pixels with minor GPU cost. (Default: Nearest)"),
    "GPU", "TextureFilter", Settings::DEFAULT_GPU_TEXTURE_FILTER, &Settings::ParseTextureFilterName,
    &Settings::GetTextureFilterName, &Settings::GetTextureFilterDisplayName, GPUTextureFilter::Count, is_hardware);

  DrawEnumSetting(bsi, FSUI_CSTR("Line Detection"),
                  FSUI_CSTR("Attempts to detect one pixel high/wide lines that rely on non-upscaled rasterization "
                            "behavior, filling in gaps introduced by upscaling."),
                  "GPU", "LineDetectMode", Settings::DEFAULT_GPU_LINE_DETECT_MODE, &Settings::ParseLineDetectModeName,
                  &Settings::GetLineDetectModeName, &Settings::GetLineDetectModeDisplayName, GPULineDetectMode::Count,
                  is_hardware);

  DrawToggleSetting(bsi, FSUI_CSTR("True Color Rendering"),
                    FSUI_CSTR("Removes PS1 color banding/dithering for smoother 24-bit gradients. Minimal performance cost. (Default: On)"), "GPU",
                    "TrueColor", true, is_hardware);

  DrawToggleSetting(
    bsi, FSUI_CSTR("True Color Debanding"),
    FSUI_CSTR("Applies modern dithering techniques to further smooth out gradients when true color is enabled."), "GPU",
    "Debanding", false, is_hardware && bsi->GetBoolValue("GPU", "TrueColor", false));

  DrawToggleSetting(bsi, FSUI_CSTR("Widescreen Hack"),
                    FSUI_CSTR("Expands the 3D field of view from 4:3 to your screen ratio. May stretch HUDs or clip edges in some games. (Default: Off)"),
                    "GPU", "WidescreenHack", false, is_hardware);

  DrawToggleSetting(
    bsi, FSUI_CSTR("PGXP Geometry Correction"),
    FSUI_CSTR("Reduces the original PlayStation's characteristic 3D geometry wobbling and shaky edges. Minor cost; rare game glitches. (Default: Off)"),
    "GPU", "PGXPEnable", false);

  MenuHeading(FSUI_CSTR("Screen Display"));

  DrawEnumSetting(bsi, FSUI_CSTR("Aspect Ratio"),
                  FSUI_CSTR("Changes the aspect ratio used to display the console's output to the screen."), "Display",
                  "AspectRatio", Settings::DEFAULT_DISPLAY_ASPECT_RATIO, &Settings::ParseDisplayAspectRatio,
                  &Settings::GetDisplayAspectRatioName, &Settings::GetDisplayAspectRatioDisplayName,
                  DisplayAspectRatio::Count);

  DrawEnumSetting(
    bsi, FSUI_CSTR("Deinterlacing Mode"),
    FSUI_CSTR(
      "Determines which algorithm is used to convert interlaced frames to progressive for display on your system."),
    "Display", "DeinterlacingMode", Settings::DEFAULT_DISPLAY_DEINTERLACING_MODE,
    &Settings::ParseDisplayDeinterlacingMode, &Settings::GetDisplayDeinterlacingModeName,
    &Settings::GetDisplayDeinterlacingModeDisplayName, DisplayDeinterlacingMode::Count);

  DrawEnumSetting(bsi, FSUI_CSTR("Crop Mode"),
                  FSUI_CSTR("Determines how much of the area typically not visible on a consumer TV set to crop/hide."),
                  "Display", "CropMode", Settings::DEFAULT_DISPLAY_CROP_MODE, &Settings::ParseDisplayCropMode,
                  &Settings::GetDisplayCropModeName, &Settings::GetDisplayCropModeDisplayName, DisplayCropMode::Count);

  DrawEnumSetting(
    bsi, FSUI_CSTR("Position"), FSUI_CSTR("Determines the position on the screen when black borders must be added."),
    "Display", "Alignment", Settings::DEFAULT_DISPLAY_ALIGNMENT, &Settings::ParseDisplayAlignment,
    &Settings::GetDisplayAlignmentName, &Settings::GetDisplayAlignmentDisplayName, DisplayAlignment::Count);

  DrawEnumSetting(bsi, FSUI_CSTR("Downsampling"),
                  FSUI_CSTR("Downsamples the rendered image prior to displaying it. Can improve "
                            "overall image quality in mixed 2D/3D games."),
                  "GPU", "DownsampleMode", Settings::DEFAULT_GPU_DOWNSAMPLE_MODE, &Settings::ParseDownsampleModeName,
                  &Settings::GetDownsampleModeName, &Settings::GetDownsampleModeDisplayName, GPUDownsampleMode::Count,
                  (renderer != GPURenderer::Software));
  if (Settings::ParseDownsampleModeName(
        GetEffectiveTinyStringSetting(bsi, "GPU", "DownsampleMode",
                                      Settings::GetDownsampleModeName(Settings::DEFAULT_GPU_DOWNSAMPLE_MODE))
          .c_str())
        .value_or(Settings::DEFAULT_GPU_DOWNSAMPLE_MODE) == GPUDownsampleMode::Box)
  {
    DrawIntRangeSetting(bsi, FSUI_CSTR("Downsampling Display Scale"),
                        FSUI_CSTR("Selects the resolution scale that will be applied to the final image. 1x will "
                                  "downsample to the original console resolution."),
                        "GPU", "DownsampleScale", 1, 1, GPU::MAX_RESOLUTION_SCALE, "%dx");
  }

  DrawEnumSetting(
    bsi, FSUI_CSTR("Scaling"),
    FSUI_CSTR("Determines how the emulated console's output is upscaled or downscaled to your monitor's resolution."),
    "Display", "Scaling", Settings::DEFAULT_DISPLAY_SCALING, &Settings::ParseDisplayScaling,
    &Settings::GetDisplayScalingName, &Settings::GetDisplayScalingDisplayName, DisplayScalingMode::Count);

  DrawEnumSetting(bsi, FSUI_CSTR("Screenshot Size"),
                  FSUI_CSTR("Determines the size of screenshots created by DuckStation."), "Display", "ScreenshotMode",
                  Settings::DEFAULT_DISPLAY_SCREENSHOT_MODE, &Settings::ParseDisplayScreenshotMode,
                  &Settings::GetDisplayScreenshotModeName, &Settings::GetDisplayScreenshotModeDisplayName,
                  DisplayScreenshotMode::Count);
  DrawEnumSetting(bsi, FSUI_CSTR("Screenshot Format"),
                  FSUI_CSTR("Determines the format that screenshots will be saved/compressed with."), "Display",
                  "ScreenshotFormat", Settings::DEFAULT_DISPLAY_SCREENSHOT_FORMAT,
                  &Settings::ParseDisplayScreenshotFormat, &Settings::GetDisplayScreenshotFormatName,
                  &Settings::GetDisplayScreenshotFormatDisplayName, DisplayScreenshotFormat::Count);
  DrawIntRangeSetting(bsi, FSUI_CSTR("Screenshot Quality"),
                      FSUI_CSTR("Selects the quality at which screenshots will be compressed."), "Display",
                      "ScreenshotQuality", Settings::DEFAULT_DISPLAY_SCREENSHOT_QUALITY, 1, 100, "%d%%");

  MenuHeading(FSUI_CSTR("Enhancements"));
  DrawToggleSetting(
    bsi, FSUI_CSTR("Scaled Dithering"),
    FSUI_CSTR("Scales the dithering pattern with the internal rendering resolution, making it less noticeable. "
              "Usually safe to enable."),
    "GPU", "ScaledDithering", true, is_hardware);

  DrawToggleSetting(
    bsi, FSUI_CSTR("Disable Interlacing"),
    FSUI_CSTR("Disables interlaced rendering and display in the GPU. Some games can render in 480p this way, "
              "but others will break."),
    "GPU", "DisableInterlacing", true);
  DrawToggleSetting(
    bsi, FSUI_CSTR("Force NTSC Timings"),
    FSUI_CSTR("Forces PAL games to run at NTSC timings, i.e. 60hz. Some PAL games will run at their \"normal\" "
              "speeds, while others will break."),
    "GPU", "ForceNTSCTimings", false);
  DrawToggleSetting(
    bsi, FSUI_CSTR("Force 4:3 For 24-Bit Display"),
    FSUI_CSTR("Switches back to 4:3 display aspect ratio when displaying 24-bit content, usually FMVs."), "Display",
    "Force4_3For24Bit", false);
  DrawToggleSetting(bsi, FSUI_CSTR("Chroma Smoothing For 24-Bit Display"),
                    FSUI_CSTR("Smooths out blockyness between colour transitions in 24-bit content, usually FMVs. Only "
                              "applies to the hardware renderers."),
                    "GPU", "ChromaSmoothing24Bit", false);

  MenuHeading(FSUI_CSTR("PGXP (Precision Geometry Transform Pipeline)"));

  const bool pgxp_enabled = GetEffectiveBoolSetting(bsi, "GPU", "PGXPEnable", false);
  const bool texture_correction_enabled = GetEffectiveBoolSetting(bsi, "GPU", "PGXPTextureCorrection", true);

  DrawToggleSetting(
    bsi, FSUI_CSTR("Perspective Correct Textures"),
    FSUI_CSTR("Uses perspective-correct interpolation for texture coordinates, straightening out warped textures."),
    "GPU", "PGXPTextureCorrection", true, pgxp_enabled);
  DrawToggleSetting(
    bsi, FSUI_CSTR("Perspective Correct Colors"),
    FSUI_CSTR("Uses perspective-correct interpolation for colors, which can improve visuals in some games."), "GPU",
    "PGXPColorCorrection", false, pgxp_enabled);
  DrawToggleSetting(bsi, FSUI_CSTR("Culling Correction"),
                    FSUI_CSTR("Increases the precision of polygon culling, reducing the number of holes in geometry."),
                    "GPU", "PGXPCulling", true, pgxp_enabled);
  DrawToggleSetting(
    bsi, FSUI_CSTR("Preserve Projection Precision"),
    FSUI_CSTR("Adds additional precision to PGXP data post-projection. May improve visuals in some games."), "GPU",
    "PGXPPreserveProjFP", false, pgxp_enabled);
  DrawToggleSetting(bsi, FSUI_CSTR("Depth Buffer"),
                    FSUI_CSTR("Reduces polygon Z-fighting through depth testing. Low compatibility with games."), "GPU",
                    "PGXPDepthBuffer", false, pgxp_enabled && texture_correction_enabled);
  DrawToggleSetting(bsi, FSUI_CSTR("CPU Mode"),
                    FSUI_CSTR("Uses PGXP for all instructions, not just memory operations."), "GPU", "PGXPCPU", false,
                    pgxp_enabled);

  MenuHeading(FSUI_CSTR("Texture Replacements"));

  DrawToggleSetting(bsi, FSUI_CSTR("Enable VRAM Write Texture Replacement"),
                    FSUI_CSTR("Enables the replacement of background textures in supported games."),
                    "TextureReplacements", "EnableVRAMWriteReplacements", false);
  DrawToggleSetting(bsi, FSUI_CSTR("Preload Replacement Textures"),
                    FSUI_CSTR("Loads all replacement texture to RAM, reducing stuttering at runtime."),
                    "TextureReplacements", "PreloadTextures", false);

  EndMenuButtons();
}

void FullscreenUI::PopulatePostProcessingChain(SettingsInterface* si)
{
  const u32 stages = PostProcessing::Config::GetStageCount(*si);
  s_postprocessing_stages.reserve(stages);
  for (u32 i = 0; i < stages; i++)
  {
    PostProcessingStageInfo psi;
    psi.name = PostProcessing::Config::GetStageShaderName(*si, i);
    psi.options = PostProcessing::Config::GetStageOptions(*si, i);
    s_postprocessing_stages.push_back(std::move(psi));
  }
}

enum
{
  POSTPROCESSING_ACTION_NONE = 0,
  POSTPROCESSING_ACTION_REMOVE,
  POSTPROCESSING_ACTION_MOVE_UP,
  POSTPROCESSING_ACTION_MOVE_DOWN,
};

void FullscreenUI::DrawPostProcessingSettingsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Controls"));

  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_MAGIC, "Enable Post Processing"),
                    FSUI_CSTR("If not enabled, the current post processing chain will be ignored."), "Display",
                    "PostProcessing", false);

  if (MenuButton(FSUI_ICONSTR(ICON_FA_SEARCH, "Reload Shaders"),
                 FSUI_CSTR("Reloads the shaders from disk, applying any changes."),
                 bsi->GetBoolValue("Display", "PostProcessing", false)))
  {
    if (System::IsValid() && PostProcessing::ReloadShaders())
      ShowToast(std::string(), FSUI_STR("Post-processing shaders reloaded."));
  }

  MenuHeading(FSUI_CSTR("Operations"));

  if (MenuButton(FSUI_ICONSTR(ICON_FA_PLUS, "Add Shader"), FSUI_CSTR("Adds a new shader to the chain.")))
  {
    std::vector<std::pair<std::string, std::string>> shaders = PostProcessing::GetAvailableShaderNames();
    ImGuiFullscreen::ChoiceDialogOptions options;
    options.reserve(shaders.size());
    for (auto& [display_name, name] : shaders)
      options.emplace_back(std::move(display_name), false);

    OpenChoiceDialog(FSUI_ICONSTR(ICON_FA_PLUS, "Add Shader"), false, std::move(options),
                     [shaders = std::move(shaders)](s32 index, const std::string& title, bool checked) {
                       if (index < 0 || static_cast<u32>(index) >= shaders.size())
                         return;

                       const std::string& shader_name = shaders[index].second;
                       SettingsInterface* bsi = GetEditingSettingsInterface();
                       Error error;
                       if (PostProcessing::Config::AddStage(*bsi, shader_name, &error))
                       {
                         ShowToast(std::string(), fmt::format(FSUI_FSTR("Shader {} added as stage {}."), title,
                                                              PostProcessing::Config::GetStageCount(*bsi)));
                         PopulatePostProcessingChain(bsi);
                         SetSettingsChanged(bsi);
                       }
                       else
                       {
                         ShowToast(std::string(),
                                   fmt::format(FSUI_FSTR("Failed to load shader {}. It may be invalid.\nError was:"),
                                               title, error.GetDescription()));
                       }

                       CloseChoiceDialog();
                     });
  }

  if (MenuButton(FSUI_ICONSTR(ICON_FA_TIMES, "Clear Shaders"), FSUI_CSTR("Clears a shader from the chain.")))
  {
    OpenConfirmMessageDialog(
      FSUI_ICONSTR(ICON_FA_TIMES, "Clear Shaders"),
      FSUI_CSTR("Are you sure you want to clear the current post-processing chain? All configuration will be lost."),
      [](bool confirmed) {
        if (!confirmed)
          return;

        SettingsInterface* bsi = GetEditingSettingsInterface();
        PostProcessing::Config::ClearStages(*bsi);
        PopulatePostProcessingChain(bsi);
        SetSettingsChanged(bsi);
        ShowToast(std::string(), FSUI_STR("Post-processing chain cleared."));
      });
  }

  u32 postprocessing_action = POSTPROCESSING_ACTION_NONE;
  u32 postprocessing_action_index = 0;

  SmallString str;
  SmallString tstr;
  for (u32 stage_index = 0; stage_index < static_cast<u32>(s_postprocessing_stages.size()); stage_index++)
  {
    PostProcessingStageInfo& si = s_postprocessing_stages[stage_index];

    ImGui::PushID(stage_index);
    str.format(FSUI_FSTR("Stage {}: {}"), stage_index + 1, si.name);
    MenuHeading(str);

    if (MenuButton(FSUI_ICONSTR(ICON_FA_TIMES, "Remove From Chain"), FSUI_CSTR("Removes this shader from the chain.")))
    {
      postprocessing_action = POSTPROCESSING_ACTION_REMOVE;
      postprocessing_action_index = stage_index;
    }

    if (MenuButton(FSUI_ICONSTR(ICON_FA_ARROW_UP, "Move Up"),
                   FSUI_CSTR("Moves this shader higher in the chain, applying it earlier."), (stage_index > 0)))
    {
      postprocessing_action = POSTPROCESSING_ACTION_MOVE_UP;
      postprocessing_action_index = stage_index;
    }

    if (MenuButton(FSUI_ICONSTR(ICON_FA_ARROW_DOWN, "Move Down"),
                   FSUI_CSTR("Moves this shader lower in the chain, applying it later."),
                   (stage_index != (s_postprocessing_stages.size() - 1))))
    {
      postprocessing_action = POSTPROCESSING_ACTION_MOVE_DOWN;
      postprocessing_action_index = stage_index;
    }

    for (PostProcessing::ShaderOption& opt : si.options)
    {
      if (opt.ui_name.empty())
        continue;

      switch (opt.type)
      {
        case PostProcessing::ShaderOption::Type::Bool:
        {
          bool value = (opt.value[0].int_value != 0);
          tstr.format(ICON_FA_COGS "{}", opt.ui_name);
          if (ToggleButton(tstr,
                           (opt.default_value[0].int_value != 0) ? FSUI_CSTR("Default: Enabled") :
                                                                   FSUI_CSTR("Default: Disabled"),
                           &value))
          {
            opt.value[0].int_value = (value != 0);
            PostProcessing::Config::SetStageOption(*bsi, stage_index, opt);
            SetSettingsChanged(bsi);
          }
        }
        break;

        case PostProcessing::ShaderOption::Type::Float:
        {
          tstr.format(ICON_FA_RULER_VERTICAL "{}##{}", opt.ui_name, opt.name);
          str.format(FSUI_FSTR("Value: {} | Default: {} | Minimum: {} | Maximum: {}"), opt.value[0].float_value,
                     opt.default_value[0].float_value, opt.min_value[0].float_value, opt.max_value[0].float_value);
          if (MenuButton(tstr, str))
            ImGui::OpenPopup(tstr);

          ImGui::SetNextWindowSize(LayoutScale(500.0f, 190.0f));
          ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

          ImGui::PushFont(g_large_font);
          ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
          ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                                      ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
          ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

          bool is_open = true;
          if (ImGui::BeginPopupModal(tstr, &is_open,
                                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
          {
            BeginMenuButtons();

#if 0
            const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
            for (u32 i = 0; i < opt.vector_size; i++)
            {
              static constexpr const char* components[] = { "X", "Y", "Z", "W" };
              if (opt.vector_size == 1)
                tstr.Assign("##value");
              else
                tstr.Fmt("{}##value{}", components[i], i);

              ImGui::SetNextItemWidth(end);
              if (ImGui::SliderFloat(tstr, &opt.value[i].float_value, opt.min_value[i].float_value,
                opt.max_value[i].float_value, "%f", ImGuiSliderFlags_NoInput))
              {
                SavePostProcessingChain();
              }
            }
#else
            bool changed = false;
#ifdef __SWITCH__
            static constexpr const char* const comps[] = {"X", "Y", "Z", "W"};
            for (u32 vi = 0; vi < std::min<u32>(opt.vector_size, 4); vi++)
            {
              TinyString lbl = (opt.vector_size == 1) ? TinyString(opt.ui_name.c_str())
                                                      : TinyString::from_format("{} ({})", opt.ui_name, comps[vi]);
              const float step_v = (opt.step_value[vi].float_value > 0.0f)
                                     ? opt.step_value[vi].float_value
                                     : static_cast<float>(NXSlider::ComputeStep(opt.min_value[vi].float_value,
                                                                                opt.max_value[vi].float_value, 0.0, false));
              ImGui::PushID(static_cast<int>(vi));
              if (RangeButton(lbl.c_str(), nullptr, &opt.value[vi].float_value, opt.min_value[vi].float_value,
                              opt.max_value[vi].float_value, step_v, "%.3f"))
                changed = true;
              ImGui::PopID();
            }
#else
            const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
            ImGui::SetNextItemWidth(end);

            switch (opt.vector_size)
            {
              case 1:
              {
                changed = ImGui::SliderFloat("##value", &opt.value[0].float_value, opt.min_value[0].float_value,
                                             opt.max_value[0].float_value);
              }
              break;

              case 2:
              {
                changed = ImGui::SliderFloat2("##value", &opt.value[0].float_value, opt.min_value[0].float_value,
                                              opt.max_value[0].float_value);
              }
              break;

              case 3:
              {
                changed = ImGui::SliderFloat3("##value", &opt.value[0].float_value, opt.min_value[0].float_value,
                                              opt.max_value[0].float_value);
              }
              break;

              case 4:
              {
                changed = ImGui::SliderFloat4("##value", &opt.value[0].float_value, opt.min_value[0].float_value,
                                              opt.max_value[0].float_value);
              }
              break;
            }
#endif

            if (changed)
            {
              PostProcessing::Config::SetStageOption(*bsi, stage_index, opt);
              SetSettingsChanged(bsi);
            }
#endif

            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
            if (MenuButtonWithoutSummary(FSUI_CSTR("OK"), true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font,
                                         ImVec2(0.5f, 0.0f)))
            {
              ImGui::CloseCurrentPopup();
            }
            EndMenuButtons();

            ImGui::EndPopup();
          }

          ImGui::PopStyleVar(3);
          ImGui::PopFont();
        }
        break;

        case PostProcessing::ShaderOption::Type::Int:
        {
          tstr.format(ICON_FA_RULER_VERTICAL "{}##{}", opt.ui_name, opt.name);
          str.format(FSUI_FSTR("Value: {} | Default: {} | Minimum: {} | Maximum: {}"), opt.value[0].int_value,
                     opt.default_value[0].int_value, opt.min_value[0].int_value, opt.max_value[0].int_value);
          if (MenuButton(tstr, str))
            ImGui::OpenPopup(tstr);

          ImGui::SetNextWindowSize(LayoutScale(500.0f, 190.0f));
          ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

          ImGui::PushFont(g_large_font);
          ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
          ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                                      ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
          ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

          bool is_open = true;
          if (ImGui::BeginPopupModal(tstr, &is_open,
                                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
          {
            BeginMenuButtons();

#if 0
            const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
            for (u32 i = 0; i < opt.vector_size; i++)
            {
              static constexpr const char* components[] = { "X", "Y", "Z", "W" };
              if (opt.vector_size == 1)
                tstr.Assign("##value");
              else
                tstr.Fmt("{}##value{}", components[i], i);

              ImGui::SetNextItemWidth(end);
              if (ImGui::SliderInt(tstr, &opt.value[i].int_value, opt.min_value[i].int_value,
                opt.max_value[i].int_value, "%d", ImGuiSliderFlags_NoInput))
              {
                SavePostProcessingChain();
              }
            }
#else
            bool changed = false;
#ifdef __SWITCH__
            static constexpr const char* const comps[] = {"X", "Y", "Z", "W"};
            for (u32 vi = 0; vi < std::min<u32>(opt.vector_size, 4); vi++)
            {
              TinyString lbl = (opt.vector_size == 1) ? TinyString(opt.ui_name.c_str())
                                                      : TinyString::from_format("{} ({})", opt.ui_name, comps[vi]);
              const s32 step_v = (opt.step_value[vi].int_value > 0)
                                   ? opt.step_value[vi].int_value
                                   : static_cast<s32>(NXSlider::ComputeStep(opt.min_value[vi].int_value,
                                                                            opt.max_value[vi].int_value, 0.0, true));
              ImGui::PushID(static_cast<int>(vi));
              if (RangeButton(lbl.c_str(), nullptr, &opt.value[vi].int_value, opt.min_value[vi].int_value,
                              opt.max_value[vi].int_value, step_v, "%d"))
                changed = true;
              ImGui::PopID();
            }
#else
            const float end = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
            ImGui::SetNextItemWidth(end);
            switch (opt.vector_size)
            {
              case 1:
              {
                changed = ImGui::SliderInt("##value", &opt.value[0].int_value, opt.min_value[0].int_value,
                                           opt.max_value[0].int_value);
              }
              break;

              case 2:
              {
                changed = ImGui::SliderInt2("##value", &opt.value[0].int_value, opt.min_value[0].int_value,
                                            opt.max_value[0].int_value);
              }
              break;

              case 3:
              {
                changed = ImGui::SliderInt3("##value", &opt.value[0].int_value, opt.min_value[0].int_value,
                                            opt.max_value[0].int_value);
              }
              break;

              case 4:
              {
                changed = ImGui::SliderInt4("##value", &opt.value[0].int_value, opt.min_value[0].int_value,
                                            opt.max_value[0].int_value);
              }
              break;
            }
#endif

            if (changed)
            {
              PostProcessing::Config::SetStageOption(*bsi, stage_index, opt);
              SetSettingsChanged(bsi);
            }
#endif

            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));
            if (MenuButtonWithoutSummary(FSUI_CSTR("OK"), true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, g_large_font,
                                         ImVec2(0.5f, 0.0f)))
            {
              ImGui::CloseCurrentPopup();
            }
            EndMenuButtons();

            ImGui::EndPopup();
          }

          ImGui::PopStyleVar(3);
          ImGui::PopFont();
        }
        break;

        default:
          break;
      }
    }

    ImGui::PopID();
  }

  switch (postprocessing_action)
  {
    case POSTPROCESSING_ACTION_REMOVE:
    {
      const PostProcessingStageInfo& si = s_postprocessing_stages[postprocessing_action_index];
      ShowToast(std::string(),
                fmt::format(FSUI_FSTR("Removed stage {} ({})."), postprocessing_action_index + 1, si.name));
      PostProcessing::Config::RemoveStage(*bsi, postprocessing_action_index);
      PopulatePostProcessingChain(bsi);
      SetSettingsChanged(bsi);
    }
    break;
    case POSTPROCESSING_ACTION_MOVE_UP:
    {
      PostProcessing::Config::MoveStageUp(*bsi, postprocessing_action_index);
      PopulatePostProcessingChain(bsi);
      SetSettingsChanged(bsi);
    }
    break;
    case POSTPROCESSING_ACTION_MOVE_DOWN:
    {
      PostProcessing::Config::MoveStageDown(*bsi, postprocessing_action_index);
      PopulatePostProcessingChain(bsi);
      SetSettingsChanged(bsi);
    }
    break;
    default:
      break;
  }

  EndMenuButtons();
}

void FullscreenUI::DrawAudioSettingsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();
  const bool game_settings = IsEditingGameSettings(bsi);

  BeginMenuButtons();

  MenuHeading(game_settings ? FSUI_CSTR("Emulated Game Audio (Per-Game Override)")
                            : FSUI_CSTR("Emulated Game Audio (Global)"));

  DrawIntRangeSetting(bsi, FSUI_CSTR("Game Output Volume"),
                      FSUI_CSTR("Controls emulated PS1 game audio volume. Separate from dashboard music and UI sounds. (Default: 100%)"), "Audio", "OutputVolume", 100,
                      0, 100, "%d%%");
  DrawIntRangeSetting(bsi, FSUI_CSTR("Fast Forward Volume"),
                      FSUI_CSTR("Controls game audio volume while fast forwarding. (Default: 100%)"), "Audio",
                      "FastForwardVolume", 100, 0, 100, "%d%%");
  DrawToggleSetting(bsi, FSUI_CSTR("Mute Game Sound"),
                    FSUI_CSTR("Mutes emulated PS1 game audio without affecting dashboard sounds. (Default: Off)"), "Audio", "OutputMuted",
                    false);
  DrawToggleSetting(bsi, FSUI_CSTR("Mute CD Audio"),
                    FSUI_CSTR("Forcibly mutes both CD-DA and XA audio from the CD-ROM. Can be used to "
                              "disable background music in some games."),
                    "CDROM", "MuteCDAudio", false);

  MenuHeading(FSUI_CSTR("Backend Settings"));

  DrawEnumSetting(
    bsi, FSUI_CSTR("Audio Backend"),
    FSUI_CSTR("The audio backend determines how frames produced by the emulator are submitted to the host."), "Audio",
    "Backend", Settings::DEFAULT_AUDIO_BACKEND, &Settings::ParseAudioBackend, &Settings::GetAudioBackendName,
    &Settings::GetAudioBackendDisplayName, AudioBackend::Count);
  DrawEnumSetting(bsi, FSUI_CSTR("Stretch Mode"),
                  FSUI_CSTR("Determines quality of audio when not running at 100% speed."), "Audio", "StretchMode",
                  Settings::DEFAULT_AUDIO_STRETCH_MODE, &AudioStream::ParseStretchMode,
                  &AudioStream::GetStretchModeName, &AudioStream::GetStretchModeDisplayName, AudioStretchMode::Count);
  DrawIntRangeSetting(bsi, FSUI_CSTR("Buffer Size"),
                      FSUI_CSTR("Determines the amount of audio buffered before being pulled by the host API."),
                      "Audio", "BufferMS", Settings::DEFAULT_AUDIO_BUFFER_MS, 10, 500, "%d ms");

  const u32 output_latency =
    GetEffectiveUIntSetting(bsi, "Audio", "OutputLatencyMS", Settings::DEFAULT_AUDIO_OUTPUT_LATENCY_MS);
  bool output_latency_minimal = (output_latency == 0);
  if (ToggleButton(FSUI_CSTR("Minimal Output Latency"),
                   FSUI_CSTR("When enabled, the minimum supported output latency will be used for the host API."),
                   &output_latency_minimal))
  {
    bsi->SetUIntValue("Audio", "OutputLatencyMS",
                      output_latency_minimal ? 0 : Settings::DEFAULT_AUDIO_OUTPUT_LATENCY_MS);
    SetSettingsChanged(bsi);
  }
  if (!output_latency_minimal)
  {
    DrawIntRangeSetting(
      bsi, FSUI_CSTR("Output Latency"),
      FSUI_CSTR("Determines how much latency there is between the audio being picked up by the host API, and "
                "played through speakers."),
      "Audio", "OutputLatencyMS", Settings::DEFAULT_AUDIO_OUTPUT_LATENCY_MS, 1, 500, "%d ms");
  }

  EndMenuButtons();
}

#ifdef __SWITCH__
#include "fullscreen_ui_compatibility.inl"
void FullscreenUI::OpenAchievementSupportReport()
{
  // The dialog owns this text snapshot. Report fields are not selectable actions.
  ImGuiFullscreen::OpenScrollableMessageDialog("Library Achievement Support",
    AchievementSupport::DescribeReport(AchievementSupport::CurrentReport()),
    [](s32 action) {
      if(action==1) {
        if(System::IsValid()) ImGuiFullscreen::OpenInfoMessageDialog("Support check","Close the running game before checking the library.");
        else Host::RunOnCPUThread([](){Host::RefreshAchievementSupportAsync();});
      } else if(action==2) Host::RunOnCPUThread([](){Host::ConfigureAchievementWebAPIKey();});
    }, "Close", "Refresh (online)", "Set / remove Web API key");
}

#endif
void FullscreenUI::DrawAchievementsSettingsPage()
{
#ifdef ENABLE_RAINTEGRATION
  if (Achievements::IsUsingRAIntegration())
  {
    BeginMenuButtons();
    ActiveButton(
      FSUI_ICONSTR(ICON_FA_BAN,
                   FSUI_CSTR("RAIntegration is being used instead of the built-in achievements implementation.")),
      false, false, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
    EndMenuButtons();
    return;
  }
#endif

  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Settings"));
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_TROPHY, "Enable Achievements"),
                    FSUI_CSTR("When enabled and logged in, DuckStation will scan for achievements on startup."),
                    "Cheevos", "Enabled", false);

  const bool enabled = bsi->GetBoolValue("Cheevos", "Enabled", false);

  const bool local_offline = GetEffectiveBoolSetting(bsi, "Cheevos", "LocalOffline", false);
  DrawToggleSetting(bsi, ICON_FA_DOWNLOAD " Local Offline Achievements",
    "Use downloaded sets and persistent local unlocks. No account sync, hardcore or online leaderboards.",
    "Cheevos", "LocalOffline", false, enabled);
#ifdef __SWITCH__
  if (!IsEditingGameSettings(bsi) && MenuButton(ICON_FA_SEARCH " Compatibility",
      "Scan all games, analyze a version and manage validated local trophy profiles."))
    OpenNXCompatibility();
  if (!IsEditingGameSettings(bsi) && MenuButton(ICON_FA_LIST " Library Achievement Support",
    "View unrecognized games and available supported versions. The saved report works offline."))
    OpenAchievementSupportReport();
  if (!IsEditingGameSettings(bsi) && MenuButton(ICON_FA_DOWNLOAD " Download Library Achievements",
    "Download missing sets and badges for recognized games. Requires saved RetroAchievements login. Select again to cancel.",
    !System::IsValid()))
    Host::RunOnCPUThread([]() { Host::DownloadLibraryAchievementsAsync(); });
#endif

  if (DrawToggleSetting(
        bsi, FSUI_ICONSTR(ICON_FA_HARD_HAT, "Hardcore Mode"),
        FSUI_CSTR("\"Challenge\" mode for achievements, including leaderboard tracking. Disables save state, "
                  "cheats, and slowdown functions."),
        "Cheevos", "ChallengeMode", false, enabled && !local_offline))
  {
    if (System::IsValid() && bsi->GetBoolValue("Cheevos", "ChallengeMode", false))
      ShowToast(std::string(), FSUI_STR("Hardcore mode will be enabled on next game restart."));
  }
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_INBOX, "Achievement Notifications"),
    FSUI_CSTR("Displays popup messages on events such as achievement unlocks and leaderboard submissions."), "Cheevos",
    "Notifications", true, enabled);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_LIST_OL, "Leaderboard Notifications"),
                    FSUI_CSTR("Displays popup messages when starting, submitting, or failing a leaderboard challenge."),
                    "Cheevos", "LeaderboardNotifications", true, enabled);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_HEADPHONES, "Sound Effects"),
    FSUI_CSTR("Plays sound effects for events such as achievement unlocks and leaderboard submissions."), "Cheevos",
    "SoundEffects", true, enabled);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_MAGIC, "Enable In-Game Overlays"),
    FSUI_CSTR("Shows icons in the lower-right corner of the screen when a challenge/primed achievement is active."),
    "Cheevos", "Overlays", true, enabled);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_USER_FRIENDS, "Encore Mode"),
                    FSUI_CSTR("When enabled, each session will behave as if no achievements have been unlocked."),
                    "Cheevos", "EncoreMode", false, enabled && !local_offline);
  DrawToggleSetting(bsi, FSUI_ICONSTR(ICON_FA_STETHOSCOPE, "Spectator Mode"),
                    FSUI_CSTR("When enabled, DuckStation will assume all achievements are locked and not send any "
                              "unlock notifications to the server."),
                    "Cheevos", "SpectatorMode", false, enabled && !local_offline);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_MEDAL, "Test Unofficial Achievements"),
    FSUI_CSTR("When enabled, DuckStation will list achievements from unofficial sets. These achievements are not "
              "tracked by RetroAchievements."),
    "Cheevos", "UnofficialTestMode", false, enabled);

  if (!IsEditingGameSettings(bsi))
  {
    MenuHeading(FSUI_CSTR("Account"));
    if (bsi->ContainsValue("Cheevos", "Token"))
    {
      ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImGui::GetStyle().Colors[ImGuiCol_Text]);
      ActiveButton(SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_USER, "Username: {}")),
                                            bsi->GetTinyStringValue("Cheevos", "Username")),
                   false, false, ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);

      TinyString ts_string;
      ts_string.format(
        FSUI_FSTR("{:%Y-%m-%d %H:%M:%S}"),
        fmt::localtime(
          StringUtil::FromChars<u64>(bsi->GetTinyStringValue("Cheevos", "LoginTimestamp", "0")).value_or(0)));
      ActiveButton(
        SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_CLOCK, "Login token generated on {}")), ts_string),
        false, false, ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
      ImGui::PopStyleColor();

      if (MenuButton(FSUI_ICONSTR(ICON_FA_KEY, "Logout"), FSUI_CSTR("Logs out of RetroAchievements.")))
      {
        Host::RunOnCPUThread([]() { Achievements::Logout(); });
      }
    }
    else
    {
      ActiveButton(FSUI_ICONSTR(ICON_FA_USER, "Not Logged In"), false, false,
                   ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);

      if (MenuButton(FSUI_ICONSTR(ICON_FA_KEY, "Login"), FSUI_CSTR("Logs in to RetroAchievements.")))
        Host::OnAchievementsLoginRequested(Achievements::LoginRequestReason::UserInitiated);
    }

    MenuHeading(FSUI_CSTR("Current Game"));
    if (Achievements::HasActiveGame())
    {
      const auto lock = Achievements::GetLock();

      ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImGui::GetStyle().Colors[ImGuiCol_Text]);
      ActiveButton(SmallString::from_format(fmt::runtime(FSUI_ICONSTR(ICON_FA_BOOKMARK, "Game: {} ({})")),
                                            Achievements::GetGameID(), Achievements::GetGameTitle()),
                   false, false, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);

      const std::string& rich_presence_string = Achievements::GetRichPresenceString();
      if (!rich_presence_string.empty())
      {
        ActiveButton(SmallString::from_format(ICON_FA_MAP "{}", rich_presence_string), false, false,
                     LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
      }
      else
      {
        ActiveButton(FSUI_ICONSTR(ICON_FA_MAP, "Rich presence inactive or unsupported."), false, false,
                     LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
      }

      ImGui::PopStyleColor();
    }
    else
    {
      ActiveButton(FSUI_ICONSTR(ICON_FA_BAN, "Game not loaded or no RetroAchievements available."), false, false,
                   LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
    }
  }

  EndMenuButtons();
}

void FullscreenUI::DrawAdvancedSettingsPage()
{
  SettingsInterface* bsi = GetEditingSettingsInterface();

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Logging Settings"));
  DrawEnumSetting(bsi, FSUI_CSTR("Log Level"),
                  FSUI_CSTR("Sets the verbosity of messages logged. Higher levels will log more messages."), "Logging",
                  "LogLevel", Settings::DEFAULT_LOG_LEVEL, &Settings::ParseLogLevelName, &Settings::GetLogLevelName,
                  &Settings::GetLogLevelDisplayName, LOGLEVEL_COUNT);
  DrawToggleSetting(bsi, FSUI_CSTR("Log To System Console"), FSUI_CSTR("Logs messages to the console window."),
                    FSUI_CSTR("Logging"), "LogToConsole", Settings::DEFAULT_LOG_TO_CONSOLE);
  DrawToggleSetting(bsi, FSUI_CSTR("Log To Debug Console"),
                    FSUI_CSTR("Logs messages to the debug console where supported."), "Logging", "LogToDebug", false);
  DrawToggleSetting(bsi, FSUI_CSTR("Log To File"), FSUI_CSTR("Logs messages to duckstation.log in the user directory."),
                    "Logging", "LogToFile", false);

  MenuHeading(FSUI_CSTR("Debugging Settings"));

  DrawToggleSetting(bsi, FSUI_CSTR("Use Debug GPU Device"),
                    FSUI_CSTR("Enable debugging when supported by the host's renderer API. Only for developer use."),
                    "GPU", "UseDebugDevice", false);

#ifdef _WIN32
  DrawToggleSetting(bsi, FSUI_CSTR("Increase Timer Resolution"),
                    FSUI_CSTR("Enables more precise frame pacing at the cost of battery life."), "Main",
                    "IncreaseTimerResolution", true);
#endif

  DrawToggleSetting(bsi, FSUI_CSTR("Allow Booting Without SBI File"),
                    FSUI_CSTR("Allows loading protected games without subchannel information."), "CDROM",
                    "AllowBootingWithoutSBIFile", false);

  DrawToggleSetting(bsi, FSUI_CSTR("Create Save State Backups"),
                    FSUI_CSTR("Renames existing save states when saving to a backup file."), "Main",
                    "CreateSaveStateBackups", false);
  DrawToggleSetting(
    bsi, FSUI_ICONSTR(ICON_FA_GAMEPAD, "Load Devices From Save States"),
    FSUI_CSTR("When enabled, memory cards and controllers will be overwritten when save states are loaded."), "Main",
    "LoadDevicesFromSaveStates", false);

  MenuHeading(FSUI_CSTR("Display Settings"));
  DrawToggleSetting(bsi, FSUI_CSTR("Show Status Indicators"),
                    FSUI_CSTR("Shows persistent icons when turbo is active or when paused."), "Display",
                    "ShowStatusIndicators", true);
  DrawToggleSetting(bsi, FSUI_CSTR("Show Enhancement Settings"),
                    FSUI_CSTR("Shows enhancement settings in the bottom-right corner of the screen."), "Display",
                    "ShowEnhancements", false);
  DrawFloatRangeSetting(
    bsi, FSUI_CSTR("Display FPS Limit"),
    FSUI_CSTR("Limits how many frames are displayed to the screen. These frames are still rendered."), "Display",
    "MaxFPS", Settings::DEFAULT_DISPLAY_MAX_FPS, 0.0f, 500.0f, "%.2f FPS");
  DrawToggleSetting(
    bsi, FSUI_CSTR("Stretch Display Vertically"),
    FSUI_CSTR("Stretches the display to match the aspect ratio by multiplying vertically instead of horizontally."),
    "Display", "StretchVertically", false);
  DrawEnumSetting(bsi, FSUI_CSTR("Wireframe Rendering"),
                  FSUI_CSTR("Overlays or replaces normal triangle drawing with a wireframe/line view."), "GPU",
                  "WireframeMode", GPUWireframeMode::Disabled, &Settings::ParseGPUWireframeMode,
                  &Settings::GetGPUWireframeModeName, &Settings::GetGPUWireframeModeDisplayName,
                  GPUWireframeMode::Count);

  MenuHeading(FSUI_CSTR("PGXP Settings"));

  const bool pgxp_enabled = GetEffectiveBoolSetting(bsi, "GPU", "PGXPEnable", false);

  DrawToggleSetting(bsi, FSUI_CSTR("Enable PGXP Vertex Cache"),
                    FSUI_CSTR("Uses screen positions to resolve PGXP data. May improve visuals in some games."), "GPU",
                    "PGXPVertexCache", pgxp_enabled);
  DrawFloatRangeSetting(
    bsi, FSUI_CSTR("PGXP Geometry Tolerance"),
    FSUI_CSTR("Sets a threshold for discarding precise values when exceeded. May help with glitches in some games."),
    "GPU", "PGXPTolerance", -1.0f, -1.0f, 10.0f, "%.1f", pgxp_enabled);
  DrawFloatRangeSetting(bsi, FSUI_CSTR("PGXP Depth Clear Threshold"),
                        FSUI_CSTR("Sets a threshold for discarding the emulated depth buffer. May help in some games."),
                        "GPU", "PGXPDepthBuffer", Settings::DEFAULT_GPU_PGXP_DEPTH_THRESHOLD, 0.0f, 4096.0f, "%.1f",
                        pgxp_enabled);

  MenuHeading(FSUI_CSTR("Texture Dumping"));

  DrawToggleSetting(bsi, FSUI_CSTR("Dump Replaceable VRAM Writes"),
                    FSUI_CSTR("Writes textures which can be replaced to the dump directory."), "TextureReplacements",
                    "DumpVRAMWrites", false);
  DrawToggleSetting(bsi, FSUI_CSTR("Set VRAM Write Dump Alpha Channel"),
                    FSUI_CSTR("Clears the mask/transparency bit in VRAM write dumps."), "TextureReplacements",
                    "DumpVRAMWriteForceAlphaChannel", true);

  MenuHeading(FSUI_CSTR("CPU Emulation"));

  DrawToggleSetting(
    bsi, FSUI_CSTR("Enable Recompiler ICache"),
    FSUI_CSTR("Simulates the CPU's instruction cache in the recompiler. Can help with games running too fast."), "CPU",
    "RecompilerICache", false);
  DrawToggleSetting(bsi, FSUI_CSTR("Enable Recompiler Memory Exceptions"),
                    FSUI_CSTR("Enables alignment and bus exceptions. Not needed for any known games."), "CPU",
                    "RecompilerMemoryExceptions", false);
  DrawToggleSetting(
    bsi, FSUI_CSTR("Enable Recompiler Block Linking"),
    FSUI_CSTR("Performance enhancement - jumps directly between blocks instead of returning to the dispatcher."), "CPU",
    "RecompilerBlockLinking", true);
  DrawEnumSetting(bsi, FSUI_CSTR("Recompiler Fast Memory Access"),
                  FSUI_CSTR("Avoids calls to C++ code, significantly speeding up the recompiler."), "CPU",
                  "FastmemMode", Settings::DEFAULT_CPU_FASTMEM_MODE, &Settings::ParseCPUFastmemMode,
                  &Settings::GetCPUFastmemModeName, &Settings::GetCPUFastmemModeDisplayName, CPUFastmemMode::Count);

  MenuHeading(FSUI_CSTR("CD-ROM Emulation"));

  DrawToggleSetting(bsi, FSUI_CSTR("Enable Region Check"),
                    FSUI_CSTR("Simulates the region check present in original, unmodified consoles."), "CDROM",
                    "RegionCheck", false);

  EndMenuButtons();
}

#ifdef __SWITCH__
void FullscreenUI::DrawSwitchSymbol(ImDrawList* dl, int shape, float x, float y, float r, ImU32 col, float stroke)
{
  const float t = LayoutScale(stroke);
  const auto pt = [](float px, float py) { return ImGuiFullscreen::LayoutScale(px, py); };
  switch (shape)
  {
    case 0: dl->AddTriangle(pt(x, y - r), pt(x + r, y + r * 0.78f), pt(x - r, y + r * 0.78f), col, t); break;
    case 1: dl->AddCircle(pt(x, y), LayoutScale(r), col, 32, t); break;
    case 2: dl->AddLine(pt(x - r, y - r), pt(x + r, y + r), col, t); dl->AddLine(pt(x - r, y + r), pt(x + r, y - r), col, t); break;
    case 3: dl->AddRect(pt(x - r, y - r), pt(x + r, y + r), col, LayoutScale(1.5f), 0, t); break;
  }
}

void FullscreenUI::DrawSwitchActivePill(ImDrawList* dl, const ImVec2& a, const ImVec2& b, float rounding, bool focused)
{
  const float rad = LayoutScale(rounding);
  if (s_theme == NXTheme::Anniversary)
  {
    dl->AddRectFilled(a, b, ImGui::GetColorU32(UIPrimaryLightColor), rad);
    const float h = (b.y - a.y - LayoutScale(6)) * 0.25f;
    for (int j = 0; j < 4; j++)
      dl->AddRectFilled(ImVec2(a.x + LayoutScale(3), a.y + LayoutScale(3) + j * h),
                        ImVec2(a.x + LayoutScale(7), a.y + LayoutScale(3) + (j + 1) * h),
                        ImGuiFullscreen::AnniversaryColors[j]);
    dl->AddRect(a, b, ImGui::GetColorU32(focused ? UITextHighlightColor : UIPrimaryLineColor), rad, 0,
                LayoutScale(focused ? 1.8f : 1.0f));
    return;
  }
  if (!focused)
  {
    const ImVec4 muted = ImGuiFullscreen::ModAlpha(UISecondaryWeakColor, s_theme == NXTheme::Light ? 0.78f : 0.68f);
    dl->AddRectFilled(a, b, ImGui::GetColorU32(muted), rad);
    dl->AddRect(a, b, ImGui::GetColorU32(ImGuiFullscreen::ModAlpha(UISecondaryStrongColor, 0.45f)),
                rad, 0, LayoutScale(1.0f));
    return;
  }
  const ImU32 fill_col = s_theme == NXTheme::Light ? IM_COL32(30, 100, 218, 255) : IM_COL32(59, 130, 246, 255);
  const ImU32 glow_col = s_theme == NXTheme::Light ? IM_COL32(30, 100, 218, 42) : IM_COL32(59, 130, 246, 56);
  const ImU32 border_col = s_theme == NXTheme::Light ? IM_COL32(18, 72, 168, 220) : IM_COL32(147, 197, 253, 210);
  dl->AddRectFilled(a - LayoutScale(2, 2), b + LayoutScale(2, 2), glow_col, rad + LayoutScale(2));
  dl->AddRectFilled(a, b, fill_col, rad);
  dl->AddRect(a, b, border_col, rad, 0, LayoutScale(1.6f));
}

void FullscreenUI::DrawSwitchControllersBar(ImDrawList* dl, float start_x)
{
  const bool dark = s_theme == NXTheme::Dark;
  NXUIAssets::DrawRealisticControllersBar(dl, LayoutScale(start_x), LayoutScale(687.0f),
                                          ImGui::GetColorU32(UIBackgroundTextColor),
                                          ImGui::GetColorU32(UIDisabledColor), dark);
}

float FullscreenUI::MeasureSwitchButtonHint(const char* key, const char* label)
{
  (void)key;
  ImFont* const font = g_medium_font ? g_medium_font : g_large_font;
  const ImVec2 ls = font->CalcTextSizeA(LayoutScale(17.0f), FLT_MAX, 0.0f, label);
  return 27.0f + 9.0f + ImGuiFullscreen::LayoutUnscale(ls.x) + 24.0f;
}

float FullscreenUI::DrawSwitchButtonHint(ImDrawList* dl, float x, float y, const char* key, const char* label)
{
  ImFont* const font = g_medium_font ? g_medium_font : g_large_font;
  const float r = LayoutScale(13.5f);
  const float cx = std::floor(LayoutScale(x + 13.5f) + 0.5f);
  const float cy = std::floor(LayoutScale(y + 12.5f) + 0.5f);
  const ImU32 fg = ImGui::GetColorU32(UIBackgroundTextColor);
  const ImU32 bg = ImGui::GetColorU32(UIBackgroundColor);
  dl->AddCircleFilled(ImVec2(cx, cy), r, fg, 32);

  if (std::strcmp(key, "+") == 0)
  {
    const float arm = std::max(5.0f, std::floor(LayoutScale(6.4f) + 0.5f));
    const float ht = std::max(1.5f, std::floor(LayoutScale(1.6f) + 0.5f));
    dl->AddRectFilled(ImVec2(cx - arm, cy - ht), ImVec2(cx + arm, cy + ht), bg);
    dl->AddRectFilled(ImVec2(cx - ht, cy - arm), ImVec2(cx + ht, cy + arm), bg);
  }
  else
  {
    const float ksize = LayoutScale(17.0f);
    const ImVec2 ks = font->CalcTextSizeA(ksize, FLT_MAX, 0.0f, key);
    dl->AddText(font, ksize,
                ImVec2(std::floor(cx - ks.x * 0.5f + 0.5f), std::floor(cy - ks.y * 0.5f - LayoutScale(0.3f) + 0.5f)),
                bg, key);
  }

  const float lsize = LayoutScale(17.0f);
  const ImVec2 ls = font->CalcTextSizeA(lsize, FLT_MAX, 0.0f, label);
  const float lx = std::floor(cx + r + LayoutScale(9.0f) + 0.5f);
  const float ly = std::floor(cy - ls.y * 0.5f + 0.5f);
  dl->AddText(font, lsize, ImVec2(lx, ly), fg, label);
  return MeasureSwitchButtonHint(key, label);
}

void FullscreenUI::DrawPauseMenu()
{
  const bool dark = s_theme == NXTheme::Dark;
  const bool anniversary = s_theme == NXTheme::Anniversary;
  static NXDashboardNavigation::ModalGuard s_q_guard;
  bool q_just_closed = false;
  const bool q_any_modal = AreAnyDialogsOpen() || ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup) ||
                           s_save_state_selector_open || s_about_window_open ||
                           IsNXCheatManagerOpen() || IsNXArtworkOrForwarderModalOpen();
  const bool q_blocked = s_q_guard.Update(q_any_modal, ImGui::GetFrameCount(), q_just_closed);

  if (s_reduce_animations)
    s_quick_open_t = 1.0f;
  else
    s_quick_open_t = std::min(1.0f, s_quick_open_t + ImGui::GetIO().DeltaTime * 8.0f);
  const float qease = 1.0f - (1.0f - s_quick_open_t) * (1.0f - s_quick_open_t) * (1.0f - s_quick_open_t);
  const float qslide = (1.0f - qease) * -18.0f;
  const ImVec2 display_size(ImGui::GetIO().DisplaySize);
  const auto pt = [](float x, float y) { return ImGuiFullscreen::LayoutScale(x, y); };
  const auto ink = [](const ImVec4& c) { return ImGui::GetColorU32(c); };

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  // Consistent dimmed backdrop over live gameplay + frosted floating left dock + circular disc info card
  const ImU32 backdrop = dark ? IM_COL32(6, 9, 15, static_cast<int>(214 * qease))
                              : ImGui::GetColorU32(ImVec4(UIBackgroundColor.x, UIBackgroundColor.y, UIBackgroundColor.z, 0.88f * qease));
  dl->AddRectFilled(ImVec2(0, 0), display_size, backdrop);

  // Frosted floating Quick Menu dock card on the left
  const ImVec2 dock_a = pt(26 + qslide, 20);
  const ImVec2 dock_b = pt(412 + qslide, 634);
  const ImU32 dock_bg = dark ? IM_COL32(16, 22, 34, static_cast<int>(238 * qease))
                             : ImGui::GetColorU32(ImVec4(UIPrimaryColor.x, UIPrimaryColor.y, UIPrimaryColor.z, 0.95f * qease));
  const ImU32 dock_border = dark ? IM_COL32(58, 74, 108, static_cast<int>(185 * qease))
                                 : ink(ImVec4(UIPrimaryLineColor.x, UIPrimaryLineColor.y, UIPrimaryLineColor.z, qease));
  dl->AddRectFilled(dock_a + LayoutScale(0, 8), dock_b + LayoutScale(0, 8), IM_COL32(0, 0, 0, static_cast<int>(95 * qease)), LayoutScale(20));
  dl->AddRectFilled(dock_a, dock_b, dock_bg, LayoutScale(20));
  dl->AddRect(dock_a, dock_b, dock_border, LayoutScale(20), 0, LayoutScale(1.2f));

  // Header inside dock
  dl->AddImage(s_app_icon_texture.get(), pt(48 + qslide, 36), pt(84 + qslide, 72));
  dl->AddText(g_large_font, LayoutScale(24), ImVec2(std::floor(pt(96 + qslide, 34).x + 0.5f), std::floor(pt(96 + qslide, 34).y + 0.5f)),
              ink(UIBackgroundTextColor), "Quick Menu");
  dl->AddText(g_medium_font, LayoutScale(14.5f), ImVec2(std::floor(pt(97 + qslide, 60).x + 0.5f), std::floor(pt(97 + qslide, 60).y + 0.5f)),
              ink(UIDisabledColor), "DuckStation-NX");
  dl->AddLine(pt(46 + qslide, 88), pt(392 + qslide, 88), ink(UIBackgroundLineColor));

  if (anniversary)
    ImGuiFullscreen::DrawAnniversaryStripes(dl, pt(1174, 0), LayoutScale(60));

  const bool has_game = System::IsValid() && !System::GetGameSerial().empty();
  const std::string& raw_title = System::GetGameTitle();
  const std::string& serial = System::GetGameSerial();

  // Strip parenthetical region/language dumps so long game titles stay crisp (preserve Disc N)
  std::string clean_qtitle = raw_title;
  {
    std::string disc_tag;
    while (true)
    {
      const size_t end = clean_qtitle.find_last_not_of(" \t");
      if (end == std::string::npos || clean_qtitle[end] != ')') break;
      const size_t open = clean_qtitle.rfind('(', end);
      if (open == std::string::npos) break;
      const std::string tag = clean_qtitle.substr(open, end - open + 1);
      if (tag.find("Disc ") != std::string::npos || tag.find("disc ") != std::string::npos)
        disc_tag = " " + tag;
      clean_qtitle.resize(open);
    }
    while (!clean_qtitle.empty() && (clean_qtitle.back() == ' ' || clean_qtitle.back() == '\t'))
      clean_qtitle.pop_back();
    if (clean_qtitle.empty()) clean_qtitle = raw_title;
    else clean_qtitle += disc_tag;
  }

  // Widen frosted circular-disc game info card & dynamically lay out metadata below wrapped title
  const ImVec2 card_a = pt(438 + qslide * 0.5f, 20);
  const ImVec2 card_b = pt(918 + qslide * 0.5f, 232);
  dl->AddRectFilled(card_a + LayoutScale(0, 8), card_b + LayoutScale(0, 8), IM_COL32(0, 0, 0, static_cast<int>(86 * qease)), LayoutScale(20));
  dl->AddRectFilled(card_a, card_b, dock_bg, LayoutScale(20));
  dl->AddRect(card_a, card_b, dock_border, LayoutScale(20), 0, LayoutScale(1.2f));
  {
    GPUTexture* const cover = GetCoverForCurrentGame();
    const ImVec2 disc_center = pt(528 + qslide * 0.5f, 126);
    const float spin_ang = s_reduce_animations ? 0.0f : static_cast<float>(ImGui::GetTime() * 0.35);
    const ImU32 glow = dark ? IM_COL32(96, 165, 250, 220) : IM_COL32(30, 100, 218, 200);
    NXUIAssets::DrawTexturedDisc(dl, cover, disc_center, LayoutScale(72.0f), spin_ang,
                                 IM_COL32_WHITE, false, dark, glow, false);

    const float tx = pt(622 + qslide * 0.5f, 0).x;
    const float max_tw = LayoutScale(276.0f);
    const float title_px = LayoutScale(22.0f);
    const char* s = clean_qtitle.c_str();
    const char* end = s + clean_qtitle.size();
    const char* wp = g_large_font->CalcWordWrapPositionA(title_px / g_large_font->FontSize, s, end, max_tw);
    if (wp == s) wp = end;
    while (wp > s && *(wp - 1) == ' ') wp--;
    float cur_y = pt(0, 44).y;
    dl->AddText(g_large_font, title_px, ImVec2(std::floor(tx + 0.5f), std::floor(cur_y + 0.5f)),
                ink(UIBackgroundTextColor), s, wp);
    cur_y += title_px * 1.18f;
    while (wp < end && *wp == ' ') wp++;
    if (wp < end)
    {
      const ImVec2 l2 = g_large_font->CalcTextSizeA(title_px, FLT_MAX, 0.0f, wp, end);
      if (l2.x <= max_tw)
      {
        dl->AddText(g_large_font, title_px, ImVec2(std::floor(tx + 0.5f), std::floor(cur_y + 0.5f)),
                    ink(UIBackgroundTextColor), wp, end);
      }
      else
      {
        const float ew = g_large_font->CalcTextSizeA(title_px, FLT_MAX, 0.0f, "...").x;
        const char* e2 = g_large_font->CalcWordWrapPositionA(title_px / g_large_font->FontSize, wp, end, std::max(0.0f, max_tw - ew));
        while (e2 > wp && *(e2 - 1) == ' ') e2--;
        std::string line2(wp, e2);
        line2 += "...";
        dl->AddText(g_large_font, title_px, ImVec2(std::floor(tx + 0.5f), std::floor(cur_y + 0.5f)),
                    ink(UIBackgroundTextColor), line2.c_str());
      }
      cur_y += title_px * 1.18f;
    }

    const float meta_y = std::max(cur_y + LayoutScale(14.0f), pt(0, 108).y);
    const std::time_t played = (serial.empty() ? 0 : GameList::GetCachedPlayedTimeForSerial(serial)) +
                               static_cast<std::time_t>(System::GetSessionPlayedTime());
    const std::string time_str = fmt::format(ICON_FA_CLOCK "  {:02}:{:02}:{:02}", played / 3600, played / 60 % 60, played % 60);
    dl->AddText(g_medium_font, LayoutScale(16.5f), ImVec2(std::floor(tx + 0.5f), std::floor(meta_y + 0.5f)),
                ink(UIDisabledColor), time_str.c_str());

    const float tr_y = meta_y + LayoutScale(32.0f);
    const auto [unlocked, total] = Achievements::GetCoreAchievementSummary();
    const std::string trophy_str = total ? fmt::format("{} / {} ({:.0f}%)", unlocked, total, 100.0 * unlocked / total) : "No set loaded";
    NXUIAssets::DrawTrophyIcon(dl, (total && unlocked == total) ? NXUIAssets::TrophyIcon::Complete100 : NXUIAssets::TrophyIcon::Gold,
                               ImVec2(tx + LayoutScale(11.0f), tr_y + LayoutScale(9.0f)), 24.0f, total == 0);
    dl->AddText(g_medium_font, LayoutScale(16.5f), ImVec2(std::floor(tx + LayoutScale(30.0f) + 0.5f), std::floor(tr_y + 0.5f)),
                ink(UIBackgroundTextColor), trophy_str.c_str());

    const std::string serial_txt = serial.empty() ? "PS1" : fmt::format("PS1  |  {}", serial);
    dl->AddText(g_medium_font, LayoutScale(14.5f), ImVec2(std::floor(tx + 0.5f), std::floor(tr_y + LayoutScale(32.0f) + 0.5f)),
                ink(UIDisabledColor), serial_txt.c_str());

    // Controller-specific Kenney Quick Menu shortcut pill (L3+R3 / Minus+L3 / Plus+R3)
    const auto sc_kind = NXUIAssets::GetActiveQuickMenuShortcut();
    const auto [sc_a, sc_b] = NXUIAssets::QuickMenuShortcutIcons(sc_kind);
    const float sc_ic = LayoutScale(20.0f);
    const float sc_fs = LayoutScale(13.0f);
    const char* sc_txt = "Menu";
    const float plus_w = g_medium_font->CalcTextSizeA(sc_fs, FLT_MAX, 0.0f, "+").x;
    const float txt_w = g_medium_font->CalcTextSizeA(sc_fs, FLT_MAX, 0.0f, sc_txt).x;
    const float sc_gap = LayoutScale(4.0f);
    const float sc_tot = sc_ic * 2.0f + plus_w + txt_w + sc_gap * 4.0f + LayoutScale(16.0f);
    const ImVec2 sc_max(card_b.x - LayoutScale(16.0f), card_b.y - LayoutScale(16.0f));
    const ImVec2 sc_min(sc_max.x - sc_tot, sc_max.y - LayoutScale(28.0f));
    dl->AddRectFilled(sc_min, sc_max, ink(UIPrimaryDarkColor), LayoutScale(14.0f));
    dl->AddRect(sc_min, sc_max, ink(UIPrimaryLineColor), LayoutScale(14.0f));
    const float sc_cy = (sc_min.y + sc_max.y) * 0.5f;
    float sc_x = sc_min.x + LayoutScale(8.0f);
    const ImU32 sc_tint = ink(UIBackgroundTextColor);
    if (GPUTexture* ta = NXUIAssets::GetPromptTexture(sc_a, false))
      dl->AddImage(ta, ImVec2(sc_x, sc_cy - sc_ic * 0.5f), ImVec2(sc_x + sc_ic, sc_cy + sc_ic * 0.5f), {0,0}, {1,1}, sc_tint);
    sc_x += sc_ic + sc_gap;
    dl->AddText(g_medium_font, sc_fs, ImVec2(sc_x, sc_cy - sc_fs * 0.52f), ink(UIDisabledColor), "+");
    sc_x += plus_w + sc_gap;
    if (GPUTexture* tb = NXUIAssets::GetPromptTexture(sc_b, false))
      dl->AddImage(tb, ImVec2(sc_x, sc_cy - sc_ic * 0.5f), ImVec2(sc_x + sc_ic, sc_cy + sc_ic * 0.5f), {0,0}, {1,1}, sc_tint);
    sc_x += sc_ic + sc_gap * 1.5f;
    dl->AddText(g_medium_font, sc_fs, ImVec2(sc_x, sc_cy - sc_fs * 0.52f), sc_tint, sc_txt);
  }

  // Left Quick Menu list inside floating frosted dock (locked when any modal/dialog is active)
  if (BeginFullscreenWindow(pt(34 + qslide, 96), pt(370, 526), "pause_menu", ImVec4(0, 0, 0, 0), 0.0f, 6.0f,
                            ImGuiWindowFlags_NoBackground |
                              (q_blocked ? (ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs) : 0)))
  {
    const bool just_focused = ResetFocusHere() || q_just_closed;
    auto* wdl = ImGui::GetWindowDrawList();
    const float item_w = LayoutScale(348);
    const float item_h = LayoutScale(33);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, LayoutScale(2)));
    ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
    float q_active_y = -1.0f;
    struct QDraw { ImVec2 p; const char* icon; const char* label; const char* badge; bool enabled; bool focused; };
    std::vector<QDraw> qdraws;
    qdraws.reserve(14);

    auto qbtn = [&](const char* icon, const char* label, const char* badge = nullptr, bool enabled = true, bool default_focus = false) -> bool {
      ImGui::BeginDisabled(!enabled);
      ImGui::PushID(label);
      const ImVec2 p = ImGui::GetCursorScreenPos();
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
      const bool pressed = ImGui::Button("##qitem", ImVec2(item_w, item_h));
      if (pressed || (just_focused && default_focus))
        ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
      const bool focused = pressed || ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
      ImGui::PopStyleColor(3);
      ImGui::PopID();
      ImGui::EndDisabled();

      if (focused && enabled)
      {
        q_active_y = p.y;
        if (pressed)
          s_quick_pill_y = p.y;
      }
      qdraws.push_back({p, icon, label, badge, enabled, focused});
      return pressed;
    };

    auto flush_qdraws = [&]() {
      if (q_active_y >= 0.0f)
      {
        if (s_quick_pill_y < 0.0f || s_reduce_animations)
          s_quick_pill_y = q_active_y;
        else
          s_quick_pill_y += (q_active_y - s_quick_pill_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 20.0f);
        const ImVec2 pa(pt(34 + qslide, 0).x + LayoutScale(8.0f), s_quick_pill_y);
        DrawSwitchActivePill(wdl, pa, pa + ImVec2(item_w, item_h), 10.0f, true);
      }
      for (const auto& q : qdraws)
      {
        const ImVec4 tcol = !q.enabled ? UIDisabledColor : ((q.focused && !anniversary) ? ImVec4(1, 1, 1, 1) : UIBackgroundTextColor);
        const float lbl_px = LayoutScale(17.5f);
        const float lbl_y = std::floor(q.p.y + (item_h - lbl_px) * 0.5f + 0.5f);
        wdl->AddText(g_medium_font, lbl_px, ImVec2(std::floor(q.p.x + LayoutScale(14) + 0.5f), lbl_y), ink(tcol), q.icon);
        wdl->AddText(g_medium_font, lbl_px, ImVec2(std::floor(q.p.x + LayoutScale(46) + 0.5f), lbl_y), ink(tcol), q.label);
        if (q.badge)
        {
          const float bpx = LayoutScale(15.0f);
          const ImVec2 bs = g_medium_font->CalcTextSizeA(bpx, FLT_MAX, 0.0f, q.badge);
          const ImVec4 bcol = (q.focused && !anniversary) ? ImVec4(0.88f, 0.94f, 1.0f, 1.0f) : UIDisabledColor;
          wdl->AddText(g_medium_font, bpx,
                       ImVec2(std::floor(q.p.x + item_w - bs.x - LayoutScale(14) + 0.5f), std::floor(q.p.y + (item_h - bs.y) * 0.5f + 0.5f)),
                       ink(bcol), q.badge);
        }
      }
    };

    auto qdiv = [&]() {
      const ImVec2 p = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(item_w, LayoutScale(6)));
      wdl->AddLine(ImVec2(p.x + LayoutScale(12), p.y + LayoutScale(3)),
                   ImVec2(p.x + item_w - LayoutScale(12), p.y + LayoutScale(3)), ink(UIBackgroundLineColor));
    };

    switch (s_current_pause_submenu)
    {
      case PauseSubMenu::None:
      {
        const bool no_hardcore = has_game && !Achievements::IsHardcoreModeActive();
        const TinyString slot_label = TinyString::from_format("Slot {}", s_nx_quick_slot);
        CheatList* cl = System::GetCheatList();
        u32 enabled_cheats = 0;
        if (cl)
        {
          for (u32 ci = 0; ci < cl->GetCodeCount(); ci++)
            if (cl->IsCodeEnabled(ci)) enabled_cheats++;
        }
        const TinyString cheat_badge = enabled_cheats ? TinyString::from_format("{} ON", enabled_cheats) : TinyString();
        if (qbtn(ICON_FA_PLAY, "Resume Game", nullptr, true, true) || (!q_blocked && WantsToCloseMenu()))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
          ClosePauseMenu();
        }
        if (qbtn(ICON_FA_SAVE, "Save State", slot_label.c_str(), no_hardcore))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
          DoSaveState(s_nx_quick_slot, false);
          ClosePauseMenu();
        }
        if (qbtn(ICON_FA_UPLOAD, "Load State", slot_label.c_str(), no_hardcore))
        {
          const std::string path = System::GetGameSaveStateFileName(serial, s_nx_quick_slot);
          if (FileSystem::FileExists(path.c_str()))
          {
            SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
            DoLoadState(path);
            ClosePauseMenu();
          }
          else if (OpenSaveStateSelector(true))
          {
            s_current_main_window = MainWindowType::None;
          }
        }
        if (qbtn(ICON_FA_RETWEET, "Slot Management", nullptr, has_game))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          ImGuiFullscreen::ChoiceDialogOptions opts = {
            {"Save to slot...", false}, {"Load from slot...", false},
            {fmt::format("Set quick slot (currently Slot {})...", s_nx_quick_slot), false}};
          OpenChoiceDialog("Slot Management", false, std::move(opts), [](s32 i, const std::string&, bool) {
            CloseChoiceDialog();
            if (i == 0 && OpenSaveStateSelector(false)) s_current_main_window = MainWindowType::None;
            else if (i == 1 && OpenSaveStateSelector(true)) s_current_main_window = MainWindowType::None;
            else if (i == 2)
            {
              ImGuiFullscreen::ChoiceDialogOptions slots;
              for (int s = 1; s <= 10; s++)
                slots.emplace_back(fmt::format("Slot {}", s), s == s_nx_quick_slot);
              OpenChoiceDialog("Active Quick Slot", false, std::move(slots), [](s32 idx, const std::string&, bool) {
                CloseChoiceDialog();
                if (idx >= 0) s_nx_quick_slot = idx + 1;
              });
            }
          });
        }
        if (qbtn(ICON_FA_SYNC, "Restart Game"))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          ImGuiFullscreen::OpenConfirmMessageDialog("Restart Game", "Restart the running PlayStation game?", [](bool yes) {
            if (yes) { ClosePauseMenu(); DoReset(); }
          });
        }
        qdiv();
        if (qbtn(ICON_FA_BOLT, "Quick Settings", nullptr, has_game))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          SwitchToGameSettings();
          s_settings_page = SettingsPage::QuickSettings;
        }
        if (qbtn(ICON_FA_GAMEPAD, "Connect Controllers"))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          Host::RunOnCPUThread([]() { SwitchInputSource::ConnectControllers(true); });
        }
        if (qbtn(ICON_FA_PALETTE, "Graphics & Performance", nullptr, has_game))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          SwitchToGameSettings();
          s_nx_quick_graphics = true;
          s_settings_page = SettingsPage::Display;
        }
        if (qbtn(ICON_FA_SLIDERS_H, "Per-Game Settings", nullptr, has_game))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          SwitchToGameSettings();
        }
        if (qbtn(ICON_FA_WRENCH, "Mods & Cheats", enabled_cheats ? cheat_badge.c_str() : nullptr, has_game))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
#ifdef __SWITCH__
          OpenNXCheatManagerModal(System::GetGameSerial(), System::GetGameTitle(), System::GetGameTitle(), true);
#else
          s_current_main_window = MainWindowType::None;
          DoCheatsMenu();
#endif
        }
        if (qbtn(ICON_FA_TROPHY, "Achievements & Trophies", nullptr, Achievements::HasAchievementsOrLeaderboards()))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          if (!Achievements::HasLeaderboards())
            OpenAchievementsWindow();
          else
            OpenPauseSubMenu(PauseSubMenu::Achievements);
        }
        const bool ui_muted = !Host::GetBaseBoolSettingValue("NXAudio", "MusicEnabled", true) &&
                              !Host::GetBaseBoolSettingValue("NXAudio", "SfxEnabled", true);
        const TinyString ui_audio_badge = ui_muted
          ? TinyString("Muted")
          : TinyString::from_format("UI {}%", std::clamp(Host::GetBaseIntSettingValue("NXAudio", "SfxVolume", 65), 0, 100));
        if (qbtn(ICON_FA_VOLUME_UP, "Audio & Volume", ui_audio_badge.c_str()))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          OpenPauseSubMenu(PauseSubMenu::Audio);
        }
        if (qbtn(ICON_FA_COMPACT_DISC, "More Tools...", nullptr, has_game))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          OpenPauseSubMenu(PauseSubMenu::More);
        }
        qdiv();
        if (qbtn(ICON_FA_POWER_OFF, "Exit Game"))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          if (!has_game) DoShutdown(false);
          else OpenPauseSubMenu(PauseSubMenu::Exit);
        }
      }
      break;

      case PauseSubMenu::More:
      {
        if (qbtn(ICON_FA_UNDO, "Back to Quick Menu", nullptr, true, true) || (!q_blocked && WantsToCloseMenu()))
          OpenPauseSubMenu(PauseSubMenu::None);
        if (qbtn(ICON_PF_SOUND, "Audio Settings", nullptr, has_game))
        {
          SwitchToGameSettings();
          s_settings_page = SettingsPage::Audio;
        }
        if (qbtn(ICON_FA_GAMEPAD, "Controllers & Multiplayer"))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
          SwitchToSettings();
          s_settings_page = SettingsPage::Controller;
        }
        if (qbtn(ICON_FA_COMPACT_DISC, "Change Disc"))
        {
          s_current_main_window = MainWindowType::None;
          DoChangeDisc();
        }
        if (qbtn(ICON_FA_FAST_FORWARD, "Toggle Fast Forward"))
        {
          ClosePauseMenu();
          DoToggleFastForward();
        }
        if (qbtn(ICON_FA_FROWN_OPEN, "Cheat List", nullptr, !serial.empty() && g_settings.enable_cheats))
        {
#ifdef __SWITCH__
          OpenNXCheatManagerModal(System::GetGameSerial(), System::GetGameTitle(), System::GetGameTitle(), true);
#else
          s_current_main_window = MainWindowType::None;
          DoCheatsMenu();
#endif
        }
        if (qbtn(ICON_FA_GAMEPAD, "Toggle Analog"))
        {
          ClosePauseMenu();
          DoToggleAnalogMode();
        }
        if (qbtn(ICON_FA_CAMERA, "Save Screenshot"))
        {
          System::SaveScreenshot();
          ClosePauseMenu();
        }
        if (qbtn(ICON_FA_COG, "Global Settings"))
          SwitchToSettings();
      }
      break;

      case PauseSubMenu::Exit:
      {
        if (qbtn(ICON_FA_UNDO, "Back to Quick Menu", nullptr, true, true) || (!q_blocked && WantsToCloseMenu()))
          OpenPauseSubMenu(PauseSubMenu::None);
        if (qbtn(ICON_FA_SYNC, "Reset System"))
        {
          ClosePauseMenu();
          DoReset();
        }
        if (qbtn(ICON_FA_SAVE, "Exit and Save State"))
          DoShutdown(true);
        if (qbtn(ICON_FA_POWER_OFF, "Exit Without Saving"))
          DoShutdown(false);
      }
      break;

      case PauseSubMenu::Audio:
      {
        SettingsInterface* base = Host::Internal::GetBaseSettingsLayer();
        if (qbtn(ICON_FA_UNDO, "Back to Quick Menu", nullptr, true, true) || (!q_blocked && WantsToCloseMenu()))
          OpenPauseSubMenu(PauseSubMenu::None);

        auto qheading = [&](const char* txt) {
          const ImVec2 p = ImGui::GetCursorScreenPos();
          ImGui::Dummy(ImVec2(item_w, LayoutScale(20)));
          wdl->AddText(g_medium_font, LayoutScale(13.0f),
                       ImVec2(std::floor(p.x + LayoutScale(12) + 0.5f), std::floor(p.y + LayoutScale(4) + 0.5f)),
                       ink(UIDisabledColor), txt);
        };

        auto qslider = [&](const char* icon, const char* label, s32* val, bool muted, auto&& on_change, auto&& on_toggle_mute) {
          ImGui::PushID(label);
          const ImVec2 p = ImGui::GetCursorScreenPos();
          const float sh = LayoutScale(46.0f);
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
          ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
          ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
          const bool pressed = ImGui::Button("##qsl", ImVec2(item_w, sh));
          const ImGuiID sl_id = ImGui::GetItemID();
          if (pressed)
            ImGui::SetFocusID(sl_id, ImGui::GetCurrentWindow());
          const bool focused = ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
          ImGui::PopStyleColor(3);
          ImGui::PopID();

          if (focused)
            wdl->AddRectFilled(p, p + ImVec2(item_w, sh), ink(UIPrimaryLightColor), LayoutScale(8));
          const ImVec4 tc = focused ? UIPrimaryTextColor : UIBackgroundTextColor;
          const TinyString vt = muted ? TinyString("Muted") : TinyString::from_format("{}%", *val);
          const ImVec2 vs = g_medium_font->CalcTextSizeA(LayoutScale(13.5f), FLT_MAX, 0.0f, vt.c_str());
          wdl->AddText(g_medium_font, LayoutScale(14.5f), ImVec2(p.x + LayoutScale(14), p.y + LayoutScale(6)), ink(tc), icon);
          wdl->AddText(g_medium_font, LayoutScale(14.5f), ImVec2(p.x + LayoutScale(40), p.y + LayoutScale(6)), ink(tc), label);
          const ImVec2 vp_max(p.x + item_w - LayoutScale(10), p.y + LayoutScale(24));
          const ImVec2 vp_min(vp_max.x - vs.x - LayoutScale(16), p.y + LayoutScale(5));
          wdl->AddRectFilled(vp_min, vp_max, ink(UIPrimaryDarkColor), (vp_max.y - vp_min.y) * 0.5f);
          wdl->AddText(g_medium_font, LayoutScale(13.0f),
                       ImVec2(std::floor((vp_min.x + vp_max.x - vs.x) * 0.5f + 0.5f),
                              std::floor((vp_min.y + vp_max.y - vs.y) * 0.5f + 0.5f)),
                       ink(muted ? UIDisabledColor : tc), vt.c_str());

          const ImRect track_rect(ImVec2(p.x + LayoutScale(14), p.y + LayoutScale(31)),
                                  ImVec2(p.x + item_w - LayoutScale(14), p.y + LayoutScale(37)));
          const ImRect hit_rect(ImVec2(p.x, p.y + LayoutScale(20)), ImVec2(p.x + item_w, p.y + sh + LayoutScale(4)));
          const bool changed = ImGuiFullscreen::DrawModernSliderInt(
            sl_id, track_rect, hit_rect, val, 0, 100, 5, focused && !q_blocked, !q_blocked, muted,
            !q_blocked, false, ImGuiFullscreen::SliderVisualStyle::CompactPanel);
          if (changed)
            on_change(*val);
          else if (pressed && !q_blocked)
            on_toggle_mute();
        };

        if (base)
        {
          qheading("INTERFACE AUDIO (GLOBAL)");
          bool m_on = base->GetBoolValue("NXAudio", "MusicEnabled", true);
          s32 m_vol = std::clamp(base->GetIntValue("NXAudio", "MusicVolume", 50), 0, 100);
          if (qbtn(ICON_FA_HEADPHONES, "Dashboard Music", m_on ? "On" : "Muted"))
          {
            m_on = !m_on;
            base->SetBoolValue("NXAudio", "MusicEnabled", m_on);
            SetSettingsChanged(base);
            ApplyNXAudioSettings(base);
          }
          qslider(ICON_FA_VOLUME_DOWN, "Music Volume", &m_vol, !m_on || m_vol == 0,
                  [&](s32 v) {
                    base->SetIntValue("NXAudio", "MusicVolume", v);
                    if (v > 0 && !m_on) { m_on = true; base->SetBoolValue("NXAudio", "MusicEnabled", true); }
                    SetSettingsChanged(base);
                    ApplyNXAudioSettings(base);
                  },
                  [&]() {
                    m_on = !m_on;
                    base->SetBoolValue("NXAudio", "MusicEnabled", m_on);
                    SetSettingsChanged(base);
                    ApplyNXAudioSettings(base);
                  });

          bool s_on = base->GetBoolValue("NXAudio", "SfxEnabled", true);
          s32 s_vol = std::clamp(base->GetIntValue("NXAudio", "SfxVolume", 65), 0, 100);
          if (qbtn(ICON_FA_VOLUME_UP, "Navigation Sounds", s_on ? "On" : "Muted"))
          {
            s_on = !s_on;
            base->SetBoolValue("NXAudio", "SfxEnabled", s_on);
            SetSettingsChanged(base);
            ApplyNXAudioSettings(base);
            SwitchUIAudio::PlaySfx(s_on ? SwitchUIAudio::Sfx::ToggleOn : SwitchUIAudio::Sfx::ToggleOff);
          }
          qslider(ICON_FA_VOLUME_UP, "Nav Sound Volume", &s_vol, !s_on || s_vol == 0,
                  [&](s32 v) {
                    base->SetIntValue("NXAudio", "SfxVolume", v);
                    if (v > 0 && !s_on) { s_on = true; base->SetBoolValue("NXAudio", "SfxEnabled", true); }
                    SetSettingsChanged(base);
                    ApplyNXAudioSettings(base);
                    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                  },
                  [&]() {
                    s_on = !s_on;
                    base->SetBoolValue("NXAudio", "SfxEnabled", s_on);
                    SetSettingsChanged(base);
                    ApplyNXAudioSettings(base);
                    if (s_on) SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                  });
        }

        qdiv();
        qheading("EMULATED GAME AUDIO");
        SettingsInterface* gsi = GetEditingSettingsInterface(false);
        if (gsi)
        {
          bool g_muted = GetEffectiveBoolSetting(gsi, "Audio", "OutputMuted", false);
          s32 g_vol = std::clamp(GetEffectiveIntSetting(gsi, "Audio", "OutputVolume", 100), 0, 100);
          qslider(ICON_FA_VOLUME_UP, "Game Volume", &g_vol, g_muted || g_vol == 0,
                  [&](s32 v) {
                    gsi->SetIntValue("Audio", "OutputVolume", v);
                    if (v > 0 && g_muted) { g_muted = false; gsi->SetBoolValue("Audio", "OutputMuted", false); }
                    SetSettingsChanged(gsi);
                  },
                  [&]() {
                    g_muted = !g_muted;
                    gsi->SetBoolValue("Audio", "OutputMuted", g_muted);
                    SetSettingsChanged(gsi);
                  });
          if (qbtn(ICON_FA_VOLUME_MUTE, "Mute Game Audio", g_muted ? "Muted" : "Off"))
          {
            g_muted = !g_muted;
            gsi->SetBoolValue("Audio", "OutputMuted", g_muted);
            SetSettingsChanged(gsi);
          }
        }
        if (qbtn(ICON_FA_SLIDERS_H, "Full Audio Settings...", nullptr, has_game))
        {
          SwitchToGameSettings();
          s_settings_page = SettingsPage::Audio;
        }
      }
      break;

      case PauseSubMenu::Achievements:
      {
        if (qbtn(ICON_FA_UNDO, "Back to Quick Menu", nullptr, true, true) || (!q_blocked && WantsToCloseMenu()))
          OpenPauseSubMenu(PauseSubMenu::None);
        if (qbtn(ICON_FA_TROPHY, "Achievements"))
          OpenAchievementsWindow();
        if (qbtn(ICON_FA_STOPWATCH, "Leaderboards"))
          OpenLeaderboardsWindow();
      }
      break;
    }
    flush_qdraws();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    EndFullscreenWindow();
  }

  Achievements::DrawPauseMenuOverlays();

  // Switch Quick Menu Footer with enlarged realistic controllers + official Kenney Switch prompts
  dl->AddLine(pt(28, 655), pt(1252, 655), ink(ImGuiFullscreen::ModAlpha(UIBackgroundLineColor, 0.65f)));
  DrawSwitchControllersBar(dl, 32.0f);
  if (anniversary)
    ImGuiFullscreen::DrawAnniversaryStripes(dl, pt(1174, 656), LayoutScale(64));
  const bool swapped = std::strcmp(ConfirmKeyIcon(), ICON_PF_BUTTON_B) == 0;
  const NXUIAssets::PromptIcon confirm_ic = swapped ? NXUIAssets::PromptIcon::B : NXUIAssets::PromptIcon::A;
  const NXUIAssets::PromptIcon cancel_ic = swapped ? NXUIAssets::PromptIcon::A : NXUIAssets::PromptIcon::B;
  const std::array<NXUIAssets::PromptItem, 4> qprompts = {{
    {NXUIAssets::PromptIcon::Y, "Controls"},
    {NXUIAssets::PromptIcon::X, "Options"},
    {cancel_ic, "Back"},
    {confirm_ic, "Confirm"},
  }};
  DrawSwitchQuickFooter(dl, qprompts);

  if (!q_blocked)
  {
    if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false))
    {
      if (has_game) { SwitchToGameSettings(); s_settings_page = SettingsPage::Controller; }
      else { SwitchToSettings(); s_settings_page = SettingsPage::Controller; }
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false))
    {
      OpenPauseSubMenu(s_current_pause_submenu == PauseSubMenu::More ? PauseSubMenu::None : PauseSubMenu::More);
    }
  }
}
#else
void FullscreenUI::DrawPauseMenu()
{
  SmallString buffer;

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const ImVec2 display_size(ImGui::GetIO().DisplaySize);
  const ImU32 text_color = ImGui::GetColorU32(UIBackgroundTextColor) | IM_COL32_A_MASK;
  dl->AddRectFilled(ImVec2(0.0f, 0.0f), display_size,
                    (ImGui::GetColorU32(UIBackgroundColor) & ~IM_COL32_A_MASK) | (200 << IM_COL32_A_SHIFT));

  // title info
  {
    const std::string& title = System::GetGameTitle();
    const std::string& serial = System::GetGameSerial();

    if (!serial.empty())
      buffer.format("{} - ", serial);
    buffer.append(Path::GetFileName(System::GetDiscPath()));

    const float image_width = 60.0f;
    const float image_height = 60.0f;

    const ImVec2 title_size(
      g_large_font->CalcTextSizeA(g_large_font->FontSize, std::numeric_limits<float>::max(), -1.0f, title.c_str()));
    const ImVec2 subtitle_size(
      g_medium_font->CalcTextSizeA(g_medium_font->FontSize, std::numeric_limits<float>::max(), -1.0f, buffer.c_str()));

    ImVec2 title_pos(display_size.x - LayoutScale(10.0f + image_width + 20.0f) - title_size.x,
                     display_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT) - LayoutScale(10.0f + image_height));
    ImVec2 subtitle_pos(display_size.x - LayoutScale(10.0f + image_width + 20.0f) - subtitle_size.x,
                        title_pos.y + g_large_font->FontSize + LayoutScale(4.0f));

    float rp_height = 0.0f;
    {
      const auto lock = Achievements::GetLock();
      const std::string& rp = Achievements::IsActive() ? Achievements::GetRichPresenceString() : std::string();

      if (!rp.empty())
      {
        const float wrap_width = LayoutScale(350.0f);
        const ImVec2 rp_size = g_medium_font->CalcTextSizeA(g_medium_font->FontSize, std::numeric_limits<float>::max(),
                                                            wrap_width, rp.data(), rp.data() + rp.length());

        // Add a small extra gap if any Rich Presence is displayed
        rp_height = rp_size.y - g_medium_font->FontSize + LayoutScale(2.0f);

        const ImVec2 rp_pos(display_size.x - LayoutScale(20.0f + 50.0f + 20.0f) - rp_size.x,
                            subtitle_pos.y + g_medium_font->FontSize + LayoutScale(4.0f) - rp_height);

        title_pos.y -= rp_height;
        subtitle_pos.y -= rp_height;

        DrawShadowedText(dl, g_medium_font, rp_pos, text_color, rp.data(), rp.data() + rp.length(), wrap_width);
      }
    }

    DrawShadowedText(dl, g_large_font, title_pos, text_color, title.c_str());
    DrawShadowedText(dl, g_medium_font, subtitle_pos, text_color, buffer.c_str());

    GPUTexture* const cover = GetCoverForCurrentGame();
    const ImVec2 image_min(display_size.x - LayoutScale(10.0f + image_width),
                           display_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT) - LayoutScale(10.0f + image_height) -
                             rp_height);
    const ImVec2 image_max(image_min.x + LayoutScale(image_width), image_min.y + LayoutScale(image_height) + rp_height);
    const ImRect image_rect(CenterImage(ImRect(image_min, image_max), ImVec2(static_cast<float>(cover->GetWidth()),
                                                                             static_cast<float>(cover->GetHeight()))));
    dl->AddImage(cover, image_rect.Min, image_rect.Max);
  }

  // current time / play time
  {
    buffer.format("{:%X}", fmt::localtime(std::time(nullptr)));

    const ImVec2 time_size(g_large_font->CalcTextSizeA(g_large_font->FontSize, std::numeric_limits<float>::max(), -1.0f,
                                                       buffer.c_str(), buffer.end_ptr()));
    const ImVec2 time_pos(display_size.x - LayoutScale(10.0f) - time_size.x, LayoutScale(10.0f));
    DrawShadowedText(dl, g_large_font, time_pos, text_color, buffer.c_str(), buffer.end_ptr());

    const std::string& serial = System::GetGameSerial();
    if (!serial.empty())
    {
      const std::time_t cached_played_time = GameList::GetCachedPlayedTimeForSerial(serial);
      const std::time_t session_time = static_cast<std::time_t>(System::GetSessionPlayedTime());

      buffer.format(FSUI_FSTR("Session: {}"), GameList::FormatTimespan(session_time, true));
      const ImVec2 session_size(g_medium_font->CalcTextSizeA(g_medium_font->FontSize, std::numeric_limits<float>::max(),
                                                             -1.0f, buffer.c_str(), buffer.end_ptr()));
      const ImVec2 session_pos(display_size.x - LayoutScale(10.0f) - session_size.x,
                               time_pos.y + g_large_font->FontSize + LayoutScale(4.0f));
      DrawShadowedText(dl, g_medium_font, session_pos, text_color, buffer.c_str(), buffer.end_ptr());

      buffer.format(FSUI_FSTR("All Time: {}"), GameList::FormatTimespan(cached_played_time + session_time, true));
      const ImVec2 total_size(g_medium_font->CalcTextSizeA(g_medium_font->FontSize, std::numeric_limits<float>::max(),
                                                           -1.0f, buffer.c_str(), buffer.end_ptr()));
      const ImVec2 total_pos(display_size.x - LayoutScale(10.0f) - total_size.x,
                             session_pos.y + g_medium_font->FontSize + LayoutScale(4.0f));
      DrawShadowedText(dl, g_medium_font, total_pos, text_color, buffer.c_str(), buffer.end_ptr());
    }
  }

  const ImVec2 window_size(LayoutScale(500.0f, LAYOUT_SCREEN_HEIGHT));
  const ImVec2 window_pos(0.0f, display_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT) - window_size.y);

  if (BeginFullscreenWindow(window_pos, window_size, "pause_menu", ImVec4(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, 10.0f,
                            ImGuiWindowFlags_NoBackground))
  {
    static constexpr u32 submenu_item_count[] = {
#ifdef __SWITCH__
      12, // None
#else
      12, // None
#endif
      4,  // Exit
      3,  // Achievements
#ifdef __SWITCH__
      6,  // More
#endif
    };

    const bool just_focused = ResetFocusHere();
    BeginMenuButtons(submenu_item_count[static_cast<u32>(s_current_pause_submenu)], 1.0f,
                     ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING, ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING,
                     ImGuiFullscreen::LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);

    switch (s_current_pause_submenu)
    {
      case PauseSubMenu::None:
      {
        // NOTE: Menu close must come first, because otherwise VM destruction options will race.
        const bool has_game = System::IsValid() && !System::GetGameSerial().empty();

        if (just_focused)
          ImGui::SetFocusID(ImGui::GetID(FSUI_ICONSTR(ICON_FA_PLAY, "Resume Game")), ImGui::GetCurrentWindow());

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_PLAY, "Resume Game"), false) || WantsToCloseMenu())
          ClosePauseMenu();



#ifndef __SWITCH__
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_FAST_FORWARD, "Toggle Fast Forward"), false))
        {
          ClosePauseMenu();
          DoToggleFastForward();
        }

#endif
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_UNDO, "Load State"), false, has_game))
        {
          if (OpenSaveStateSelector(true))
            s_current_main_window = MainWindowType::None;
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_DOWNLOAD, "Save State"), false, has_game))
        {
          if (OpenSaveStateSelector(false))
            s_current_main_window = MainWindowType::None;
        }

#ifdef __SWITCH__
        if (ActiveButton(ICON_FA_TV " Quick Graphics", false, has_game))
        {
          SwitchToGameSettings();
          s_nx_quick_graphics=true;
          s_settings_page = SettingsPage::Display;
        }
        if (ActiveButton(ICON_PF_SOUND " Audio", false, has_game))
        {
          SwitchToGameSettings();
          s_settings_page = SettingsPage::Audio;
        }
        if (ActiveButton(ICON_FA_GAMEPAD " Connect Controllers", false))
          Host::RunOnCPUThread([](){SwitchInputSource::ConnectControllers(true);});
#endif
#ifndef __SWITCH__
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_FROWN_OPEN, "Cheat List"), false,
                         !System::GetGameSerial().empty() && g_settings.enable_cheats))
        {
          s_current_main_window = MainWindowType::None;
          DoCheatsMenu();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_GAMEPAD, "Toggle Analog"), false))
        {
          ClosePauseMenu();
          DoToggleAnalogMode();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_WRENCH, "Game Properties"), false, has_game))
        {
          SwitchToGameSettings();
        }

#endif
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_TROPHY, "Achievements"), false,
                         Achievements::HasAchievementsOrLeaderboards()))
        {
          // skip second menu and go straight to cheevos if there's no lbs
          if (!Achievements::HasLeaderboards())
            OpenAchievementsWindow();
          else
            OpenPauseSubMenu(PauseSubMenu::Achievements);
        }

#ifndef __SWITCH__
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_CAMERA, "Save Screenshot"), false))
        {
          System::SaveScreenshot();
          ClosePauseMenu();
        }

#endif
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Change Disc"), false))
        {
          s_current_main_window = MainWindowType::None;
          DoChangeDisc();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_SLIDERS_H, "Settings"), false))
          SwitchToSettings();

#ifdef __SWITCH__
        if (ActiveButton(ICON_FA_ELLIPSIS_H " More actions", false))
          OpenPauseSubMenu(PauseSubMenu::More);
        if (ActiveButton(ICON_FA_SYNC " Restart Game", false))
          ImGuiFullscreen::OpenConfirmMessageDialog("Restart Game","Restart the running PlayStation game?",[](bool yes) {
            if(yes) {ClosePauseMenu();DoReset();}
          });
#endif
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_POWER_OFF, "Close Game"), false))
        {
          // skip submenu when we can't save anyway
          if (!has_game)
            DoShutdown(false);
          else
            OpenPauseSubMenu(PauseSubMenu::Exit);
        }
      }
      break;

#ifdef __SWITCH__
      case PauseSubMenu::More:
      {
        const bool has_game=System::IsValid() && !System::GetGameSerial().empty();
        if(ActiveButton(ICON_FA_BACKWARD " Back to pause menu",false) || WantsToCloseMenu())
          OpenPauseSubMenu(PauseSubMenu::None);
        if (ActiveButton(FSUI_ICONSTR(ICON_FA_FAST_FORWARD, "Toggle Fast Forward"), false))
        {
          ClosePauseMenu();
          DoToggleFastForward();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_FROWN_OPEN, "Cheat List"), false,
                         !System::GetGameSerial().empty() && g_settings.enable_cheats))
        {
          s_current_main_window = MainWindowType::None;
          DoCheatsMenu();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_GAMEPAD, "Toggle Analog"), false))
        {
          ClosePauseMenu();
          DoToggleAnalogMode();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_WRENCH, "Game Properties"), false, has_game))
        {
          SwitchToGameSettings();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_CAMERA, "Save Screenshot"), false))
        {
          System::SaveScreenshot();
          ClosePauseMenu();
        }

      }
      break;
#endif
      case PauseSubMenu::Exit:
      {
        if (just_focused)
        {
          ImGui::SetFocusID(ImGui::GetID(FSUI_ICONSTR(ICON_FA_POWER_OFF, "Exit Without Saving")),
                            ImGui::GetCurrentWindow());
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_BACKWARD, "Back To Pause Menu"), false) || WantsToCloseMenu())
          OpenPauseSubMenu(PauseSubMenu::None);

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_SYNC, "Reset System"), false))
        {
          ClosePauseMenu();
          DoReset();
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_SAVE, "Exit And Save State"), false))
          DoShutdown(true);

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_POWER_OFF, "Exit Without Saving"), false))
          DoShutdown(false);
      }
      break;

      case PauseSubMenu::Achievements:
      {
        if (just_focused)
        {
          ImGui::SetFocusID(ImGui::GetID(FSUI_ICONSTR(ICON_FA_BACKWARD, "Back To Pause Menu")),
                            ImGui::GetCurrentWindow());
        }

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_BACKWARD, "Back To Pause Menu"), false) || WantsToCloseMenu())
          OpenPauseSubMenu(PauseSubMenu::None);

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_TROPHY, "Achievements"), false))
          OpenAchievementsWindow();

        if (ActiveButton(FSUI_ICONSTR(ICON_FA_STOPWATCH, "Leaderboards"), false))
          OpenLeaderboardsWindow();
      }
      break;
    }

    EndMenuButtons();

    EndFullscreenWindow();
  }

  Achievements::DrawPauseMenuOverlays();

  if (IsGamepadInputSource())
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_XBOX_DPAD_UP_DOWN, FSUI_VSTR("Change Selection")),
                                       std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Select")),
                                       std::make_pair(CancelKeyIcon(), FSUI_VSTR("Return To Game"))});
  }
  else
  {
    SetFullscreenFooterText(std::array{
      std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN, FSUI_VSTR("Change Selection")),
      std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")), std::make_pair(ICON_PF_ESC, FSUI_VSTR("Return To Game"))});
  }
}
#endif

void FullscreenUI::InitializePlaceholderSaveStateListEntry(SaveStateListEntry* li, const std::string& serial, s32 slot,
                                                           bool global)
{
  li->title = (global || slot > 0) ? fmt::format(global ? FSUI_FSTR("Global Slot {0}##global_slot_{0}") :
                                                          FSUI_FSTR("Game Slot {0}##game_slot_{0}"),
                                                 slot) :
                                     FSUI_STR("Quick Save");
  li->summary = FSUI_STR("No save present in this slot.");
  li->path = {};
  li->timestamp = 0;
  li->slot = slot;
  li->preview_texture = {};
  li->global = global;
}

bool FullscreenUI::InitializeSaveStateListEntryFromSerial(SaveStateListEntry* li, const std::string& serial, s32 slot,
                                                          bool global)
{
  const std::string path =
    (global ? System::GetGlobalSaveStateFileName(slot) : System::GetGameSaveStateFileName(serial, slot));
  if (!InitializeSaveStateListEntryFromPath(li, path.c_str(), slot, global))
  {
    InitializePlaceholderSaveStateListEntry(li, serial, slot, global);
    return false;
  }

  return true;
}

bool FullscreenUI::InitializeSaveStateListEntryFromPath(SaveStateListEntry* li, std::string path, s32 slot, bool global)
{
  std::optional<ExtendedSaveStateInfo> ssi(System::GetExtendedSaveStateInfo(path.c_str()));
  if (!ssi.has_value())
    return false;

  if (global)
  {
    li->title = fmt::format(FSUI_FSTR("Global Slot {0} - {1}##global_slot_{0}"), slot, ssi->serial);
  }
  else
  {
    li->title = (slot > 0) ? fmt::format(FSUI_FSTR("Game Slot {0}##game_slot_{0}"), slot) : FSUI_STR("Game Quick Save");
  }

  li->summary = fmt::format(FSUI_FSTR("Saved {:%c}"), fmt::localtime(ssi->timestamp));
  li->timestamp = ssi->timestamp;
  li->slot = slot;
  li->path = std::move(path);
  li->global = global;

  PopulateSaveStateScreenshot(li, &ssi.value());
  return true;
}

void FullscreenUI::PopulateSaveStateScreenshot(SaveStateListEntry* li, const ExtendedSaveStateInfo* ssi)
{
  li->preview_texture.reset();
  if (ssi && !ssi->screenshot_data.empty())
  {
    li->preview_texture = g_gpu_device->FetchTexture(ssi->screenshot_width, ssi->screenshot_height, 1, 1, 1,
                                                     GPUTexture::Type::Texture, GPUTexture::Format::RGBA8,
                                                     ssi->screenshot_data.data(), sizeof(u32) * ssi->screenshot_width);
  }
  else
  {
    li->preview_texture = g_gpu_device->FetchTexture(
      Resources::PLACEHOLDER_ICON_WIDTH, Resources::PLACEHOLDER_ICON_HEIGHT, 1, 1, 1, GPUTexture::Type::Texture,
      GPUTexture::Format::RGBA8, Resources::PLACEHOLDER_ICON_DATA, sizeof(u32) * Resources::PLACEHOLDER_ICON_WIDTH);
  }

  if (!li->preview_texture)
    Log_ErrorPrintf("Failed to upload save state image to GPU");
}

void FullscreenUI::ClearSaveStateEntryList()
{
  for (SaveStateListEntry& entry : s_save_state_selector_slots)
  {
    if (entry.preview_texture)
      g_gpu_device->RecycleTexture(std::move(entry.preview_texture));
  }
  s_save_state_selector_slots.clear();
}

u32 FullscreenUI::PopulateSaveStateListEntries(const std::string& title, const std::string& serial)
{
  ClearSaveStateEntryList();

  if (s_save_state_selector_loading)
  {
    std::optional<ExtendedSaveStateInfo> ssi = System::GetUndoSaveStateInfo();
    if (ssi)
    {
      SaveStateListEntry li;
      PopulateSaveStateScreenshot(&li, &ssi.value());
      li.title = FSUI_STR("Undo Load State");
      li.summary = FSUI_STR("Restores the state of the system prior to the last state loaded.");
      s_save_state_selector_slots.push_back(std::move(li));
    }
  }

  if (!serial.empty())
  {
    for (s32 i = 1; i <= System::PER_GAME_SAVE_STATE_SLOTS; i++)
    {
      SaveStateListEntry li;
      if (InitializeSaveStateListEntryFromSerial(&li, serial, i, false) || !s_save_state_selector_loading)
        s_save_state_selector_slots.push_back(std::move(li));
    }
  }

  for (s32 i = 1; i <= System::GLOBAL_SAVE_STATE_SLOTS; i++)
  {
    SaveStateListEntry li;
    if (InitializeSaveStateListEntryFromSerial(&li, serial, i, true) || !s_save_state_selector_loading)
      s_save_state_selector_slots.push_back(std::move(li));
  }

  return static_cast<u32>(s_save_state_selector_slots.size());
}

bool FullscreenUI::OpenLoadStateSelectorForGame(const std::string& game_path)
{
  auto lock = GameList::GetLock();
  const GameList::Entry* entry = GameList::GetEntryForPath(game_path.c_str());
  if (entry)
  {
    s_save_state_selector_loading = true;
    if (PopulateSaveStateListEntries(entry->title.c_str(), entry->serial.c_str()) > 0)
    {
      s_save_state_selector_open = true;
      s_save_state_selector_resuming = false;
      s_save_state_selector_game_path = game_path;
      return true;
    }
  }

  ShowToast({}, FSUI_STR("No save states found."), 5.0f);
  return false;
}

bool FullscreenUI::OpenSaveStateSelector(bool is_loading)
{
  s_save_state_selector_game_path = {};
  s_save_state_selector_loading = is_loading;
  s_save_state_selector_resuming = false;
  if (PopulateSaveStateListEntries(System::GetGameTitle().c_str(), System::GetGameSerial().c_str()) > 0)
  {
    s_save_state_selector_open = true;
    return true;
  }

  ShowToast({}, FSUI_STR("No save states found."), 5.0f);
  return false;
}

void FullscreenUI::CloseSaveStateSelector()
{
  ClearSaveStateEntryList();
  s_save_state_selector_open = false;
  s_save_state_selector_loading = false;
  s_save_state_selector_resuming = false;
  s_save_state_selector_game_path = {};
}

void FullscreenUI::DrawSaveStateSelector(bool is_loading)
{
  ImGuiIO& io = ImGui::GetIO();

  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
  ImGui::SetNextWindowSize(io.DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT));

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);

  const char* window_title = is_loading ? FSUI_CSTR("Load State") : FSUI_CSTR("Save State");
  ImGui::OpenPopup(window_title);

#ifdef __SWITCH__
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, s_theme == NXTheme::Dark ? ImVec4(0.03f, 0.05f, 0.10f, 0.62f)
                                                                            : ImVec4(0.08f, 0.12f, 0.20f, 0.38f));
#endif
  bool is_open = true;
  const bool valid =
    ImGui::BeginPopupModal(window_title, &is_open,
                           ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground);
  if (!valid || !is_open)
  {
    if (valid)
      ImGui::EndPopup();
#ifdef __SWITCH__
    ImGui::PopStyleColor();
#endif
    ImGui::PopStyleVar(5);
    if (!is_open)
    {
      CloseSaveStateSelector();
      ReturnToPreviousWindow();
    }
    return;
  }

#ifdef __SWITCH__
  const ImVec2 card_min = LayoutScale(48.0f, 34.0f);
  const ImVec2 card_max = io.DisplaySize - LayoutScale(48.0f, 80.0f);
  const ImVec2 card_sz = card_max - card_min;
  const float heading_h = LayoutScale(66.0f);
  ImDrawList* bgdl = ImGui::GetWindowDrawList();
  bgdl->AddRectFilled(card_min, card_max, ImGui::GetColorU32(ImGuiFullscreen::UIPopupBackgroundColor), LayoutScale(18.0f));
  bgdl->AddRect(card_min, card_max, ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(18.0f), 0, LayoutScale(1.2f));
  bgdl->AddLine(ImVec2(card_min.x + LayoutScale(24.0f), card_min.y + heading_h),
                ImVec2(card_max.x - LayoutScale(24.0f), card_min.y + heading_h),
                ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(1.0f));

  ImGui::SetCursorScreenPos(card_min + LayoutScale(24.0f, 18.0f));
  ImGui::PushFont(g_large_font);
  ImGui::TextColored(UIPrimaryTextColor, "%s  %s", is_loading ? ICON_FA_CLOCK : ICON_FA_SAVE, window_title);
  ImGui::PopFont();
  const ImVec2 back_sz = LayoutScale(106.0f, 36.0f);
  const ImVec2 back_pos(card_max.x - LayoutScale(24.0f) - back_sz.x, card_min.y + LayoutScale(15.0f));
  ImGui::SetCursorScreenPos(back_pos);
  ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
  if (ImGui::InvisibleButton("##ss_back", back_sz))
  {
    CloseSaveStateSelector();
    ReturnToPreviousWindow();
  }
  const bool back_hov = ImGui::IsItemHovered();
  ImGui::PopItemFlag();
  bgdl->AddRectFilled(back_pos, back_pos + back_sz,
                      ImGui::GetColorU32(back_hov ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(10.0f));
  bgdl->AddRect(back_pos, back_pos + back_sz,
                ImGui::GetColorU32(back_hov ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(10.0f), 0,
                LayoutScale(1.2f));
  const char* blbl = ICON_FA_UNDO "  Back";
  const ImVec2 bsz = g_medium_font->CalcTextSizeA(LayoutScale(16.0f), FLT_MAX, 0.0f, blbl);
  bgdl->AddText(g_medium_font, LayoutScale(16.0f),
                ImVec2(back_pos.x + (back_sz.x - bsz.x) * 0.5f, back_pos.y + (back_sz.y - bsz.y) * 0.5f),
                ImGui::GetColorU32(UIPrimaryTextColor), blbl);

  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
  ImGui::SetCursorScreenPos(ImVec2(card_min.x + LayoutScale(16.0f), card_min.y + heading_h + LayoutScale(12.0f)));
  const ImVec2 list_sz(card_sz.x - LayoutScale(32.0f), card_sz.y - heading_h - LayoutScale(24.0f));
#else
  ImVec2 heading_size = ImVec2(
    io.DisplaySize.x, LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f + 2.0f));

  ImGui::PushStyleColor(ImGuiCol_ChildBg, ModAlpha(UIPrimaryColor, 0.9f));

  if (ImGui::BeginChild("state_titlebar", heading_size, false, ImGuiWindowFlags_NavFlattened))
  {
    BeginNavBar();
    if (NavButton(ICON_FA_BACKWARD, true, true))
    {
      CloseSaveStateSelector();
      ReturnToPreviousWindow();
    }

    NavTitle(is_loading ? FSUI_CSTR("Load State") : FSUI_CSTR("Save State"));
    EndNavBar();
    ImGui::EndChild();
  }

  ImGui::PopStyleColor();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ModAlpha(UIBackgroundColor, 0.9f));
  ImGui::SetCursorPos(ImVec2(0.0f, heading_size.y));
  const ImVec2 list_sz(io.DisplaySize.x, io.DisplaySize.y - LayoutScale(LAYOUT_FOOTER_HEIGHT) - heading_size.y);
#endif

  bool closed = false;
  bool close_handled = false;
  if (s_save_state_selector_open &&
      ImGui::BeginChild("state_list", list_sz, false, ImGuiWindowFlags_NavFlattened))
  {
    BeginMenuButtons();

    const ImGuiStyle& style = ImGui::GetStyle();

    const float title_spacing = LayoutScale(10.0f);
    const float summary_spacing = LayoutScale(4.0f);
    const float item_spacing = LayoutScale(20.0f);
    const float item_width_with_spacing = std::floor(LayoutScale(LAYOUT_SCREEN_WIDTH / 4.0f));
    const float item_width = item_width_with_spacing - item_spacing;
    const float image_width = item_width - (style.FramePadding.x * 2.0f);
    const float image_height = image_width / 1.33f;
    const ImVec2 image_size(image_width, image_height);
    const float item_height = (style.FramePadding.y * 2.0f) + image_height + title_spacing + g_large_font->FontSize +
                              summary_spacing + g_medium_font->FontSize;
    const ImVec2 item_size(item_width, item_height);
    const u32 grid_count_x = static_cast<u32>(std::floor(ImGui::GetWindowWidth() / item_width_with_spacing));
    const float start_x =
      (static_cast<float>(ImGui::GetWindowWidth()) - (item_width_with_spacing * static_cast<float>(grid_count_x))) *
      0.5f;

    u32 grid_x = 0;
    ImGui::SetCursorPos(ImVec2(start_x, 0.0f));
    for (u32 i = 0; i < s_save_state_selector_slots.size();)
    {
      if (i == 0)
        ResetFocusHere();

      const SaveStateListEntry& entry = s_save_state_selector_slots[i];
      if (static_cast<s32>(i) == s_save_state_selector_submenu_index)
      {
        // can't use a choice dialog here, because we're already in a modal...
        ImGuiFullscreen::PushResetLayout();
        ImGui::PushFont(g_large_font);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                            LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
        ImGui::PushStyleColor(ImGuiCol_TitleBg, UIPrimaryDarkColor);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, UIPrimaryColor);

        const float width = LayoutScale(600.0f);
        const float title_height =
          g_large_font->FontSize + ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetStyle().WindowPadding.y * 2.0f;
        const float height =
          title_height +
          LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + (LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f)) * 3.0f;
        ImGui::SetNextWindowSize(ImVec2(width, height));
        ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::OpenPopup(entry.title.c_str());

        bool removed = false;
        if (ImGui::BeginPopupModal(entry.title.c_str(), &is_open,
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
        {
          ImGui::PushStyleColor(ImGuiCol_Text, UIBackgroundTextColor);

          BeginMenuButtons();

          if (ActiveButton(is_loading ? FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Load State") :
                                        FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Save State"),
                           false, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
          {
            if (is_loading)
              DoLoadState(std::move(entry.path));
            else
              DoSaveState(entry.slot, entry.global);

            closed = true;
          }

          if (ActiveButton(FSUI_ICONSTR(ICON_FA_FOLDER_MINUS, "Delete Save"), false, true,
                           LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
          {
            if (!FileSystem::FileExists(entry.path.c_str()))
            {
              ShowToast({}, fmt::format(FSUI_FSTR("{} does not exist."), ImGuiFullscreen::RemoveHash(entry.title)));
              is_open = true;
            }
            else if (FileSystem::DeleteFile(entry.path.c_str()))
            {
              ShowToast({}, fmt::format(FSUI_FSTR("{} deleted."), ImGuiFullscreen::RemoveHash(entry.title)));
              s_save_state_selector_slots.erase(s_save_state_selector_slots.begin() + i);
              removed = true;

              if (s_save_state_selector_slots.empty())
                closed = true;
              else
                is_open = false;
            }
            else
            {
              ShowToast({}, fmt::format(FSUI_FSTR("Failed to delete {}."), ImGuiFullscreen::RemoveHash(entry.title)));
              is_open = false;
            }
          }

          if (ActiveButton(FSUI_ICONSTR(ICON_FA_WINDOW_CLOSE, "Close Menu"), false, true,
                           LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
          {
            is_open = false;
          }

          EndMenuButtons();

          ImGui::PopStyleColor();
          ImGui::EndPopup();
        }

        // don't let the back button flow through to the main window
        if (WantsToCloseMenu())
        {
          close_handled = true;
          is_open = false;
        }

        if (!is_open || closed)
        {
          s_save_state_selector_submenu_index = -1;
          if (!closed)
            QueueResetFocus();
        }

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(3);
        ImGui::PopFont();
        ImGuiFullscreen::PopResetLayout();

        if (removed)
          continue;
      }

      ImGuiWindow* window = ImGui::GetCurrentWindow();
      if (window->SkipItems)
      {
        i++;
        continue;
      }

      const ImGuiID id = window->GetID(static_cast<int>(i));
      const ImVec2 pos(window->DC.CursorPos);
      ImRect bb(pos, pos + item_size);
      ImGui::ItemSize(item_size);
      if (ImGui::ItemAdd(bb, id))
      {
        bool held;
        bool hovered;
        bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, 0);
#ifdef __SWITCH__
        ImDrawList* cdl = ImGui::GetWindowDrawList();
        const bool card_focus = hovered || ImGui::IsItemFocused();
        cdl->AddRectFilled(bb.Min, bb.Max,
                           ImGui::GetColorU32(card_focus ? UIPrimaryLightColor : UIPrimaryColor), LayoutScale(14.0f));
        cdl->AddRect(bb.Min, bb.Max,
                     ImGui::GetColorU32(card_focus ? UITextHighlightColor : UIPrimaryLineColor), LayoutScale(14.0f), 0,
                     LayoutScale(card_focus ? 2.4f : 1.0f));
#else
        if (hovered)
        {
          const ImU32 col = ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, 1.0f);

          const float t = std::min(static_cast<float>(std::abs(std::sin(ImGui::GetTime() * 0.75) * 1.1)), 1.0f);
          ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ImGuiCol_Border, t));

          ImGuiFullscreen::DrawMenuButtonFrame(bb.Min, bb.Max, col, true, 0.0f);

          ImGui::PopStyleColor();
        }
#endif

        bb.Min += style.FramePadding;
        bb.Max -= style.FramePadding;

        GPUTexture* const screenshot =
          entry.preview_texture ? entry.preview_texture.get() : GetPlaceholderTexture().get();
        const ImRect image_rect(
          CenterImage(ImRect(bb.Min, bb.Min + image_size),
                      ImVec2(static_cast<float>(screenshot->GetWidth()), static_cast<float>(screenshot->GetHeight()))));

#ifdef __SWITCH__
        ImGui::GetWindowDrawList()->AddImageRounded(screenshot, image_rect.Min, image_rect.Max, ImVec2(0.0f, 0.0f),
                                                    ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, 255), LayoutScale(9.0f));
#else
        ImGui::GetWindowDrawList()->AddImage(screenshot, image_rect.Min, image_rect.Max, ImVec2(0.0f, 0.0f),
                                             ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, 255));
#endif

        const ImVec2 title_pos(bb.Min.x, bb.Min.y + image_height + title_spacing);
        const ImRect title_bb(title_pos, ImVec2(bb.Max.x, title_pos.y + g_large_font->FontSize));
        ImGui::PushFont(g_large_font);
        ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, entry.title.c_str(), nullptr, nullptr, ImVec2(0.0f, 0.0f),
                                 &title_bb);
        ImGui::PopFont();

        if (!entry.summary.empty())
        {
          const ImVec2 summary_pos(bb.Min.x, title_pos.y + g_large_font->FontSize + summary_spacing);
          const ImRect summary_bb(summary_pos, ImVec2(bb.Max.x, summary_pos.y + g_medium_font->FontSize));
          ImGui::PushFont(g_medium_font);
          ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, entry.summary.c_str(), nullptr, nullptr,
                                   ImVec2(0.0f, 0.0f), &summary_bb);
          ImGui::PopFont();
        }

        if (pressed)
        {
          if (is_loading)
            DoLoadState(entry.path);
          else
            DoSaveState(entry.slot, entry.global);

          closed = true;
        }
        else if (hovered &&
                 (ImGui::IsItemClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false) ||
                  ImGui::IsKeyPressed(ImGuiKey_F1, false)))
        {
          s_save_state_selector_submenu_index = static_cast<s32>(i);
        }
      }

      grid_x++;
      if (grid_x == grid_count_x)
      {
        grid_x = 0;
        ImGui::SetCursorPosX(start_x);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + item_spacing);
      }
      else
      {
        ImGui::SameLine(start_x + static_cast<float>(grid_x) * (item_width + item_spacing));
      }

      i++;
    }

    EndMenuButtons();
    ImGui::EndChild();
  }

  ImGui::PopStyleColor();

  ImGui::EndPopup();
#ifdef __SWITCH__
  ImGui::PopStyleColor();
#endif
  ImGui::PopStyleVar(5);

  if (closed)
  {
    CloseSaveStateSelector();
    ReturnToMainWindow();
  }
  else if (!close_handled && WantsToCloseMenu())
  {
    CloseSaveStateSelector();
    ReturnToPreviousWindow();
  }
  else
  {
    if (IsGamepadInputSource())
    {
#ifdef __SWITCH__
      SetFullscreenFooterText(is_loading ? "D-Pad: Select   |   X: Options   |   A: Load State   |   B: Back"
                                         : "D-Pad: Select   |   X: Options   |   A: Save State   |   B: Back");
#else
      SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_XBOX_DPAD, FSUI_VSTR("Select State")),
                                         std::make_pair(ICON_TEXT_KEY, FSUI_VSTR("Delete State")),
                                         std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Load State")),
                                         std::make_pair(CancelKeyIcon(), FSUI_VSTR("Cancel"))});
#endif
    }
    else
    {
      SetFullscreenFooterText(std::array{
        std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN ICON_PF_ARROW_LEFT ICON_PF_ARROW_RIGHT,
                       FSUI_VSTR("Select State")),
        std::make_pair(ICON_PF_F1, FSUI_VSTR("Delete State")), std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Load State")),
        std::make_pair(ICON_PF_ESC, FSUI_VSTR("Cancel"))});
    }
  }
}

bool FullscreenUI::OpenLoadStateSelectorForGameResume(const GameList::Entry* entry)
{
  SaveStateListEntry slentry;
  if (!InitializeSaveStateListEntryFromSerial(&slentry, entry->serial, -1, false))
    return false;

  CloseSaveStateSelector();
  s_save_state_selector_slots.push_back(std::move(slentry));
  s_save_state_selector_game_path = entry->path;
  s_save_state_selector_loading = true;
  s_save_state_selector_open = true;
  s_save_state_selector_resuming = true;
  return true;
}

void FullscreenUI::DrawResumeStateSelector()
{
  ImGui::SetNextWindowSize(LayoutScale(760.0f, 0.0f));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::OpenPopup(FSUI_CSTR("Load Resume State"));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(16.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.2f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(24.0f, 20.0f));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGuiFullscreen::UIPopupBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
#ifdef __SWITCH__
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, s_theme == NXTheme::Dark ? ImVec4(0.03f, 0.05f, 0.10f, 0.60f)
                                                                            : ImVec4(0.08f, 0.12f, 0.20f, 0.36f));
#else
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.03f, 0.04f, 0.08f, 0.68f));
#endif

  bool is_open = true;
  if (ImGui::BeginPopupModal(FSUI_CSTR("Load Resume State"), &is_open,
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    const SaveStateListEntry& entry = s_save_state_selector_slots.front();
    SmallString time;
    TimeToPrintableString(&time, entry.timestamp);

    ImGui::TextColored(UIPrimaryTextColor, ICON_FA_CLOCK "  Resume Save State");
    ImGui::PushFont(g_medium_font);
    ImGui::TextColored(UIDisabledColor, "Saved %s  -  Load this state or start a clean boot?", time.c_str());
    ImGui::PopFont();
    {
      const ImVec2 lp = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddLine(ImVec2(lp.x, lp.y + LayoutScale(6.0f)),
                                          ImVec2(lp.x + ImGui::GetContentRegionAvail().x, lp.y + LayoutScale(6.0f)),
                                          ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(1.0f));
      ImGui::Dummy(ImVec2(0, LayoutScale(14.0f)));
    }

    const GPUTexture* image = entry.preview_texture ? entry.preview_texture.get() : GetPlaceholderTexture().get();
    const float image_height = LayoutScale(240.0f);
    const float max_w = ImGui::GetContentRegionAvail().x;
    const float raw_w = image_height * (static_cast<float>(image->GetWidth()) / static_cast<float>(std::max<u32>(1u, image->GetHeight())));
    const float image_width = std::min(raw_w, max_w);
    const ImVec2 pos(ImGui::GetCursorScreenPos() + ImVec2((max_w - image_width) * 0.5f, 0.0f));
    const ImRect image_bb(pos, pos + ImVec2(image_width, image_height));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImageRounded(
      static_cast<ImTextureID>(entry.preview_texture ? entry.preview_texture.get() : GetPlaceholderTexture().get()),
      image_bb.Min, image_bb.Max, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, LayoutScale(10.0f));
    dl->AddRect(image_bb.Min, image_bb.Max, ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(10.0f), 0,
                LayoutScale(1.2f));

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + image_height + LayoutScale(18.0f));

    BeginMenuButtons();
    ResetFocusHere();

    if (ActiveButton(FSUI_ICONSTR(ICON_FA_PLAY, "Load State"), false))
    {
      DoStartPath(s_save_state_selector_game_path, std::move(entry.path));
      is_open = false;
    }

    if (ActiveButton(FSUI_ICONSTR(ICON_FA_LIGHTBULB, "Clean Boot"), false))
    {
      DoStartPath(s_save_state_selector_game_path);
      is_open = false;
    }

    if (ActiveButton(FSUI_ICONSTR(ICON_FA_FOLDER_MINUS, "Delete State"), false))
    {
      if (FileSystem::DeleteFile(entry.path.c_str()))
      {
        DoStartPath(s_save_state_selector_game_path);
        is_open = false;
      }
      else
      {
        ShowToast(std::string(), FSUI_STR("Failed to delete save state."));
      }
    }

    if (ActiveButton(FSUI_ICONSTR(ICON_FA_WINDOW_CLOSE, "Cancel"), false) || WantsToCloseMenu())
    {
      ImGui::CloseCurrentPopup();
      is_open = false;
    }
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(3);
  ImGui::PopFont();

  if (!is_open)
  {
    ClearSaveStateEntryList();
    s_save_state_selector_open = false;
    s_save_state_selector_loading = false;
    s_save_state_selector_resuming = false;
    s_save_state_selector_game_path = {};
  }
  else
  {
    SetStandardSelectionFooterText(false);
  }
}

void FullscreenUI::DoLoadState(std::string path)
{
  Host::RunOnCPUThread([boot_path = s_save_state_selector_game_path, path = std::move(path)]() {
    CloseSaveStateSelector();

    if (System::IsValid())
    {
      Error error;
      if (!System::LoadState(path.c_str(), &error))
      {
        Host::ReportErrorAsync(TRANSLATE_SV("System", "Error"),
                               fmt::format(TRANSLATE_FS("System", "Failed to load state: {}"), error.GetDescription()));
      }
    }
    else
    {
      DoStartPath(std::move(boot_path), std::move(path));
    }
  });
}

void FullscreenUI::DoSaveState(s32 slot, bool global)
{
  Host::RunOnCPUThread([slot, global]() {
    CloseSaveStateSelector();
    if (!System::IsValid())
      return;

    std::string filename(global ? System::GetGlobalSaveStateFileName(slot) :
                                  System::GetGameSaveStateFileName(System::GetGameSerial(), slot));
    Error error;
    if (!System::SaveState(filename.c_str(), &error, g_settings.create_save_state_backups))
    {
      Host::ReportErrorAsync(TRANSLATE_SV("System", "Error"),
                             fmt::format(TRANSLATE_FS("System", "Failed to save state: {}"), error.GetDescription()));
    }
  });
}

void FullscreenUI::PopulateGameListEntryList()
{
  const s32 sort = Host::GetBaseIntSettingValue("Main", "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT);
  const bool reverse = Host::GetBaseBoolSettingValue("Main", "FullscreenUIGameSortReverse", false);

  const u32 count = GameList::GetEntryCount();
  s_game_list_sorted_entries.resize(count);
  for (u32 i = 0; i < count; i++)
    s_game_list_sorted_entries[i] = GameList::GetEntryByIndex(i);

  std::sort(s_game_list_sorted_entries.begin(), s_game_list_sorted_entries.end(),
            [sort, reverse](const GameList::Entry* lhs, const GameList::Entry* rhs) {
              switch (sort)
              {
                case 0: // Type
                {
                  if (lhs->type != rhs->type)
                    return reverse ? (lhs->type > rhs->type) : (lhs->type < rhs->type);
                }
                break;

                case 1: // Serial
                {
                  if (lhs->serial != rhs->serial)
                    return reverse ? (lhs->serial > rhs->serial) : (lhs->serial < rhs->serial);
                }
                break;

                case 2: // Title
                  break;

                case 3: // File Title
                {
                  const std::string_view lhs_title(Path::GetFileTitle(lhs->path));
                  const std::string_view rhs_title(Path::GetFileTitle(rhs->path));
                  const int res = StringUtil::Strncasecmp(lhs_title.data(), rhs_title.data(),
                                                          std::min(lhs_title.size(), rhs_title.size()));
                  if (res != 0)
                    return reverse ? (res > 0) : (res < 0);
                }
                break;

                case 4: // Time Played
                {
                  if (lhs->total_played_time != rhs->total_played_time)
                  {
                    return reverse ? (lhs->total_played_time > rhs->total_played_time) :
                                     (lhs->total_played_time < rhs->total_played_time);
                  }
                }
                break;

                case 5: // Last Played (reversed by default)
                {
                  if (lhs->last_played_time != rhs->last_played_time)
                  {
                    return reverse ? (lhs->last_played_time < rhs->last_played_time) :
                                     (lhs->last_played_time > rhs->last_played_time);
                  }
                }
                break;

                case 6: // File Size
                {
                  if (lhs->file_size != rhs->file_size)
                  {
                    return reverse ? (lhs->file_size > rhs->file_size) : (lhs->file_size < rhs->file_size);
                  }
                }
                break;

                case 7: // Uncompressed Size
                {
                  if (lhs->uncompressed_size != rhs->uncompressed_size)
                  {
                    return reverse ? (lhs->uncompressed_size > rhs->uncompressed_size) :
                                     (lhs->uncompressed_size < rhs->uncompressed_size);
                  }
                }
                break;
              }

              // fallback to title when all else is equal
              const int res = StringUtil::Strcasecmp(lhs->title.c_str(), rhs->title.c_str());
              return reverse ? (res > 0) : (res < 0);
            });
}

void FullscreenUI::DrawGameListWindow()
{
  auto game_list_lock = GameList::GetLock();
  PopulateGameListEntryList();

  ImGuiIO& io = ImGui::GetIO();
  ImVec2 heading_size = ImVec2(
    io.DisplaySize.x, LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f + 2.0f));

  const float bg_alpha = System::IsValid() ? 0.90f : 1.0f;

  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), heading_size, "gamelist_view", MulAlpha(UIPrimaryColor, bg_alpha)))
  {
    static constexpr float ITEM_WIDTH = 25.0f;
    static constexpr const char* icons[] = {ICON_FA_BORDER_ALL, ICON_FA_LIST};
    static constexpr const char* titles[] = {FSUI_NSTR("Game Grid"), FSUI_NSTR("Game List")};
    static constexpr u32 count = static_cast<u32>(std::size(titles));

    BeginNavBar();

    if (NavButton(ICON_FA_BACKWARD, true, true))
      ReturnToPreviousWindow();

    NavTitle(Host::TranslateToCString(TR_CONTEXT, titles[static_cast<u32>(s_game_list_view)]));
    RightAlignNavButtons(count, ITEM_WIDTH, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);

    for (u32 i = 0; i < count; i++)
    {
      if (NavButton(icons[i], static_cast<GameListView>(i) == s_game_list_view, true, ITEM_WIDTH,
                    LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
      {
        s_game_list_view = static_cast<GameListView>(i);
      }
    }

    EndNavBar();
  }

  EndFullscreenWindow();

  if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false) || ImGui::IsKeyPressed(ImGuiKey_F1, false))
  {
    s_game_list_view = (s_game_list_view == GameListView::Grid) ? GameListView::List : GameListView::Grid;
  }
  else if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) || ImGui::IsKeyPressed(ImGuiKey_F2))
  {
    s_current_main_window = MainWindowType::GameListSettings;
    QueueResetFocus();
  }

  switch (s_game_list_view)
  {
    case GameListView::Grid:
      DrawGameGrid(heading_size);
      break;
    case GameListView::List:
      DrawGameList(heading_size);
      break;
    default:
      break;
  }

  if (IsGamepadInputSource())
  {
    SetFullscreenFooterText(std::array{std::make_pair(ICON_PF_XBOX_DPAD, FSUI_VSTR("Select Game")),
                                       std::make_pair(ICON_MENU_KEY, FSUI_VSTR("Change View")),
                                       std::make_pair(ICON_START_KEY, FSUI_VSTR("Settings")),
                                       std::make_pair(ICON_TEXT_KEY, FSUI_VSTR("Launch Options")),
                                       std::make_pair(ConfirmKeyIcon(), FSUI_VSTR("Start Game")),
                                       std::make_pair(CancelKeyIcon(), FSUI_VSTR("Back"))});
  }
  else
  {
    SetFullscreenFooterText(std::array{
      std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN ICON_PF_ARROW_LEFT ICON_PF_ARROW_RIGHT,
                     FSUI_VSTR("Select Game")),
      std::make_pair(ICON_PF_F1, FSUI_VSTR("Change View")), std::make_pair(ICON_PF_F2, FSUI_VSTR("Settings")),
      std::make_pair(ICON_PF_F3, FSUI_VSTR("Launch Options")), std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Start Game")),
      std::make_pair(ICON_PF_ESC, FSUI_VSTR("Back"))});
  }
}

void FullscreenUI::DrawGameList(const ImVec2& heading_size)
{
  if (!BeginFullscreenColumns(nullptr, heading_size.y, true, true))
  {
    EndFullscreenColumns();
    return;
  }

  if (!AreAnyDialogsOpen() && WantsToCloseMenu())
    ReturnToPreviousWindow();

  auto game_list_lock = GameList::GetLock();
  const GameList::Entry* selected_entry = nullptr;
  PopulateGameListEntryList();

  if (BeginFullscreenColumnWindow(0.0f, -530.0f, "game_list_entries"))
  {
    const ImVec2 image_size(LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT, LAYOUT_MENU_BUTTON_HEIGHT));

    ResetFocusHere();

    BeginMenuButtons();

    SmallString summary;

    for (const GameList::Entry* entry : s_game_list_sorted_entries)
    {
      ImRect bb;
      bool visible, hovered;
      bool pressed =
        MenuButtonFrame(entry->path.c_str(), true, LAYOUT_MENU_BUTTON_HEIGHT, &visible, &hovered, &bb.Min, &bb.Max);
      if (!visible)
        continue;

      GPUTexture* cover_texture = GetGameListCover(entry);

      if (entry->serial.empty())
        summary.format("{} - ", Settings::GetDiscRegionDisplayName(entry->region));
      else
        summary.format("{} - {} - ", entry->serial, Settings::GetDiscRegionDisplayName(entry->region));

      summary.append(Path::GetFileName(entry->path));

      const ImRect image_rect(
        CenterImage(ImRect(bb.Min, bb.Min + image_size), ImVec2(static_cast<float>(cover_texture->GetWidth()),
                                                                static_cast<float>(cover_texture->GetHeight()))));

      ImGui::GetWindowDrawList()->AddImage(cover_texture, image_rect.Min, image_rect.Max, ImVec2(0.0f, 0.0f),
                                           ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, 255));

      const float midpoint = bb.Min.y + g_large_font->FontSize + LayoutScale(4.0f);
      const float text_start_x = bb.Min.x + image_size.x + LayoutScale(15.0f);
      const ImRect title_bb(ImVec2(text_start_x, bb.Min.y), ImVec2(bb.Max.x, midpoint));
      const ImRect summary_bb(ImVec2(text_start_x, midpoint), bb.Max);

      ImGui::PushFont(g_large_font);
      ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, entry->title.c_str(),
                               entry->title.c_str() + entry->title.size(), nullptr, ImVec2(0.0f, 0.0f), &title_bb);
      ImGui::PopFont();

      if (!summary.empty())
      {
        ImGui::PushFont(g_medium_font);
        ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary.c_str(), summary.end_ptr(), nullptr,
                                 ImVec2(0.0f, 0.0f), &summary_bb);
        ImGui::PopFont();
      }

      if (pressed)
      {
        HandleGameListActivate(entry);
      }
      else
      {
        if (hovered)
          selected_entry = entry;

        if (selected_entry &&
            (ImGui::IsItemClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false) ||
             ImGui::IsKeyPressed(ImGuiKey_F3, false)))
        {
          HandleGameListOptions(selected_entry);
        }
      }
    }

    EndMenuButtons();
  }
  EndFullscreenColumnWindow();

  if (BeginFullscreenColumnWindow(-530.0f, 0.0f, "game_list_info", UIPrimaryDarkColor))
  {
    const GPUTexture* cover_texture =
      selected_entry ? GetGameListCover(selected_entry) : GetTextureForGameListEntryType(GameList::EntryType::Count);
    if (cover_texture)
    {
      const ImRect image_rect(
        CenterImage(LayoutScale(ImVec2(350.0f, 350.0f)), ImVec2(static_cast<float>(cover_texture->GetWidth()),
                                                                static_cast<float>(cover_texture->GetHeight()))));

      ImGui::SetCursorPos(LayoutScale(ImVec2(90.0f, 0.0f)) + image_rect.Min);
      ImGui::Image(selected_entry ? GetGameListCover(selected_entry) :
                                    GetTextureForGameListEntryType(GameList::EntryType::Count),
                   image_rect.GetSize());
    }

    const float work_width = ImGui::GetCurrentWindow()->WorkRect.GetWidth();
    constexpr float field_margin_y = 10.0f;
    constexpr float start_x = 50.0f;
    float text_y = 400.0f;
    float text_width;

    PushPrimaryColor();
    ImGui::SetCursorPos(LayoutScale(start_x, text_y));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, field_margin_y));
    ImGui::BeginGroup();

    if (selected_entry)
    {
      // title
      ImGui::PushFont(g_large_font);
      text_width = ImGui::CalcTextSize(selected_entry->title.c_str(), nullptr, false, work_width).x;
      ImGui::SetCursorPosX((work_width - text_width) / 2.0f);
      ImGui::TextWrapped("%s", selected_entry->title.c_str());
      ImGui::PopFont();

      ImGui::PushFont(g_medium_font);

      // developer
      if (!selected_entry->developer.empty())
      {
        text_width =
          ImGui::CalcTextSize(selected_entry->developer.c_str(),
                              selected_entry->developer.c_str() + selected_entry->developer.length(), false, work_width)
            .x;
        ImGui::SetCursorPosX((work_width - text_width) / 2.0f);
        ImGui::TextWrapped("%s", selected_entry->developer.c_str());
      }

      // code
      text_width = ImGui::CalcTextSize(selected_entry->serial.c_str(), nullptr, false, work_width).x;
      ImGui::SetCursorPosX((work_width - text_width) / 2.0f);
      ImGui::TextWrapped("%s", selected_entry->serial.c_str());
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 15.0f);

      // region
      {
        const TinyString flag_texture =
          TinyString::from_format("fullscreenui/{}.png", Settings::GetDiscRegionName(selected_entry->region));
        ImGui::TextUnformatted(FSUI_CSTR("Region: "));
        ImGui::SameLine();
        ImGui::Image(GetCachedTextureAsync(flag_texture.c_str()), LayoutScale(23.0f, 16.0f));
        ImGui::SameLine();
        ImGui::Text(" (%s)", Settings::GetDiscRegionDisplayName(selected_entry->region));
      }

      // genre
      ImGui::Text(FSUI_CSTR("Genre: %s"), selected_entry->genre.c_str());

      // release date
      char release_date_str[64];
      selected_entry->GetReleaseDateString(release_date_str, sizeof(release_date_str));
      ImGui::Text(FSUI_CSTR("Release Date: %s"), release_date_str);

      // compatibility
      ImGui::TextUnformatted(FSUI_CSTR("Compatibility: "));
      ImGui::SameLine();
      if (selected_entry->compatibility != GameDatabase::CompatibilityRating::Unknown)
      {
        ImGui::Image(s_game_compatibility_textures[static_cast<u32>(selected_entry->compatibility)].get(),
                     LayoutScale(64.0f, 16.0f));
        ImGui::SameLine();
      }
      ImGui::Text(" (%s)", GameDatabase::GetCompatibilityRatingDisplayName(selected_entry->compatibility));

      // play time
      ImGui::Text(FSUI_CSTR("Time Played: %s"), GameList::FormatTimespan(selected_entry->total_played_time).c_str());
      ImGui::Text(FSUI_CSTR("Last Played: %s"), GameList::FormatTimestamp(selected_entry->last_played_time).c_str());

      // size
      if (selected_entry->file_size >= 0)
        ImGui::Text(FSUI_CSTR("File Size: %.2f MB"), static_cast<float>(selected_entry->file_size) / 1048576.0f);
      else
        ImGui::TextUnformatted(FSUI_CSTR("Unknown File Size"));
      ImGui::Text(FSUI_CSTR("Uncompressed Size: %.2f MB"),
                  static_cast<float>(selected_entry->uncompressed_size) / 1048576.0f);

      ImGui::PopFont();
    }
    else
    {
      // title
      const char* title = FSUI_CSTR("No Game Selected");
      ImGui::PushFont(g_large_font);
      text_width = ImGui::CalcTextSize(title, nullptr, false, work_width).x;
      ImGui::SetCursorPosX((work_width - text_width) / 2.0f);
      ImGui::TextWrapped("%s", title);
      ImGui::PopFont();
    }

    ImGui::EndGroup();
    ImGui::PopStyleVar();
    PopPrimaryColor();
  }
  EndFullscreenColumnWindow();

  EndFullscreenColumns();
}

void FullscreenUI::DrawGameGrid(const ImVec2& heading_size)
{
  ImGuiIO& io = ImGui::GetIO();
  if (!BeginFullscreenWindow(
        ImVec2(0.0f, heading_size.y),
        ImVec2(io.DisplaySize.x, io.DisplaySize.y - heading_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT)), "game_grid",
        UIBackgroundColor))
  {
    EndFullscreenWindow();
    return;
  }

  if (ImGui::IsWindowFocused() && WantsToCloseMenu())
    ReturnToPreviousWindow();

  ResetFocusHere();
  BeginMenuButtons();

  const ImGuiStyle& style = ImGui::GetStyle();

  const float title_spacing = LayoutScale(10.0f);
  const float item_spacing = LayoutScale(20.0f);
  const float item_width_with_spacing = std::floor(LayoutScale(LAYOUT_SCREEN_WIDTH / 5.0f));
  const float item_width = item_width_with_spacing - item_spacing;
  const float image_width = item_width - (style.FramePadding.x * 2.0f);
  const float image_height = image_width;
  const ImVec2 image_size(image_width, image_height);
  const float item_height = (style.FramePadding.y * 2.0f) + image_height + title_spacing + g_medium_font->FontSize;
  const ImVec2 item_size(item_width, item_height);
  const u32 grid_count_x = static_cast<u32>(std::floor(ImGui::GetWindowWidth() / item_width_with_spacing));
  const float start_x =
    (static_cast<float>(ImGui::GetWindowWidth()) - (item_width_with_spacing * static_cast<float>(grid_count_x))) * 0.5f;

  SmallString draw_title;

  u32 grid_x = 0;
  ImGui::SetCursorPos(ImVec2(start_x, 0.0f));
  for (const GameList::Entry* entry : s_game_list_sorted_entries)
  {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems)
      continue;

    const ImGuiID id = window->GetID(entry->path.c_str(), entry->path.c_str() + entry->path.length());
    const ImVec2 pos(window->DC.CursorPos);
    ImRect bb(pos, pos + item_size);
    ImGui::ItemSize(item_size);
    if (ImGui::ItemAdd(bb, id))
    {
      bool held;
      bool hovered;
      bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, 0);
      if (hovered)
      {
        const ImU32 col = ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, 1.0f);

        const float t = static_cast<float>(std::min(std::abs(std::sin(ImGui::GetTime() * 0.75) * 1.1), 1.0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ImGuiCol_Border, t));

        ImGuiFullscreen::DrawMenuButtonFrame(bb.Min, bb.Max, col, true, 0.0f);

        ImGui::PopStyleColor();
      }

      bb.Min += style.FramePadding;
      bb.Max -= style.FramePadding;

      GPUTexture* const cover_texture = GetGameListCover(entry);
      const ImRect image_rect(
        CenterImage(ImRect(bb.Min, bb.Min + image_size), ImVec2(static_cast<float>(cover_texture->GetWidth()),
                                                                static_cast<float>(cover_texture->GetHeight()))));

      ImGui::GetWindowDrawList()->AddImage(cover_texture, image_rect.Min, image_rect.Max, ImVec2(0.0f, 0.0f),
                                           ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, 255));

      const ImRect title_bb(ImVec2(bb.Min.x, bb.Min.y + image_height + title_spacing), bb.Max);
      const std::string_view title(
        std::string_view(entry->title).substr(0, (entry->title.length() > 31) ? 31 : std::string_view::npos));
      draw_title.format("{}{}", title, (title.length() == entry->title.length()) ? "" : "...");
      ImGui::PushFont(g_medium_font);
      ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, draw_title.c_str(), draw_title.end_ptr(), nullptr,
                               ImVec2(0.5f, 0.0f), &title_bb);
      ImGui::PopFont();

      if (pressed)
      {
        HandleGameListActivate(entry);
      }
      else if (hovered &&
               (ImGui::IsItemClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false) ||
                ImGui::IsKeyPressed(ImGuiKey_F3, false)))
      {
        HandleGameListOptions(entry);
      }
    }

    grid_x++;
    if (grid_x == grid_count_x)
    {
      grid_x = 0;
      ImGui::SetCursorPosX(start_x);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + item_spacing);
    }
    else
    {
      ImGui::SameLine(start_x + static_cast<float>(grid_x) * (item_width + item_spacing));
    }
  }

  EndMenuButtons();
  EndFullscreenWindow();
}

void FullscreenUI::HandleGameListActivate(const GameList::Entry* entry)
{
  // launch game
  if (!OpenLoadStateSelectorForGameResume(entry))
    DoStartPath(entry->path);
}

#ifdef __SWITCH__
static void OpenSwitchShortcut(std::string entry_path, std::string entry_serial, std::string entry_title,
                               std::string entry_cover)
{
  Host::RunOnCPUThread([entry_path,entry_serial,entry_title,entry_cover]() mutable {
    Error keyboard_error;
    if(!SwitchShortcuts::PromptTitle(entry_path,entry_serial,&entry_title,&keyboard_error)) {
      if(!keyboard_error.GetDescription().empty())
        ImGuiFullscreen::OpenInfoMessageDialog("Shortcut title",keyboard_error.GetDescription());
      return;
    }
    ImGuiFullscreen::OpenConfirmMessageDialog("Create HOME shortcut",
      "Install or update a HOME icon for " + entry_title +
      ". It will use the shared DuckStation installation and this game's saved settings. " +
      (entry_cover.empty()?"No cover is assigned; the DuckStation icon will be used.":"The library cover will be used as its artwork."),
      [entry_path,entry_serial,entry_title,entry_cover](bool yes){
        if(!yes) return;
        Error error;
        if(SwitchShortcuts::Create(entry_path,entry_serial,entry_title,entry_cover,&error))
          ImGuiFullscreen::ShowToast("HOME shortcut ready",entry_title);
        else ImGuiFullscreen::OpenInfoMessageDialog("Shortcut could not be completed",error.GetDescription());
      }, "Create / Update", "Cancel");
  });
}
#include "fullscreen_ui_cheats.inl"
#include "fullscreen_ui_artwork.inl"
#include "fullscreen_ui_switch.inl"
#endif

void FullscreenUI::HandleGameListOptions(const GameList::Entry* entry)
{
  ImGuiFullscreen::ChoiceDialogOptions options = {
    {FSUI_ICONSTR(ICON_FA_WRENCH, "Game Properties"), false},
#ifdef __SWITCH__
    {ICON_FA_HOME " Create / Update HOME Shortcut", false},
#else
    {FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Open Containing Directory"), false},
#endif
    {FSUI_ICONSTR(ICON_FA_PLAY, "Resume Game"), false},
    {FSUI_ICONSTR(ICON_FA_UNDO, "Load State"), false},
    {FSUI_ICONSTR(ICON_FA_COMPACT_DISC, "Default Boot"), false},
    {FSUI_ICONSTR(ICON_FA_LIGHTBULB, "Fast Boot"), false},
    {FSUI_ICONSTR(ICON_FA_MAGIC, "Slow Boot"), false},
    {FSUI_ICONSTR(ICON_FA_FOLDER_MINUS, "Reset Play Time"), false},
    {FSUI_ICONSTR(ICON_FA_WINDOW_CLOSE, "Close Menu"), false},
  };

  OpenChoiceDialog(
    entry->title.c_str(), false, std::move(options),
    [entry_path = entry->path, entry_serial = entry->serial, entry_title=entry->title,
     entry_cover=GameList::GetCoverImagePathForEntry(entry)](s32 index, const std::string& title, bool checked) {
      switch (index)
      {
        case 0: // Open Game Properties
          SwitchToGameSettingsForPath(entry_path);
          break;
        case 1: // Open Containing Directory
#ifdef __SWITCH__
          OpenSwitchShortcut(entry_path, entry_serial, entry_title, entry_cover);
#else
          ExitFullscreenAndOpenURL(Path::CreateFileURL(Path::GetDirectory(entry_path)));
#endif
          break;
        case 2: // Resume Game
          DoStartPath(entry_path, System::GetGameSaveStateFileName(entry_serial, -1));
          break;
        case 3: // Load State
          OpenLoadStateSelectorForGame(entry_path);
          break;
        case 4: // Default Boot
          DoStartPath(entry_path);
          break;
        case 5: // Fast Boot
          DoStartPath(entry_path, {}, true);
          break;
        case 6: // Slow Boot
          DoStartPath(entry_path, {}, false);
          break;
        case 7: // Reset Play Time
          GameList::ClearPlayedTimeForSerial(entry_serial);
          break;
        default:
          break;
      }

      CloseChoiceDialog();
    });
}

void FullscreenUI::DrawGameListSettingsWindow()
{
  ImGuiIO& io = ImGui::GetIO();
  ImVec2 heading_size = ImVec2(
    io.DisplaySize.x, LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f + 2.0f));

  const float bg_alpha = System::IsValid() ? 0.90f : 1.0f;

  if (BeginFullscreenWindow(ImVec2(0.0f, 0.0f), heading_size, "gamelist_view", MulAlpha(UIPrimaryColor, bg_alpha)))
  {
    BeginNavBar();

    if (NavButton(ICON_FA_BACKWARD, true, true))
    {
      s_current_main_window = MainWindowType::GameList;
      QueueResetFocus();
    }

    NavTitle(FSUI_CSTR("Game List Settings"));
    EndNavBar();
  }

  EndFullscreenWindow();

  if (!BeginFullscreenWindow(
        ImVec2(0.0f, heading_size.y),
        ImVec2(io.DisplaySize.x, io.DisplaySize.y - heading_size.y - LayoutScale(LAYOUT_FOOTER_HEIGHT)),
        "settings_parent", UIBackgroundColor))
  {
    EndFullscreenWindow();
    return;
  }

  if (ImGui::IsWindowFocused() && WantsToCloseMenu())
  {
    s_current_main_window = MainWindowType::GameList;
    QueueResetFocus();
  }

  {
    auto lock = Host::GetSettingsLock();
    DrawGameListSettingsContent();
  }

  EndFullscreenWindow();

  SetStandardSelectionFooterText(true);
}

void FullscreenUI::DrawGameListSettingsContent()
{
  SettingsInterface* bsi = GetEditingSettingsInterface(false);

  BeginMenuButtons();

  MenuHeading(FSUI_CSTR("Search Directories"));
#ifdef __SWITCH__
  if (MenuButton(ICON_FA_FOLDER_PLUS " Add Game / CUE File",
                 "Add one game directly. For a set of BIN tracks, select its CUE file."))
  {
    OpenFileSelector("Add Game / CUE File", false, [](const std::string& path) {
      CloseFileSelector();
      if (path.empty()) return;
      if (!GameList::IsScannableFilename(path)) {
        ImGuiFullscreen::OpenInfoMessageDialog("Choose the CUE file", "BIN files are individual disc tracks. Select the matching CUE file and keep all its BIN tracks together.");
        return;
      }
      Host::RunOnCPUThread([path]() {
        GameList::Entry entry;
        Error error;
        if (!GameList::PopulateEntryFromPath(path, &entry, &error)) {
          ImGuiFullscreen::OpenInfoMessageDialog("Game could not be added", fmt::format("{}\n\n{}", path,
            error.GetDescription().empty() ? "The selected file could not be read as a game." : error.GetDescription()));
          return;
        }
        {
          auto settings_lock = Host::GetSettingsLock();
          SettingsInterface* base = Host::Internal::GetBaseSettingsLayer();
          base->AddToStringList("GameList", "Files", path.c_str());
          base->RemoveFromStringList("GameList", "ExcludedPaths", path.c_str());
          SetSettingsChanged(base);
        }
        Host::RefreshGameListAsync(false);
        ShowToast("Game added to library", entry.title);
      });
    }, GetDiscImageFilters());
  }
  for (const std::string& file : bsi->GetStringList("GameList", "Files")) {
    if (MenuButton(SmallString::from_format(ICON_FA_FILE " {}", Path::GetFileName(file)),
                   "Imported game. Select to remove this library reference; game files are kept.")) {
      OpenConfirmMessageDialog("Remove imported reference?", file, [file](bool confirmed) {
        if (!confirmed) return;
        {
          auto settings_lock = Host::GetSettingsLock();
          SettingsInterface* base = Host::Internal::GetBaseSettingsLayer();
          base->RemoveFromStringList("GameList", "Files", file.c_str());
          SetSettingsChanged(base);
        }
        Host::RefreshGameListAsync(false);
      });
    }
  }
  const auto scan_issues = GameList::GetScanIssues();
  if (!scan_issues.empty() && MenuButton(ICON_FA_EXCLAMATION_TRIANGLE " Scan Issues",
      "Show why games could not be added. The first 16 issues are retained.")) {
    std::string message;
    for (const std::string& issue : scan_issues) { if (!message.empty()) message += "\n\n"; message += issue; }
    ImGuiFullscreen::OpenInfoMessageDialog("Game library scan issues", message);
  }
#endif
  if (MenuButton(FSUI_ICONSTR(ICON_FA_FOLDER_PLUS, "Add Search Directory"),
                 FSUI_CSTR("Adds a new directory to the game search list.")))
  {
    OpenFileSelector(FSUI_ICONSTR(ICON_FA_FOLDER_PLUS, "Add Search Directory"), true, [](const std::string& dir) {
      if (!dir.empty())
      {
        auto lock = Host::GetSettingsLock();
        SettingsInterface* bsi = Host::Internal::GetBaseSettingsLayer();

        bsi->AddToStringList("GameList", "RecursivePaths", dir.c_str());
        bsi->RemoveFromStringList("GameList", "Paths", dir.c_str());
        SetSettingsChanged(bsi);
        PopulateGameListDirectoryCache(bsi);
        Host::RefreshGameListAsync(false);
      }

      CloseFileSelector();
    });
  }

  for (const auto& it : s_game_list_directories_cache)
  {
    if (MenuButton(SmallString::from_format(ICON_FA_FOLDER " {}", it.first),
                   it.second ? FSUI_CSTR("Scanning Subdirectories") : FSUI_CSTR("Not Scanning Subdirectories")))
    {
      ImGuiFullscreen::ChoiceDialogOptions options = {
        {FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Open in File Browser"), false},
        {it.second ? (FSUI_ICONSTR(ICON_FA_FOLDER_MINUS, "Disable Subdirectory Scanning")) :
                     (FSUI_ICONSTR(ICON_FA_FOLDER_PLUS, "Enable Subdirectory Scanning")),
         false},
        {FSUI_ICONSTR(ICON_FA_TIMES, "Remove From List"), false},
        {FSUI_ICONSTR(ICON_FA_WINDOW_CLOSE, "Close Menu"), false},
      };

      OpenChoiceDialog(it.first.c_str(), false, std::move(options),
                       [dir = it.first, recursive = it.second](s32 index, const std::string& title, bool checked) {
                         if (index < 0)
                           return;

                         if (index == 0)
                         {
                           // Open in file browser
#ifdef __SWITCH__
                           OpenFileSelector("Choose a game",false,[](const std::string& path){
                             if(!path.empty()) DoStartPath(path);
                             QueueResetFocus(); CloseFileSelector();
                           },GetDiscImageFilters(),dir);
#else
                           ExitFullscreenAndOpenURL(Path::CreateFileURL(dir));
#endif
                         }
                         else if (index == 1)
                         {
                           // toggle subdirectory scanning
                           {
                             auto lock = Host::GetSettingsLock();
                             SettingsInterface* bsi = Host::Internal::GetBaseSettingsLayer();
                             if (!recursive)
                             {
                               bsi->RemoveFromStringList("GameList", "Paths", dir.c_str());
                               bsi->AddToStringList("GameList", "RecursivePaths", dir.c_str());
                             }
                             else
                             {
                               bsi->RemoveFromStringList("GameList", "RecursivePaths", dir.c_str());
                               bsi->AddToStringList("GameList", "Paths", dir.c_str());
                             }

                             SetSettingsChanged(bsi);
                             PopulateGameListDirectoryCache(bsi);
                           }

                           Host::RefreshGameListAsync(false);
                         }
                         else if (index == 2)
                         {
                           // remove from list
                           auto lock = Host::GetSettingsLock();
                           SettingsInterface* bsi = Host::Internal::GetBaseSettingsLayer();
                           bsi->RemoveFromStringList("GameList", "Paths", dir.c_str());
                           bsi->RemoveFromStringList("GameList", "RecursivePaths", dir.c_str());
                           SetSettingsChanged(bsi);
                           PopulateGameListDirectoryCache(bsi);
                           Host::RefreshGameListAsync(false);
                         }

                         CloseChoiceDialog();
                       });
    }
  }

  MenuHeading(FSUI_CSTR("List Settings"));
  {
    static constexpr const char* view_types[] = {FSUI_NSTR("Game Grid"), FSUI_NSTR("Game List")};
    static constexpr const char* sort_types[] = {
      FSUI_NSTR("Type"),        FSUI_NSTR("Serial"),      FSUI_NSTR("Title"),     FSUI_NSTR("File Title"),
      FSUI_NSTR("Time Played"), FSUI_NSTR("Last Played"), FSUI_NSTR("File Size"), FSUI_NSTR("Uncompressed Size")};

    DrawIntListSetting(bsi, FSUI_ICONSTR(ICON_FA_BORDER_ALL, "Default View"),
                       FSUI_CSTR("Selects the view that the game list will open to."), "Main",
                       "DefaultFullscreenUIGameView", 0, view_types, std::size(view_types), true);
    DrawIntListSetting(bsi, FSUI_ICONSTR(ICON_FA_SORT, "Sort By"),
                       FSUI_CSTR("Determines that field that the game list will be sorted by."), "Main",
                       "FullscreenUIGameSort", DEFAULT_LIBRARY_SORT, sort_types, std::size(sort_types), true);
    DrawToggleSetting(
      bsi, FSUI_ICONSTR(ICON_FA_SORT_ALPHA_DOWN, "Sort Reversed"),
      FSUI_CSTR("Reverses the game list sort order from the default (usually ascending to descending)."), "Main",
      "FullscreenUIGameSortReverse", false);
  }

  MenuHeading(FSUI_CSTR("Cover Settings"));
  {
    DrawFolderSetting(bsi, FSUI_ICONSTR(ICON_FA_FOLDER, "Covers Directory"), "Folders", "Covers", EmuFolders::Covers);
    if (MenuButton(FSUI_ICONSTR(ICON_FA_DOWNLOAD, "Download Covers"),
#ifdef __SWITCH__
                   "Download missing flat or 3D covers. Select again while downloading to stop."))
#else
                   FSUI_CSTR("Downloads covers from a user-specified URL template.")))
#endif
    {
      Host::OnCoverDownloaderOpenRequested();
    }
#ifdef __SWITCH__
    MenuHeading("Artwork & SteamGridDB");
    const std::string masked_key = NXArtwork::MaskApiKey(NXArtwork::LoadApiKey());
    if (MenuButtonWithValue(ICON_FA_KEY "  SteamGridDB API Key",
                            "Use your own API key (stored locally on SD, never logged).",
                            masked_key.c_str()))
    {
      OpenNXSteamGridDBKeyDialog();
    }
    const std::string batch_val = s_batch_art.active
                                    ? fmt::format("{}/{}", s_batch_art.index, s_batch_art.queue.size())
                                    : "Ready";
    if (MenuButtonWithValue(ICON_FA_DOWNLOAD "  Batch Download Missing Artwork",
                            s_batch_art.active ? "Select to cancel running download."
                                               : "Fetch missing covers only; existing custom artwork is preserved.",
                            batch_val.c_str()))
    {
      StartNXBatchArtworkDownload();
    }
    if (MenuButton(ICON_FA_IMAGE "  Manage Game Artwork...",
                   "Import local images, search SteamGridDB, or crop/zoom/pan covers."))
    {
      ImGuiFullscreen::ChoiceDialogOptions choices;
      std::vector<std::string> paths;
      {
        auto glock = GameList::GetLock();
        for (u32 i = 0; i < GameList::GetEntryCount(); i++)
        {
          if (const GameList::Entry* e = GameList::GetEntryByIndex(i))
          {
            choices.emplace_back(e->title, false);
            paths.push_back(e->path);
          }
        }
      }
      if (!choices.empty())
      {
        OpenChoiceDialog("Choose Game for Artwork", false, std::move(choices),
                         [paths = std::move(paths)](s32 idx, const std::string&, bool) {
                           CloseChoiceDialog();
                           if (idx < 0 || static_cast<size_t>(idx) >= paths.size())
                             return;
                           auto glock = GameList::GetLock();
                           if (const GameList::Entry* e = GameList::GetEntryForPath(paths[idx].c_str()))
                             OpenNXArtworkModal(*e);
                         });
      }
    }

    MenuHeading("HOME Forwarders");
    const size_t fwd_count = SwitchShortcuts::List().size();
    if (MenuButtonWithValue(ICON_FA_HOME "  Manage HOME Forwarders...",
                            "Review, edit, recreate, or remove forwarder records safely.",
                            fmt::format("{} saved", fwd_count).c_str()))
    {
      OpenNXForwarderManagerModal();
    }
    if (MenuButton(ICON_FA_PLUS_SQUARE "  Create HOME Forwarder...",
                   "Pick a library game to customize its HOME title and 256x256 icon."))
    {
      ImGuiFullscreen::ChoiceDialogOptions choices;
      std::vector<std::string> paths;
      {
        auto glock = GameList::GetLock();
        for (u32 i = 0; i < GameList::GetEntryCount(); i++)
        {
          if (const GameList::Entry* e = GameList::GetEntryByIndex(i))
          {
            choices.emplace_back(e->title, false);
            paths.push_back(e->path);
          }
        }
      }
      if (!choices.empty())
      {
        OpenChoiceDialog("Choose Game for HOME Forwarder", false, std::move(choices),
                         [paths = std::move(paths)](s32 idx, const std::string&, bool) {
                           CloseChoiceDialog();
                           if (idx < 0 || static_cast<size_t>(idx) >= paths.size())
                             return;
                           auto glock = GameList::GetLock();
                           if (const GameList::Entry* e = GameList::GetEntryForPath(paths[idx].c_str()))
                             OpenNXForwarderModal(e->path, e->serial, e->title, GameList::GetCoverImagePathForEntry(e));
                         });
      }
    }
#endif
  }

  MenuHeading(FSUI_CSTR("Operations"));
  {
    if (MenuButton(FSUI_ICONSTR(ICON_FA_SEARCH, "Scan For New Games"),
                   FSUI_CSTR("Identifies any new files added to the game directories.")))
    {
      Host::RefreshGameListAsync(false);
    }
    if (MenuButton(FSUI_ICONSTR(ICON_FA_SEARCH_PLUS, "Rescan All Games"),
                   FSUI_CSTR("Forces a full rescan of all games previously identified.")))
    {
      Host::RefreshGameListAsync(true);
    }
  }

  EndMenuButtons();
}

void FullscreenUI::SwitchToGameList()
{
  s_current_main_window = MainWindowType::GameList;
  s_game_list_view = static_cast<GameListView>(Host::GetBaseIntSettingValue("Main", "DefaultFullscreenUIGameView", 0));
  {
    auto lock = Host::GetSettingsLock();
    PopulateGameListDirectoryCache(Host::Internal::GetBaseSettingsLayer());
  }
  QueueResetFocus();
}

GPUTexture* FullscreenUI::GetGameListCover(const GameList::Entry* entry)
{
  // lookup and grab cover image
  auto cover_it = s_cover_image_map.find(entry->path);
  if (cover_it == s_cover_image_map.end())
  {
    std::string cover_path(GameList::GetCoverImagePathForEntry(entry));
    cover_it = s_cover_image_map.emplace(entry->path, std::move(cover_path)).first;
  }

  GPUTexture* tex = (!cover_it->second.empty()) ? GetCachedTextureAsync(cover_it->second.c_str()) : nullptr;
  return tex ? tex : GetTextureForGameListEntryType(entry->type);
}

GPUTexture* FullscreenUI::GetTextureForGameListEntryType(GameList::EntryType type)
{
  switch (type)
  {
    case GameList::EntryType::PSExe:
      return s_fallback_exe_texture.get();

    case GameList::EntryType::Playlist:
      return s_fallback_playlist_texture.get();

    case GameList::EntryType::PSF:
      return s_fallback_psf_texture.get();

    case GameList::EntryType::Disc:
    default:
      return s_fallback_disc_texture.get();
  }
}

GPUTexture* FullscreenUI::GetCoverForCurrentGame()
{
  auto lock = GameList::GetLock();

  const GameList::Entry* entry = GameList::GetEntryForPath(System::GetDiscPath().c_str());
  if (!entry)
    return s_fallback_disc_texture.get();

  return GetGameListCover(entry);
}

//////////////////////////////////////////////////////////////////////////
// Overlays
//////////////////////////////////////////////////////////////////////////

void FullscreenUI::OpenAboutWindow()
{
  s_about_window_open = true;
}

void FullscreenUI::ExitFullscreenAndOpenURL(const std::string_view& url)
{
  Host::RunOnCPUThread([url = std::string(url)]() {
    if (Host::IsFullscreen())
      Host::SetFullscreen(false);

    Host::OpenURL(url);
  });
}

[[maybe_unused]] void FullscreenUI::CopyTextToClipboard(std::string title, const std::string_view& text)
{
  if (Host::CopyTextToClipboard(text))
    ShowToast(std::string(), std::move(title));
  else
#ifdef __SWITCH__
    ImGuiFullscreen::OpenInfoMessageDialog(FSUI_STR("Details"), std::string(text));
#else
    ShowToast(std::string(), FSUI_STR("Failed to copy text to clipboard."));
#endif
}

void FullscreenUI::DrawAboutWindow()
{
  ImGui::SetNextWindowSize(LayoutScale(1000.0f, 540.0f));
  ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::OpenPopup(FSUI_CSTR("About DuckStation"));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
#ifdef __SWITCH__
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.0f));
#endif
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(24.0f, 22.0f));
#ifdef __SWITCH__
  ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGuiFullscreen::UIPopupBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, s_theme == NXTheme::Dark ? ImVec4(0.03f, 0.05f, 0.10f, 0.56f)
                                                                            : ImVec4(0.08f, 0.12f, 0.20f, 0.34f));
#endif

  if (ImGui::BeginPopupModal(FSUI_CSTR("About DuckStation"), &s_about_window_open,
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize))
  {
    BeginMenuButtons();
#ifdef __SWITCH__
    MenuHeading(FSUI_ICONSTR(ICON_FA_INFO_CIRCLE, "About DuckStation-NX"));
    ImGui::PushFont(g_medium_font);
    ImGui::TextWrapped("DuckStation is a free and open-source simulator/emulator of the Sony PlayStation(TM) "
                       "console, focusing on playability, speed, and long-term maintainability.");
    ImGui::Spacing();
    ImGui::TextWrapped("DuckStation-NX %s  |  Author: JohnJames29  |  Commit %s", DUCKSTATION_NX_VERSION, g_scm_hash_str);
    ImGui::TextWrapped("PS1 core: DuckStation  |  Switch port: RSDuck / SumavisionQ5");
    ImGui::TextWrapped("HOME loader/installer adapted from NaGaa95/NetherSX2_nx and nx-hbloader. Shader bridge: Dolphin / PalindromicBreadLoaf.");
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, UIDisabledColor);
    ImGui::TextWrapped("\"PlayStation\" and \"PSX\" are registered trademarks of Sony Interactive Entertainment Europe "
                       "Limited. Not affiliated with Sony Interactive Entertainment.");
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::Spacing();
#else
    ImGui::TextWrapped("%s",
                       FSUI_CSTR("DuckStation is a free and open-source simulator/emulator of the Sony PlayStation(TM) "
                                 "console, focusing on playability, speed, and long-term maintainability."));
    ImGui::NewLine();
    ImGui::TextWrapped("Version: %s", g_scm_tag_str);
    ImGui::NewLine();
    ImGui::TextWrapped(
      "%s", FSUI_CSTR("Duck icon by icons8 (https://icons8.com/icon/74847/platforms.undefined.short-title)"));
    ImGui::NewLine();
    ImGui::TextWrapped(
      "%s", FSUI_CSTR("\"PlayStation\" and \"PSX\" are registered trademarks of Sony Interactive Entertainment Europe "
                      "Limited. This software is not affiliated in any way with Sony Interactive Entertainment."));

    ImGui::NewLine();

    if (ActiveButton(FSUI_ICONSTR(ICON_FA_GLOBE, "GitHub Repository"), false))
      ExitFullscreenAndOpenURL("https://github.com/stenzek/duckstation/");
    if (ActiveButton(FSUI_ICONSTR(ICON_FA_COMMENT, "Discord Server"), false))
      ExitFullscreenAndOpenURL("https://www.duckstation.org/discord.html");
    if (ActiveButton(FSUI_ICONSTR(ICON_FA_PEOPLE_CARRY, "Contributor List"), false))
      ExitFullscreenAndOpenURL("https://github.com/stenzek/duckstation/blob/master/CONTRIBUTORS.md");

#endif
    if (ActiveButton(FSUI_ICONSTR(ICON_FA_WINDOW_CLOSE, "Close"), false) || WantsToCloseMenu())
    {
      ImGui::CloseCurrentPopup();
      s_about_window_open = false;
    }
    else
    {
      SetStandardSelectionFooterText(true);
    }

    EndMenuButtons();

    ImGui::EndPopup();
  }

#ifdef __SWITCH__
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(1);
#endif
  ImGui::PopStyleVar(2);
  ImGui::PopFont();
}

void FullscreenUI::OpenAchievementsWindow()
{
  if (!Achievements::IsActive())
  {
    Host::AddKeyedOSDMessage("achievements_disabled", FSUI_STR("Achievements are not enabled."),
                             Host::OSD_INFO_DURATION);
    return;
  }

  if (!System::IsValid() || !Initialize())
    return;

  if (!Achievements::HasAchievements() || !Achievements::PrepareAchievementsWindow())
  {
    ShowToast(std::string(), FSUI_STR("This game has no achievements."));
    return;
  }

  if (s_current_main_window != MainWindowType::PauseMenu)
  {
    PauseForMenuOpen(false);
    ForceKeyNavEnabled();
  }

  s_current_main_window = MainWindowType::Achievements;
  QueueResetFocus();
  FixStateIfPaused();
}

bool FullscreenUI::IsAchievementsWindowOpen()
{
  return (s_current_main_window == MainWindowType::Achievements);
}

void FullscreenUI::OpenLeaderboardsWindow()
{
  if (!Achievements::IsActive())
  {
    Host::AddKeyedOSDMessage("achievements_disabled", FSUI_STR("Leaderboards are not enabled."),
                             Host::OSD_INFO_DURATION);
    return;
  }

  if (!System::IsValid() || !Initialize())
    return;

  if (!Achievements::HasLeaderboards() || !Achievements::PrepareLeaderboardsWindow())
  {
    ShowToast(std::string(), FSUI_STR("This game has no leaderboards."));
    return;
  }

  if (s_current_main_window != MainWindowType::PauseMenu)
  {
    PauseForMenuOpen(false);
    ForceKeyNavEnabled();
  }

  s_current_main_window = MainWindowType::Leaderboards;
  QueueResetFocus();
  FixStateIfPaused();
}

bool FullscreenUI::IsLeaderboardsWindowOpen()
{
  return (s_current_main_window == MainWindowType::Leaderboards);
}

#endif // __ANDROID__

/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Translation String Area
// To avoid having to type T_RANSLATE("FullscreenUI", ...) everywhere, we use the shorter macros at the top
// of the file, then preprocess and generate a bunch of noops here to define the strings. Sadly that means
// the view in Linguist is gonna suck, but you can search the file for the string for more context.
/////////////////////////////////////////////////////////////////////////////////////////////////////////////

#if 0
// TRANSLATION-STRING-AREA-BEGIN
TRANSLATE_NOOP("FullscreenUI", "%.2f Seconds");
TRANSLATE_NOOP("FullscreenUI", "%d Frames");
TRANSLATE_NOOP("FullscreenUI", "%d sectors");
TRANSLATE_NOOP("FullscreenUI", "-");
TRANSLATE_NOOP("FullscreenUI", "1 Frame");
TRANSLATE_NOOP("FullscreenUI", "10 Frames");
TRANSLATE_NOOP("FullscreenUI", "100% [60 FPS (NTSC) / 50 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "1000% [600 FPS (NTSC) / 500 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "10x");
TRANSLATE_NOOP("FullscreenUI", "10x (20x Speed)");
TRANSLATE_NOOP("FullscreenUI", "11x");
TRANSLATE_NOOP("FullscreenUI", "125% [75 FPS (NTSC) / 62 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "12x");
TRANSLATE_NOOP("FullscreenUI", "13x");
TRANSLATE_NOOP("FullscreenUI", "14x");
TRANSLATE_NOOP("FullscreenUI", "150% [90 FPS (NTSC) / 75 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "15x");
TRANSLATE_NOOP("FullscreenUI", "16x");
TRANSLATE_NOOP("FullscreenUI", "175% [105 FPS (NTSC) / 87 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "1x");
TRANSLATE_NOOP("FullscreenUI", "2 Frames");
TRANSLATE_NOOP("FullscreenUI", "20% [12 FPS (NTSC) / 10 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "200% [120 FPS (NTSC) / 100 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "250% [150 FPS (NTSC) / 125 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "2x");
TRANSLATE_NOOP("FullscreenUI", "2x (Quad Speed)");
TRANSLATE_NOOP("FullscreenUI", "3 Frames");
TRANSLATE_NOOP("FullscreenUI", "30% [18 FPS (NTSC) / 15 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "300% [180 FPS (NTSC) / 150 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "350% [210 FPS (NTSC) / 175 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "3x");
TRANSLATE_NOOP("FullscreenUI", "3x (6x Speed)");
TRANSLATE_NOOP("FullscreenUI", "3x (for 720p)");
TRANSLATE_NOOP("FullscreenUI", "4 Frames");
TRANSLATE_NOOP("FullscreenUI", "40% [24 FPS (NTSC) / 20 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "400% [240 FPS (NTSC) / 200 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "450% [270 FPS (NTSC) / 225 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "4x");
TRANSLATE_NOOP("FullscreenUI", "4x (8x Speed)");
TRANSLATE_NOOP("FullscreenUI", "5 Frames");
TRANSLATE_NOOP("FullscreenUI", "50% [30 FPS (NTSC) / 25 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "500% [300 FPS (NTSC) / 250 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "5x");
TRANSLATE_NOOP("FullscreenUI", "5x (10x Speed)");
TRANSLATE_NOOP("FullscreenUI", "5x (for 1080p)");
TRANSLATE_NOOP("FullscreenUI", "6 Frames");
TRANSLATE_NOOP("FullscreenUI", "60% [36 FPS (NTSC) / 30 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "600% [360 FPS (NTSC) / 300 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "6x");
TRANSLATE_NOOP("FullscreenUI", "6x (12x Speed)");
TRANSLATE_NOOP("FullscreenUI", "6x (for 1440p)");
TRANSLATE_NOOP("FullscreenUI", "7 Frames");
TRANSLATE_NOOP("FullscreenUI", "70% [42 FPS (NTSC) / 35 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "700% [420 FPS (NTSC) / 350 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "7x");
TRANSLATE_NOOP("FullscreenUI", "7x (14x Speed)");
TRANSLATE_NOOP("FullscreenUI", "8 Frames");
TRANSLATE_NOOP("FullscreenUI", "80% [48 FPS (NTSC) / 40 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "800% [480 FPS (NTSC) / 400 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "8x");
TRANSLATE_NOOP("FullscreenUI", "8x (16x Speed)");
TRANSLATE_NOOP("FullscreenUI", "9 Frames");
TRANSLATE_NOOP("FullscreenUI", "90% [54 FPS (NTSC) / 45 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "900% [540 FPS (NTSC) / 450 FPS (PAL)]");
TRANSLATE_NOOP("FullscreenUI", "9x");
TRANSLATE_NOOP("FullscreenUI", "9x (18x Speed)");
TRANSLATE_NOOP("FullscreenUI", "9x (for 4K)");
TRANSLATE_NOOP("FullscreenUI", "A resume save state created at %s was found.\n\nDo you want to load this save and continue?");
TRANSLATE_NOOP("FullscreenUI", "About");
TRANSLATE_NOOP("FullscreenUI", "About DuckStation");
TRANSLATE_NOOP("FullscreenUI", "Account");
TRANSLATE_NOOP("FullscreenUI", "Achievement Notifications");
TRANSLATE_NOOP("FullscreenUI", "Achievements");
TRANSLATE_NOOP("FullscreenUI", "Achievements Settings");
TRANSLATE_NOOP("FullscreenUI", "Achievements are not enabled.");
TRANSLATE_NOOP("FullscreenUI", "Add Search Directory");
TRANSLATE_NOOP("FullscreenUI", "Add Shader");
TRANSLATE_NOOP("FullscreenUI", "Adds a new directory to the game search list.");
TRANSLATE_NOOP("FullscreenUI", "Adds a new shader to the chain.");
TRANSLATE_NOOP("FullscreenUI", "Adds additional precision to PGXP data post-projection. May improve visuals in some games.");
TRANSLATE_NOOP("FullscreenUI", "Adjusts the emulation speed so the console's refresh rate matches the host when VSync is enabled.");
TRANSLATE_NOOP("FullscreenUI", "Advanced Settings");
TRANSLATE_NOOP("FullscreenUI", "All Time: {}");
TRANSLATE_NOOP("FullscreenUI", "Allow Booting Without SBI File");
TRANSLATE_NOOP("FullscreenUI", "Allows loading protected games without subchannel information.");
TRANSLATE_NOOP("FullscreenUI", "Applies modern dithering techniques to further smooth out gradients when true color is enabled.");
TRANSLATE_NOOP("FullscreenUI", "Apply Image Patches");
TRANSLATE_NOOP("FullscreenUI", "Apply Per-Game Settings");
TRANSLATE_NOOP("FullscreenUI", "Are you sure you want to clear the current post-processing chain? All configuration will be lost.");
TRANSLATE_NOOP("FullscreenUI", "Aspect Ratio");
TRANSLATE_NOOP("FullscreenUI", "Attempts to detect one pixel high/wide lines that rely on non-upscaled rasterization behavior, filling in gaps introduced by upscaling.");
TRANSLATE_NOOP("FullscreenUI", "Attempts to map the selected port to a chosen controller.");
TRANSLATE_NOOP("FullscreenUI", "Audio Backend");
TRANSLATE_NOOP("FullscreenUI", "Audio Control");
TRANSLATE_NOOP("FullscreenUI", "Audio Settings");
TRANSLATE_NOOP("FullscreenUI", "Auto-Detect");
TRANSLATE_NOOP("FullscreenUI", "Automatic Mapping");
TRANSLATE_NOOP("FullscreenUI", "Automatic based on window size");
TRANSLATE_NOOP("FullscreenUI", "Automatic mapping completed for {}.");
TRANSLATE_NOOP("FullscreenUI", "Automatic mapping failed for {}.");
TRANSLATE_NOOP("FullscreenUI", "Automatic mapping failed, no devices are available.");
TRANSLATE_NOOP("FullscreenUI", "Automatically applies patches to disc images when they are present, currently only PPF is supported.");
TRANSLATE_NOOP("FullscreenUI", "Automatically loads and applies cheats on game start. Cheats can break games and saves.");
TRANSLATE_NOOP("FullscreenUI", "Automatically saves the emulator state when powering down or exiting. You can then resume directly from where you left off next time.");
TRANSLATE_NOOP("FullscreenUI", "Automatically switches to fullscreen mode when the program is started.");
TRANSLATE_NOOP("FullscreenUI", "Avoids calls to C++ code, significantly speeding up the recompiler.");
TRANSLATE_NOOP("FullscreenUI", "BIOS Directory");
TRANSLATE_NOOP("FullscreenUI", "BIOS Selection");
TRANSLATE_NOOP("FullscreenUI", "BIOS Settings");
TRANSLATE_NOOP("FullscreenUI", "BIOS for {}");
TRANSLATE_NOOP("FullscreenUI", "BIOS to use when emulating {} consoles.");
TRANSLATE_NOOP("FullscreenUI", "Back");
TRANSLATE_NOOP("FullscreenUI", "Back To Pause Menu");
TRANSLATE_NOOP("FullscreenUI", "Backend Settings");
TRANSLATE_NOOP("FullscreenUI", "Behavior");
TRANSLATE_NOOP("FullscreenUI", "Borderless Fullscreen");
TRANSLATE_NOOP("FullscreenUI", "Buffer Size");
TRANSLATE_NOOP("FullscreenUI", "CD-ROM Emulation");
TRANSLATE_NOOP("FullscreenUI", "CPU Emulation");
TRANSLATE_NOOP("FullscreenUI", "CPU Mode");
TRANSLATE_NOOP("FullscreenUI", "Cancel");
TRANSLATE_NOOP("FullscreenUI", "Change Disc");
TRANSLATE_NOOP("FullscreenUI", "Change Page");
TRANSLATE_NOOP("FullscreenUI", "Change Selection");
TRANSLATE_NOOP("FullscreenUI", "Change View");
TRANSLATE_NOOP("FullscreenUI", "Changes settings for the application.");
TRANSLATE_NOOP("FullscreenUI", "Changes the aspect ratio used to display the console's output to the screen.");
TRANSLATE_NOOP("FullscreenUI", "Cheat List");
TRANSLATE_NOOP("FullscreenUI", "Chooses the backend to use for rendering the console/game visuals.");
TRANSLATE_NOOP("FullscreenUI", "Chooses the language used for UI elements.");
TRANSLATE_NOOP("FullscreenUI", "Chroma Smoothing For 24-Bit Display");
TRANSLATE_NOOP("FullscreenUI", "Clean Boot");
TRANSLATE_NOOP("FullscreenUI", "Clear Settings");
TRANSLATE_NOOP("FullscreenUI", "Clear Shaders");
TRANSLATE_NOOP("FullscreenUI", "Clears a shader from the chain.");
TRANSLATE_NOOP("FullscreenUI", "Clears all settings set for this game.");
TRANSLATE_NOOP("FullscreenUI", "Clears the mask/transparency bit in VRAM write dumps.");
TRANSLATE_NOOP("FullscreenUI", "Close");
TRANSLATE_NOOP("FullscreenUI", "Close Game");
TRANSLATE_NOOP("FullscreenUI", "Close Menu");
TRANSLATE_NOOP("FullscreenUI", "Compatibility Rating");
TRANSLATE_NOOP("FullscreenUI", "Compatibility: ");
TRANSLATE_NOOP("FullscreenUI", "Close DuckStation and return to its launcher.");
TRANSLATE_NOOP("FullscreenUI", "Configuration");
TRANSLATE_NOOP("FullscreenUI", "Confirm Power Off");
TRANSLATE_NOOP("FullscreenUI", "Console Settings");
TRANSLATE_NOOP("FullscreenUI", "Contributor List");
TRANSLATE_NOOP("FullscreenUI", "Controller Port {}");
TRANSLATE_NOOP("FullscreenUI", "Controller Port {} Macros");
TRANSLATE_NOOP("FullscreenUI", "Controller Port {} Settings");
TRANSLATE_NOOP("FullscreenUI", "Controller Port {}{}");
TRANSLATE_NOOP("FullscreenUI", "Controller Port {}{} Macros");
TRANSLATE_NOOP("FullscreenUI", "Controller Port {}{} Settings");
TRANSLATE_NOOP("FullscreenUI", "Controller Settings");
TRANSLATE_NOOP("FullscreenUI", "Controller Type");
TRANSLATE_NOOP("FullscreenUI", "Controller settings reset to default.");
TRANSLATE_NOOP("FullscreenUI", "Controls");
TRANSLATE_NOOP("FullscreenUI", "Controls the volume of the audio played on the host when fast forwarding.");
TRANSLATE_NOOP("FullscreenUI", "Controls the volume of the audio played on the host.");
TRANSLATE_NOOP("FullscreenUI", "Copies the current global settings to this game.");
TRANSLATE_NOOP("FullscreenUI", "Copies the global controller configuration to this game.");
TRANSLATE_NOOP("FullscreenUI", "Copy Global Settings");
TRANSLATE_NOOP("FullscreenUI", "Copy Settings");
TRANSLATE_NOOP("FullscreenUI", "Could not find any CD/DVD-ROM devices. Please ensure you have a drive connected and sufficient permissions to access it.");
TRANSLATE_NOOP("FullscreenUI", "Cover Settings");
TRANSLATE_NOOP("FullscreenUI", "Covers Directory");
TRANSLATE_NOOP("FullscreenUI", "Create");
TRANSLATE_NOOP("FullscreenUI", "Create New...");
TRANSLATE_NOOP("FullscreenUI", "Create Save State Backups");
TRANSLATE_NOOP("FullscreenUI", "Crop Mode");
TRANSLATE_NOOP("FullscreenUI", "Culling Correction");
TRANSLATE_NOOP("FullscreenUI", "Current Game");
TRANSLATE_NOOP("FullscreenUI", "Debugging Settings");
TRANSLATE_NOOP("FullscreenUI", "Default");
TRANSLATE_NOOP("FullscreenUI", "Default Boot");
TRANSLATE_NOOP("FullscreenUI", "Default View");
TRANSLATE_NOOP("FullscreenUI", "Default: Disabled");
TRANSLATE_NOOP("FullscreenUI", "Default: Enabled");
TRANSLATE_NOOP("FullscreenUI", "Deinterlacing Mode");
TRANSLATE_NOOP("FullscreenUI", "Delete Save");
TRANSLATE_NOOP("FullscreenUI", "Delete State");
TRANSLATE_NOOP("FullscreenUI", "Depth Buffer");
TRANSLATE_NOOP("FullscreenUI", "Desktop Mode");
TRANSLATE_NOOP("FullscreenUI", "Details");
TRANSLATE_NOOP("FullscreenUI", "Details unavailable for game not scanned in game list.");
TRANSLATE_NOOP("FullscreenUI", "Determines how large the on-screen messages and monitor are.");
TRANSLATE_NOOP("FullscreenUI", "Determines how much latency there is between the audio being picked up by the host API, and played through speakers.");
TRANSLATE_NOOP("FullscreenUI", "Determines how much of the area typically not visible on a consumer TV set to crop/hide.");
TRANSLATE_NOOP("FullscreenUI", "Determines how the emulated CPU executes instructions.");
TRANSLATE_NOOP("FullscreenUI", "Determines how the emulated console's output is upscaled or downscaled to your monitor's resolution.");
TRANSLATE_NOOP("FullscreenUI", "Determines quality of audio when not running at 100% speed.");
TRANSLATE_NOOP("FullscreenUI", "Determines that field that the game list will be sorted by.");
TRANSLATE_NOOP("FullscreenUI", "Determines the amount of audio buffered before being pulled by the host API.");
TRANSLATE_NOOP("FullscreenUI", "Determines the emulated hardware type.");
TRANSLATE_NOOP("FullscreenUI", "Determines the format that screenshots will be saved/compressed with.");
TRANSLATE_NOOP("FullscreenUI", "Determines the position on the screen when black borders must be added.");
TRANSLATE_NOOP("FullscreenUI", "Determines the size of screenshots created by DuckStation.");
TRANSLATE_NOOP("FullscreenUI", "Determines whether a prompt will be displayed to confirm shutting down the emulator/game when the hotkey is pressed.");
TRANSLATE_NOOP("FullscreenUI", "Determines which algorithm is used to convert interlaced frames to progressive for display on your system.");
TRANSLATE_NOOP("FullscreenUI", "Device Settings");
TRANSLATE_NOOP("FullscreenUI", "Disable All Enhancements");
TRANSLATE_NOOP("FullscreenUI", "Disable Interlacing");
TRANSLATE_NOOP("FullscreenUI", "Disable Subdirectory Scanning");
TRANSLATE_NOOP("FullscreenUI", "Disabled");
TRANSLATE_NOOP("FullscreenUI", "Disables dithering and uses the full 8 bits per channel of color information.");
TRANSLATE_NOOP("FullscreenUI", "Disables interlaced rendering and display in the GPU. Some games can render in 480p this way, but others will break.");
TRANSLATE_NOOP("FullscreenUI", "Discord Server");
TRANSLATE_NOOP("FullscreenUI", "Display FPS Limit");
TRANSLATE_NOOP("FullscreenUI", "Display Settings");
TRANSLATE_NOOP("FullscreenUI", "Displays popup messages on events such as achievement unlocks and leaderboard submissions.");
TRANSLATE_NOOP("FullscreenUI", "Displays popup messages when starting, submitting, or failing a leaderboard challenge.");
TRANSLATE_NOOP("FullscreenUI", "Double-Click Toggles Fullscreen");
TRANSLATE_NOOP("FullscreenUI", "Download Covers");
TRANSLATE_NOOP("FullscreenUI", "Downloads covers from a user-specified URL template.");
TRANSLATE_NOOP("FullscreenUI", "Downsamples the rendered image prior to displaying it. Can improve overall image quality in mixed 2D/3D games.");
TRANSLATE_NOOP("FullscreenUI", "Downsampling");
TRANSLATE_NOOP("FullscreenUI", "Downsampling Display Scale");
TRANSLATE_NOOP("FullscreenUI", "Duck icon by icons8 (https://icons8.com/icon/74847/platforms.undefined.short-title)");
TRANSLATE_NOOP("FullscreenUI", "DuckStation is a free and open-source simulator/emulator of the Sony PlayStation(TM) console, focusing on playability, speed, and long-term maintainability.");
TRANSLATE_NOOP("FullscreenUI", "Dump Replaceable VRAM Writes");
TRANSLATE_NOOP("FullscreenUI", "Emulation Settings");
TRANSLATE_NOOP("FullscreenUI", "Emulation Speed");
TRANSLATE_NOOP("FullscreenUI", "Enable 8MB RAM");
TRANSLATE_NOOP("FullscreenUI", "Enable Achievements");
TRANSLATE_NOOP("FullscreenUI", "Enable Cheats");
TRANSLATE_NOOP("FullscreenUI", "Enable Discord Presence");
TRANSLATE_NOOP("FullscreenUI", "Enable Fast Boot");
TRANSLATE_NOOP("FullscreenUI", "Enable In-Game Overlays");
TRANSLATE_NOOP("FullscreenUI", "Enable Overclocking");
TRANSLATE_NOOP("FullscreenUI", "Enable PGXP Vertex Cache");
TRANSLATE_NOOP("FullscreenUI", "Enable Post Processing");
TRANSLATE_NOOP("FullscreenUI", "Enable Recompiler Block Linking");
TRANSLATE_NOOP("FullscreenUI", "Enable Recompiler ICache");
TRANSLATE_NOOP("FullscreenUI", "Enable Recompiler Memory Exceptions");
TRANSLATE_NOOP("FullscreenUI", "Enable Region Check");
TRANSLATE_NOOP("FullscreenUI", "Enable Rewinding");
TRANSLATE_NOOP("FullscreenUI", "Enable SDL Input Source");
TRANSLATE_NOOP("FullscreenUI", "Enable Subdirectory Scanning");
TRANSLATE_NOOP("FullscreenUI", "Enable TTY Logging");
TRANSLATE_NOOP("FullscreenUI", "Enable VRAM Write Texture Replacement");
TRANSLATE_NOOP("FullscreenUI", "Enable XInput Input Source");
TRANSLATE_NOOP("FullscreenUI", "Enable debugging when supported by the host's renderer API. Only for developer use.");
TRANSLATE_NOOP("FullscreenUI", "Enables alignment and bus exceptions. Not needed for any known games.");
TRANSLATE_NOOP("FullscreenUI", "Enables an additional 6MB of RAM to obtain a total of 2+6 = 8MB, usually present on dev consoles.");
TRANSLATE_NOOP("FullscreenUI", "Enables an additional three controller slots on each port. Not supported in all games.");
TRANSLATE_NOOP("FullscreenUI", "Enables more precise frame pacing at the cost of battery life.");
TRANSLATE_NOOP("FullscreenUI", "Enables the replacement of background textures in supported games.");
TRANSLATE_NOOP("FullscreenUI", "Encore Mode");
TRANSLATE_NOOP("FullscreenUI", "Enhancements");
TRANSLATE_NOOP("FullscreenUI", "Ensures every frame generated is displayed for optimal pacing. Enable for variable refresh displays, such as GSync/FreeSync. Disable if you are having speed or sound issues.");
TRANSLATE_NOOP("FullscreenUI", "Enter Value");
TRANSLATE_NOOP("FullscreenUI", "Enter the name of the input profile you wish to create.");
TRANSLATE_NOOP("FullscreenUI", "Execution Mode");
TRANSLATE_NOOP("FullscreenUI", "Exit");
TRANSLATE_NOOP("FullscreenUI", "Exit And Save State");
TRANSLATE_NOOP("FullscreenUI", "Exit DuckStation");
TRANSLATE_NOOP("FullscreenUI", "Exit Without Saving");
TRANSLATE_NOOP("FullscreenUI", "Exits Big Picture mode, returning to the desktop interface.");
TRANSLATE_NOOP("FullscreenUI", "Failed to copy text to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Failed to delete save state.");
TRANSLATE_NOOP("FullscreenUI", "Failed to delete {}.");
TRANSLATE_NOOP("FullscreenUI", "Failed to load '{}'.");
TRANSLATE_NOOP("FullscreenUI", "Failed to load shader {}. It may be invalid.\nError was:");
TRANSLATE_NOOP("FullscreenUI", "Failed to save input profile '{}'.");
TRANSLATE_NOOP("FullscreenUI", "Fast Boot");
TRANSLATE_NOOP("FullscreenUI", "Fast Forward Speed");
TRANSLATE_NOOP("FullscreenUI", "Fast Forward Volume");
TRANSLATE_NOOP("FullscreenUI", "File Size");
TRANSLATE_NOOP("FullscreenUI", "File Size: %.2f MB");
TRANSLATE_NOOP("FullscreenUI", "File Title");
TRANSLATE_NOOP("FullscreenUI", "Force 4:3 For 24-Bit Display");
TRANSLATE_NOOP("FullscreenUI", "Force NTSC Timings");
TRANSLATE_NOOP("FullscreenUI", "Forces PAL games to run at NTSC timings, i.e. 60hz. Some PAL games will run at their \"normal\" speeds, while others will break.");
TRANSLATE_NOOP("FullscreenUI", "Forces a full rescan of all games previously identified.");
TRANSLATE_NOOP("FullscreenUI", "Forcibly mutes both CD-DA and XA audio from the CD-ROM. Can be used to disable background music in some games.");
TRANSLATE_NOOP("FullscreenUI", "Frame Time Buffer");
TRANSLATE_NOOP("FullscreenUI", "From File...");
TRANSLATE_NOOP("FullscreenUI", "Fullscreen Resolution");
TRANSLATE_NOOP("FullscreenUI", "GPU Adapter");
TRANSLATE_NOOP("FullscreenUI", "GPU Renderer");
TRANSLATE_NOOP("FullscreenUI", "GPU adapter will be applied after restarting.");
TRANSLATE_NOOP("FullscreenUI", "Game Grid");
TRANSLATE_NOOP("FullscreenUI", "Game List");
TRANSLATE_NOOP("FullscreenUI", "Game List Settings");
TRANSLATE_NOOP("FullscreenUI", "Game Properties");
TRANSLATE_NOOP("FullscreenUI", "Game Quick Save");
TRANSLATE_NOOP("FullscreenUI", "Game Slot {0}##game_slot_{0}");
TRANSLATE_NOOP("FullscreenUI", "Game compatibility rating copied to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Game not loaded or no RetroAchievements available.");
TRANSLATE_NOOP("FullscreenUI", "Game path copied to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Game region copied to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Game serial copied to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Game settings have been cleared for '{}'.");
TRANSLATE_NOOP("FullscreenUI", "Game settings initialized with global settings for '{}'.");
TRANSLATE_NOOP("FullscreenUI", "Game title copied to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Game type copied to clipboard.");
TRANSLATE_NOOP("FullscreenUI", "Game: {} ({})");
TRANSLATE_NOOP("FullscreenUI", "Genre: %s");
TRANSLATE_NOOP("FullscreenUI", "GitHub Repository");
TRANSLATE_NOOP("FullscreenUI", "Global Slot {0} - {1}##global_slot_{0}");
TRANSLATE_NOOP("FullscreenUI", "Global Slot {0}##global_slot_{0}");
TRANSLATE_NOOP("FullscreenUI", "Graphics Settings");
TRANSLATE_NOOP("FullscreenUI", "Hardcore Mode");
TRANSLATE_NOOP("FullscreenUI", "Hardcore mode will be enabled on next game restart.");
TRANSLATE_NOOP("FullscreenUI", "Hide Cursor In Fullscreen");
TRANSLATE_NOOP("FullscreenUI", "Hides the mouse pointer/cursor when the emulator is in fullscreen mode.");
TRANSLATE_NOOP("FullscreenUI", "Hotkey Settings");
TRANSLATE_NOOP("FullscreenUI", "How many saves will be kept for rewinding. Higher values have greater memory requirements.");
TRANSLATE_NOOP("FullscreenUI", "How often a rewind state will be created. Higher frequencies have greater system requirements.");
TRANSLATE_NOOP("FullscreenUI", "Identifies any new files added to the game directories.");
TRANSLATE_NOOP("FullscreenUI", "If not enabled, the current post processing chain will be ignored.");
TRANSLATE_NOOP("FullscreenUI", "Increase Timer Resolution");
TRANSLATE_NOOP("FullscreenUI", "Increases the field of view from 4:3 to the chosen display aspect ratio in 3D games.");
TRANSLATE_NOOP("FullscreenUI", "Increases the precision of polygon culling, reducing the number of holes in geometry.");
TRANSLATE_NOOP("FullscreenUI", "Infinite/Instantaneous");
TRANSLATE_NOOP("FullscreenUI", "Inhibit Screensaver");
TRANSLATE_NOOP("FullscreenUI", "Input Sources");
TRANSLATE_NOOP("FullscreenUI", "Input profile '{}' loaded.");
TRANSLATE_NOOP("FullscreenUI", "Input profile '{}' saved.");
TRANSLATE_NOOP("FullscreenUI", "Integration");
TRANSLATE_NOOP("FullscreenUI", "Interface Settings");
TRANSLATE_NOOP("FullscreenUI", "Internal Resolution");
TRANSLATE_NOOP("FullscreenUI", "Last Played");
TRANSLATE_NOOP("FullscreenUI", "Last Played: %s");
TRANSLATE_NOOP("FullscreenUI", "Latency Control");
TRANSLATE_NOOP("FullscreenUI", "Launch Options");
TRANSLATE_NOOP("FullscreenUI", "Launch a game by selecting a file/disc image.");
TRANSLATE_NOOP("FullscreenUI", "Choose a game file or start the PS1 console.");
TRANSLATE_NOOP("FullscreenUI", "Browse your games, settings and HOME shortcuts.");
TRANSLATE_NOOP("FullscreenUI", "Leaderboard Notifications");
TRANSLATE_NOOP("FullscreenUI", "Leaderboards");
TRANSLATE_NOOP("FullscreenUI", "Leaderboards are not enabled.");
TRANSLATE_NOOP("FullscreenUI", "Limits how many frames are displayed to the screen. These frames are still rendered.");
TRANSLATE_NOOP("FullscreenUI", "Line Detection");
TRANSLATE_NOOP("FullscreenUI", "List Settings");
TRANSLATE_NOOP("FullscreenUI", "Load Devices From Save States");
TRANSLATE_NOOP("FullscreenUI", "Load Global State");
TRANSLATE_NOOP("FullscreenUI", "Load Profile");
TRANSLATE_NOOP("FullscreenUI", "Load Resume State");
TRANSLATE_NOOP("FullscreenUI", "Load State");
TRANSLATE_NOOP("FullscreenUI", "Loads all replacement texture to RAM, reducing stuttering at runtime.");
TRANSLATE_NOOP("FullscreenUI", "Loads the game image into RAM. Useful for network paths that may become unreliable during gameplay.");
TRANSLATE_NOOP("FullscreenUI", "Log Level");
TRANSLATE_NOOP("FullscreenUI", "Log To Debug Console");
TRANSLATE_NOOP("FullscreenUI", "Log To File");
TRANSLATE_NOOP("FullscreenUI", "Log To System Console");
TRANSLATE_NOOP("FullscreenUI", "Logging");
TRANSLATE_NOOP("FullscreenUI", "Logging Settings");
TRANSLATE_NOOP("FullscreenUI", "Login");
TRANSLATE_NOOP("FullscreenUI", "Login token generated on {}");
TRANSLATE_NOOP("FullscreenUI", "Logout");
TRANSLATE_NOOP("FullscreenUI", "Logs BIOS calls to printf(). Not all games contain debugging messages.");
TRANSLATE_NOOP("FullscreenUI", "Logs in to RetroAchievements.");
TRANSLATE_NOOP("FullscreenUI", "Logs messages to duckstation.log in the user directory.");
TRANSLATE_NOOP("FullscreenUI", "Logs messages to the console window.");
TRANSLATE_NOOP("FullscreenUI", "Logs messages to the debug console where supported.");
TRANSLATE_NOOP("FullscreenUI", "Logs out of RetroAchievements.");
TRANSLATE_NOOP("FullscreenUI", "Macro {} Buttons");
TRANSLATE_NOOP("FullscreenUI", "Macro {} Frequency");
TRANSLATE_NOOP("FullscreenUI", "Macro {} Trigger");
TRANSLATE_NOOP("FullscreenUI", "Makes games run closer to their console framerate, at a small cost to performance.");
TRANSLATE_NOOP("FullscreenUI", "Memory Card Directory");
TRANSLATE_NOOP("FullscreenUI", "Memory Card Port {}");
TRANSLATE_NOOP("FullscreenUI", "Memory Card Settings");
TRANSLATE_NOOP("FullscreenUI", "Memory Card {} Type");
TRANSLATE_NOOP("FullscreenUI", "Minimal Output Latency");
TRANSLATE_NOOP("FullscreenUI", "Move Down");
TRANSLATE_NOOP("FullscreenUI", "Move Up");
TRANSLATE_NOOP("FullscreenUI", "Moves this shader higher in the chain, applying it earlier.");
TRANSLATE_NOOP("FullscreenUI", "Moves this shader lower in the chain, applying it later.");
TRANSLATE_NOOP("FullscreenUI", "Multitap");
TRANSLATE_NOOP("FullscreenUI", "Multitap Mode");
TRANSLATE_NOOP("FullscreenUI", "Mute All Sound");
TRANSLATE_NOOP("FullscreenUI", "Mute CD Audio");
TRANSLATE_NOOP("FullscreenUI", "Navigate");
TRANSLATE_NOOP("FullscreenUI", "No Binding");
TRANSLATE_NOOP("FullscreenUI", "No Game Selected");
TRANSLATE_NOOP("FullscreenUI", "No cheats found for {}.");
TRANSLATE_NOOP("FullscreenUI", "No input profiles available.");
TRANSLATE_NOOP("FullscreenUI", "No resume save state found.");
TRANSLATE_NOOP("FullscreenUI", "No save present in this slot.");
TRANSLATE_NOOP("FullscreenUI", "No save states found.");
TRANSLATE_NOOP("FullscreenUI", "None (Double Speed)");
TRANSLATE_NOOP("FullscreenUI", "None (Normal Speed)");
TRANSLATE_NOOP("FullscreenUI", "Not Logged In");
TRANSLATE_NOOP("FullscreenUI", "Not Scanning Subdirectories");
TRANSLATE_NOOP("FullscreenUI", "OK");
TRANSLATE_NOOP("FullscreenUI", "OSD Scale");
TRANSLATE_NOOP("FullscreenUI", "On-Screen Display");
TRANSLATE_NOOP("FullscreenUI", "Open Containing Directory");
TRANSLATE_NOOP("FullscreenUI", "Open in File Browser");
TRANSLATE_NOOP("FullscreenUI", "Operations");
TRANSLATE_NOOP("FullscreenUI", "Optimal Frame Pacing");
TRANSLATE_NOOP("FullscreenUI", "Options");
TRANSLATE_NOOP("FullscreenUI", "Output Latency");
TRANSLATE_NOOP("FullscreenUI", "Output Volume");
TRANSLATE_NOOP("FullscreenUI", "Overclocking Percentage");
TRANSLATE_NOOP("FullscreenUI", "Overlays or replaces normal triangle drawing with a wireframe/line view.");
TRANSLATE_NOOP("FullscreenUI", "PGXP (Precision Geometry Transform Pipeline)");
TRANSLATE_NOOP("FullscreenUI", "PGXP Depth Clear Threshold");
TRANSLATE_NOOP("FullscreenUI", "PGXP Geometry Correction");
TRANSLATE_NOOP("FullscreenUI", "PGXP Geometry Tolerance");
TRANSLATE_NOOP("FullscreenUI", "PGXP Settings");
TRANSLATE_NOOP("FullscreenUI", "Parent Directory");
TRANSLATE_NOOP("FullscreenUI", "Patches");
TRANSLATE_NOOP("FullscreenUI", "Patches the BIOS to skip the boot animation. Safe to enable.");
TRANSLATE_NOOP("FullscreenUI", "Path");
TRANSLATE_NOOP("FullscreenUI", "Pause On Focus Loss");
TRANSLATE_NOOP("FullscreenUI", "Pause On Start");
TRANSLATE_NOOP("FullscreenUI", "Pauses the emulator when a game is started.");
TRANSLATE_NOOP("FullscreenUI", "Pauses the emulator when you minimize the window or switch to another application, and unpauses when you switch back.");
TRANSLATE_NOOP("FullscreenUI", "Per-Game Configuration");
TRANSLATE_NOOP("FullscreenUI", "Per-game controller configuration initialized with global settings.");
TRANSLATE_NOOP("FullscreenUI", "Performance enhancement - jumps directly between blocks instead of returning to the dispatcher.");
TRANSLATE_NOOP("FullscreenUI", "Perspective Correct Colors");
TRANSLATE_NOOP("FullscreenUI", "Perspective Correct Textures");
TRANSLATE_NOOP("FullscreenUI", "Plays sound effects for events such as achievement unlocks and leaderboard submissions.");
TRANSLATE_NOOP("FullscreenUI", "Port {} Controller Type");
TRANSLATE_NOOP("FullscreenUI", "Position");
TRANSLATE_NOOP("FullscreenUI", "Post-Processing Settings");
TRANSLATE_NOOP("FullscreenUI", "Post-processing chain cleared.");
TRANSLATE_NOOP("FullscreenUI", "Post-processing shaders reloaded.");
TRANSLATE_NOOP("FullscreenUI", "Preload Images to RAM");
TRANSLATE_NOOP("FullscreenUI", "Preload Replacement Textures");
TRANSLATE_NOOP("FullscreenUI", "Presents frames on a background thread when fast forwarding or vsync is disabled.");
TRANSLATE_NOOP("FullscreenUI", "Preserve Projection Precision");
TRANSLATE_NOOP("FullscreenUI", "Prevents the emulator from producing any audible sound.");
TRANSLATE_NOOP("FullscreenUI", "Prevents the screen saver from activating and the host from sleeping while emulation is running.");
TRANSLATE_NOOP("FullscreenUI", "Provides vibration and LED control support over Bluetooth.");
TRANSLATE_NOOP("FullscreenUI", "Push a controller button or axis now.");
TRANSLATE_NOOP("FullscreenUI", "Quick Save");
TRANSLATE_NOOP("FullscreenUI", "RAIntegration is being used instead of the built-in achievements implementation.");
TRANSLATE_NOOP("FullscreenUI", "Read Speedup");
TRANSLATE_NOOP("FullscreenUI", "Readahead Sectors");
TRANSLATE_NOOP("FullscreenUI", "Recompiler Fast Memory Access");
TRANSLATE_NOOP("FullscreenUI", "Reduce Input Latency");
TRANSLATE_NOOP("FullscreenUI", "Reduces \"wobbly\" polygons by attempting to preserve the fractional component through memory transfers.");
TRANSLATE_NOOP("FullscreenUI", "Reduces hitches in emulation by reading/decompressing CD data asynchronously on a worker thread.");
TRANSLATE_NOOP("FullscreenUI", "Reduces input latency by delaying the start of frame until closer to the presentation time.");
TRANSLATE_NOOP("FullscreenUI", "Reduces polygon Z-fighting through depth testing. Low compatibility with games.");
TRANSLATE_NOOP("FullscreenUI", "Region");
TRANSLATE_NOOP("FullscreenUI", "Region: ");
TRANSLATE_NOOP("FullscreenUI", "Release Date: %s");
TRANSLATE_NOOP("FullscreenUI", "Reload Shaders");
TRANSLATE_NOOP("FullscreenUI", "Reloads the shaders from disk, applying any changes.");
TRANSLATE_NOOP("FullscreenUI", "Remove From Chain");
TRANSLATE_NOOP("FullscreenUI", "Remove From List");
TRANSLATE_NOOP("FullscreenUI", "Removed stage {} ({}).");
TRANSLATE_NOOP("FullscreenUI", "Removes this shader from the chain.");
TRANSLATE_NOOP("FullscreenUI", "Renames existing save states when saving to a backup file.");
TRANSLATE_NOOP("FullscreenUI", "Rendering");
TRANSLATE_NOOP("FullscreenUI", "Replaces these settings with a previously saved input profile.");
TRANSLATE_NOOP("FullscreenUI", "Rescan All Games");
TRANSLATE_NOOP("FullscreenUI", "Reset Memory Card Directory");
TRANSLATE_NOOP("FullscreenUI", "Reset Play Time");
TRANSLATE_NOOP("FullscreenUI", "Reset Settings");
TRANSLATE_NOOP("FullscreenUI", "Reset System");
TRANSLATE_NOOP("FullscreenUI", "Resets all configuration to defaults (including bindings).");
TRANSLATE_NOOP("FullscreenUI", "Resets memory card directory to default (user directory).");
TRANSLATE_NOOP("FullscreenUI", "Resolution change will be applied after restarting.");
TRANSLATE_NOOP("FullscreenUI", "Restores the state of the system prior to the last state loaded.");
TRANSLATE_NOOP("FullscreenUI", "Resume Game");
TRANSLATE_NOOP("FullscreenUI", "Resume Last Session");
TRANSLATE_NOOP("FullscreenUI", "Return To Game");
TRANSLATE_NOOP("FullscreenUI", "Leave DuckStation.");
TRANSLATE_NOOP("FullscreenUI", "Return to the previous menu.");
TRANSLATE_NOOP("FullscreenUI", "Reverses the game list sort order from the default (usually ascending to descending).");
TRANSLATE_NOOP("FullscreenUI", "Rewind Save Frequency");
TRANSLATE_NOOP("FullscreenUI", "Rewind Save Slots");
TRANSLATE_NOOP("FullscreenUI", "Rewind for {0} frames, lasting {1:.2f} seconds will require up to {2} MB of RAM and {3} MB of VRAM.");
TRANSLATE_NOOP("FullscreenUI", "Rewind is disabled because runahead is enabled. Runahead will significantly increase system requirements.");
TRANSLATE_NOOP("FullscreenUI", "Rewind is not enabled. Please note that enabling rewind may significantly increase system requirements.");
TRANSLATE_NOOP("FullscreenUI", "Rich presence inactive or unsupported.");
TRANSLATE_NOOP("FullscreenUI", "Runahead");
TRANSLATE_NOOP("FullscreenUI", "Runahead/Rewind");
TRANSLATE_NOOP("FullscreenUI", "Runs the software renderer in parallel for VRAM readbacks. On some systems, this may result in greater performance.");
TRANSLATE_NOOP("FullscreenUI", "SDL DualShock 4 / DualSense Enhanced Mode");
TRANSLATE_NOOP("FullscreenUI", "Save Profile");
TRANSLATE_NOOP("FullscreenUI", "Save Screenshot");
TRANSLATE_NOOP("FullscreenUI", "Save State");
TRANSLATE_NOOP("FullscreenUI", "Save State On Exit");
TRANSLATE_NOOP("FullscreenUI", "Saved {:%c}");
TRANSLATE_NOOP("FullscreenUI", "Saves state periodically so you can rewind any mistakes while playing.");
TRANSLATE_NOOP("FullscreenUI", "Scaled Dithering");
TRANSLATE_NOOP("FullscreenUI", "Scales internal VRAM resolution by the specified multiplier. Some games require 1x VRAM resolution.");
TRANSLATE_NOOP("FullscreenUI", "Scales the dithering pattern with the internal rendering resolution, making it less noticeable. Usually safe to enable.");
TRANSLATE_NOOP("FullscreenUI", "Scaling");
TRANSLATE_NOOP("FullscreenUI", "Scan For New Games");
TRANSLATE_NOOP("FullscreenUI", "Scanning Subdirectories");
TRANSLATE_NOOP("FullscreenUI", "Screen Display");
TRANSLATE_NOOP("FullscreenUI", "Screenshot Format");
TRANSLATE_NOOP("FullscreenUI", "Screenshot Quality");
TRANSLATE_NOOP("FullscreenUI", "Screenshot Size");
TRANSLATE_NOOP("FullscreenUI", "Search Directories");
TRANSLATE_NOOP("FullscreenUI", "Seek Speedup");
TRANSLATE_NOOP("FullscreenUI", "Select");
TRANSLATE_NOOP("FullscreenUI", "Select Device");
TRANSLATE_NOOP("FullscreenUI", "Select Disc Drive");
TRANSLATE_NOOP("FullscreenUI", "Select Disc Image");
TRANSLATE_NOOP("FullscreenUI", "Select Game");
TRANSLATE_NOOP("FullscreenUI", "Select Macro {} Binds");
TRANSLATE_NOOP("FullscreenUI", "Select State");
TRANSLATE_NOOP("FullscreenUI", "Selects the GPU to use for rendering.");
TRANSLATE_NOOP("FullscreenUI", "Selects the percentage of the normal clock speed the emulated hardware will run at.");
TRANSLATE_NOOP("FullscreenUI", "Selects the quality at which screenshots will be compressed.");
TRANSLATE_NOOP("FullscreenUI", "Selects the resolution scale that will be applied to the final image. 1x will downsample to the original console resolution.");
TRANSLATE_NOOP("FullscreenUI", "Selects the resolution to use in fullscreen modes.");
TRANSLATE_NOOP("FullscreenUI", "Selects the view that the game list will open to.");
TRANSLATE_NOOP("FullscreenUI", "Serial");
TRANSLATE_NOOP("FullscreenUI", "Session: {}");
TRANSLATE_NOOP("FullscreenUI", "Set Input Binding");
TRANSLATE_NOOP("FullscreenUI", "Set VRAM Write Dump Alpha Channel");
TRANSLATE_NOOP("FullscreenUI", "Sets a threshold for discarding precise values when exceeded. May help with glitches in some games.");
TRANSLATE_NOOP("FullscreenUI", "Sets a threshold for discarding the emulated depth buffer. May help in some games.");
TRANSLATE_NOOP("FullscreenUI", "Sets the fast forward speed. It is not guaranteed that this speed will be reached on all systems.");
TRANSLATE_NOOP("FullscreenUI", "Sets the target emulation speed. It is not guaranteed that this speed will be reached on all systems.");
TRANSLATE_NOOP("FullscreenUI", "Sets the turbo speed. It is not guaranteed that this speed will be reached on all systems.");
TRANSLATE_NOOP("FullscreenUI", "Sets the verbosity of messages logged. Higher levels will log more messages.");
TRANSLATE_NOOP("FullscreenUI", "Sets which sort of memory card image will be used for slot {}.");
TRANSLATE_NOOP("FullscreenUI", "Setting {} binding {}.");
TRANSLATE_NOOP("FullscreenUI", "Settings");
TRANSLATE_NOOP("FullscreenUI", "Settings and Operations");
TRANSLATE_NOOP("FullscreenUI", "Shader {} added as stage {}.");
TRANSLATE_NOOP("FullscreenUI", "Shared Card Name");
TRANSLATE_NOOP("FullscreenUI", "Show CPU Usage");
TRANSLATE_NOOP("FullscreenUI", "Show Controller Input");
TRANSLATE_NOOP("FullscreenUI", "Show Enhancement Settings");
TRANSLATE_NOOP("FullscreenUI", "Show FPS");
TRANSLATE_NOOP("FullscreenUI", "Show Frame Times");
TRANSLATE_NOOP("FullscreenUI", "Show GPU Statistics");
TRANSLATE_NOOP("FullscreenUI", "Show GPU Usage");
TRANSLATE_NOOP("FullscreenUI", "Show Latency Statistics");
TRANSLATE_NOOP("FullscreenUI", "Show OSD Messages");
TRANSLATE_NOOP("FullscreenUI", "Show Resolution");
TRANSLATE_NOOP("FullscreenUI", "Show Speed");
TRANSLATE_NOOP("FullscreenUI", "Show Status Indicators");
TRANSLATE_NOOP("FullscreenUI", "Shows a visual history of frame times in the upper-left corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows enhancement settings in the bottom-right corner of the screen.");
TRANSLATE_NOOP("FullscreenUI", "Shows icons in the lower-right corner of the screen when a challenge/primed achievement is active.");
TRANSLATE_NOOP("FullscreenUI", "Shows information about input and audio latency in the top-right corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows information about the emulated GPU in the top-right corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows on-screen-display messages when events occur.");
TRANSLATE_NOOP("FullscreenUI", "Shows persistent icons when turbo is active or when paused.");
TRANSLATE_NOOP("FullscreenUI", "Shows the current controller state of the system in the bottom-left corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows the current emulation speed of the system in the top-right corner of the display as a percentage.");
TRANSLATE_NOOP("FullscreenUI", "Shows the current rendering resolution of the system in the top-right corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows the game you are currently playing as part of your profile in Discord.");
TRANSLATE_NOOP("FullscreenUI", "Shows the host's CPU usage based on threads in the top-right corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows the host's GPU usage in the top-right corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Shows the number of frames (or v-syncs) displayed per second by the system in the top-right corner of the display.");
TRANSLATE_NOOP("FullscreenUI", "Simulates the CPU's instruction cache in the recompiler. Can help with games running too fast.");
TRANSLATE_NOOP("FullscreenUI", "Simulates the region check present in original, unmodified consoles.");
TRANSLATE_NOOP("FullscreenUI", "Simulates the system ahead of time and rolls back/replays to reduce input lag. Very high system requirements.");
TRANSLATE_NOOP("FullscreenUI", "Slow Boot");
TRANSLATE_NOOP("FullscreenUI", "Smooths out blockyness between colour transitions in 24-bit content, usually FMVs. Only applies to the hardware renderers.");
TRANSLATE_NOOP("FullscreenUI", "Smooths out the blockiness of magnified textures on 3D objects.");
TRANSLATE_NOOP("FullscreenUI", "Sort By");
TRANSLATE_NOOP("FullscreenUI", "Sort Reversed");
TRANSLATE_NOOP("FullscreenUI", "Sound Effects");
TRANSLATE_NOOP("FullscreenUI", "Specifies the amount of buffer time added, which reduces the additional sleep time introduced.");
TRANSLATE_NOOP("FullscreenUI", "Spectator Mode");
TRANSLATE_NOOP("FullscreenUI", "Speed Control");
TRANSLATE_NOOP("FullscreenUI", "Speeds up CD-ROM reads by the specified factor. May improve loading speeds in some games, and break others.");
TRANSLATE_NOOP("FullscreenUI", "Speeds up CD-ROM seeks by the specified factor. May improve loading speeds in some games, and break others.");
TRANSLATE_NOOP("FullscreenUI", "Stage {}: {}");
TRANSLATE_NOOP("FullscreenUI", "Start BIOS");
TRANSLATE_NOOP("FullscreenUI", "Start Disc");
TRANSLATE_NOOP("FullscreenUI", "Start File");
TRANSLATE_NOOP("FullscreenUI", "Start Fullscreen");
TRANSLATE_NOOP("FullscreenUI", "Start Game");
TRANSLATE_NOOP("FullscreenUI", "Start a game from a disc in your PC's DVD drive.");
TRANSLATE_NOOP("FullscreenUI", "Start the console without any disc inserted.");
TRANSLATE_NOOP("FullscreenUI", "Stores the current settings to an input profile.");
TRANSLATE_NOOP("FullscreenUI", "Stretch Display Vertically");
TRANSLATE_NOOP("FullscreenUI", "Stretch Mode");
TRANSLATE_NOOP("FullscreenUI", "Stretches the display to match the aspect ratio by multiplying vertically instead of horizontally.");
TRANSLATE_NOOP("FullscreenUI", "Summary");
TRANSLATE_NOOP("FullscreenUI", "Switches back to 4:3 display aspect ratio when displaying 24-bit content, usually FMVs.");
TRANSLATE_NOOP("FullscreenUI", "Switches between full screen and windowed when the window is double-clicked.");
TRANSLATE_NOOP("FullscreenUI", "Sync To Host Refresh Rate");
TRANSLATE_NOOP("FullscreenUI", "Synchronizes presentation of the console's frames to the host. GSync/FreeSync users should enable Optimal Frame Pacing instead.");
TRANSLATE_NOOP("FullscreenUI", "Temporarily disables all enhancements, useful when testing.");
TRANSLATE_NOOP("FullscreenUI", "Test Unofficial Achievements");
TRANSLATE_NOOP("FullscreenUI", "Texture Dumping");
TRANSLATE_NOOP("FullscreenUI", "Texture Filtering");
TRANSLATE_NOOP("FullscreenUI", "Texture Replacements");
TRANSLATE_NOOP("FullscreenUI", "The SDL input source supports most controllers.");
TRANSLATE_NOOP("FullscreenUI", "The XInput source provides support for XBox 360/XBox One/XBox Series controllers.");
TRANSLATE_NOOP("FullscreenUI", "The audio backend determines how frames produced by the emulator are submitted to the host.");
TRANSLATE_NOOP("FullscreenUI", "The selected memory card image will be used in shared mode for this slot.");
TRANSLATE_NOOP("FullscreenUI", "This game has no achievements.");
TRANSLATE_NOOP("FullscreenUI", "This game has no leaderboards.");
TRANSLATE_NOOP("FullscreenUI", "Threaded Presentation");
TRANSLATE_NOOP("FullscreenUI", "Threaded Rendering");
TRANSLATE_NOOP("FullscreenUI", "Time Played");
TRANSLATE_NOOP("FullscreenUI", "Time Played: %s");
TRANSLATE_NOOP("FullscreenUI", "Timing out in {:.0f} seconds...");
TRANSLATE_NOOP("FullscreenUI", "Title");
TRANSLATE_NOOP("FullscreenUI", "Toggle Analog");
TRANSLATE_NOOP("FullscreenUI", "Toggle Fast Forward");
TRANSLATE_NOOP("FullscreenUI", "Toggle Fullscreen");
TRANSLATE_NOOP("FullscreenUI", "Toggle every %d frames");
TRANSLATE_NOOP("FullscreenUI", "True Color Debanding");
TRANSLATE_NOOP("FullscreenUI", "True Color Rendering");
TRANSLATE_NOOP("FullscreenUI", "Turbo Speed");
TRANSLATE_NOOP("FullscreenUI", "Type");
TRANSLATE_NOOP("FullscreenUI", "UI Language");
TRANSLATE_NOOP("FullscreenUI", "Uncompressed Size");
TRANSLATE_NOOP("FullscreenUI", "Uncompressed Size: %.2f MB");
TRANSLATE_NOOP("FullscreenUI", "Undo Load State");
TRANSLATE_NOOP("FullscreenUI", "Unknown");
TRANSLATE_NOOP("FullscreenUI", "Unknown File Size");
TRANSLATE_NOOP("FullscreenUI", "Unlimited");
TRANSLATE_NOOP("FullscreenUI", "Use Blit Swap Chain");
TRANSLATE_NOOP("FullscreenUI", "Use Debug GPU Device");
TRANSLATE_NOOP("FullscreenUI", "Use Global Setting");
TRANSLATE_NOOP("FullscreenUI", "Use Light Theme");
TRANSLATE_NOOP("FullscreenUI", "Use Single Card For Multi-Disc Games");
TRANSLATE_NOOP("FullscreenUI", "Use Software Renderer For Readbacks");
TRANSLATE_NOOP("FullscreenUI", "Username: {}");
TRANSLATE_NOOP("FullscreenUI", "Uses PGXP for all instructions, not just memory operations.");
TRANSLATE_NOOP("FullscreenUI", "Uses a blit presentation model instead of flipping. This may be needed on some systems.");
TRANSLATE_NOOP("FullscreenUI", "Uses a light coloured theme instead of the default dark theme.");
TRANSLATE_NOOP("FullscreenUI", "Uses a second thread for drawing graphics. Speed boost, and safe to use.");
TRANSLATE_NOOP("FullscreenUI", "Uses game-specific settings for controllers for this game.");
TRANSLATE_NOOP("FullscreenUI", "Uses perspective-correct interpolation for colors, which can improve visuals in some games.");
TRANSLATE_NOOP("FullscreenUI", "Uses perspective-correct interpolation for texture coordinates, straightening out warped textures.");
TRANSLATE_NOOP("FullscreenUI", "Uses screen positions to resolve PGXP data. May improve visuals in some games.");
TRANSLATE_NOOP("FullscreenUI", "Value: {} | Default: {} | Minimum: {} | Maximum: {}");
TRANSLATE_NOOP("FullscreenUI", "Vertical Sync (VSync)");
TRANSLATE_NOOP("FullscreenUI", "When enabled and logged in, DuckStation will scan for achievements on startup.");
TRANSLATE_NOOP("FullscreenUI", "When enabled, DuckStation will assume all achievements are locked and not send any unlock notifications to the server.");
TRANSLATE_NOOP("FullscreenUI", "When enabled, DuckStation will list achievements from unofficial sets. These achievements are not tracked by RetroAchievements.");
TRANSLATE_NOOP("FullscreenUI", "When enabled, each session will behave as if no achievements have been unlocked.");
TRANSLATE_NOOP("FullscreenUI", "When enabled, memory cards and controllers will be overwritten when save states are loaded.");
TRANSLATE_NOOP("FullscreenUI", "When enabled, per-game settings will be applied, and incompatible enhancements will be disabled.");
TRANSLATE_NOOP("FullscreenUI", "When enabled, the minimum supported output latency will be used for the host API.");
TRANSLATE_NOOP("FullscreenUI", "When playing a multi-disc game and using per-game (title) memory cards, use a single memory card for all discs.");
TRANSLATE_NOOP("FullscreenUI", "When this option is chosen, the clock speed set below will be used.");
TRANSLATE_NOOP("FullscreenUI", "Widescreen Hack");
TRANSLATE_NOOP("FullscreenUI", "Wireframe Rendering");
TRANSLATE_NOOP("FullscreenUI", "Writes textures which can be replaced to the dump directory.");
TRANSLATE_NOOP("FullscreenUI", "\"Challenge\" mode for achievements, including leaderboard tracking. Disables save state, cheats, and slowdown functions.");
TRANSLATE_NOOP("FullscreenUI", "\"PlayStation\" and \"PSX\" are registered trademarks of Sony Interactive Entertainment Europe Limited. This software is not affiliated in any way with Sony Interactive Entertainment.");
TRANSLATE_NOOP("FullscreenUI", "{:%H:%M}");
TRANSLATE_NOOP("FullscreenUI", "{:%Y-%m-%d %H:%M:%S}");
TRANSLATE_NOOP("FullscreenUI", "{} Frames");
TRANSLATE_NOOP("FullscreenUI", "{} deleted.");
TRANSLATE_NOOP("FullscreenUI", "{} does not exist.");
TRANSLATE_NOOP("FullscreenUI", "{} is not a valid disc image.");
// TRANSLATION-STRING-AREA-END
#endif
