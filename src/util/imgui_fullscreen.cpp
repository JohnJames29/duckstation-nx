// SPDX-FileCopyrightText: 2019-2024 Connor McLaughlin <stenzek@gmail.com>
// SPDX-License-Identifier: (GPL-3.0 OR CC-BY-NC-ND-4.0)

#define IMGUI_DEFINE_MATH_OPERATORS

#include "imgui_fullscreen.h"
#include "gpu_device.h"
#include "image.h"
#include "imgui_animated.h"
#include "nx_slider.h"
#ifdef __SWITCH__
#include "switch_input_source.h"
#include "switch_ui_audio.h"
#endif

#include "common/assert.h"
#include "common/easing.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/log.h"
#include "common/lru_cache.h"
#include "common/path.h"
#include "common/string_util.h"
#include "common/threading.h"
#include "common/timer.h"

#include "core/host.h"

#include "fmt/core.h"

#include "IconsFontAwesome5.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"

#include <array>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include <variant>

Log_SetChannel(ImGuiFullscreen);

namespace ImGuiFullscreen {
using MessageDialogCallbackVariant = std::variant<InfoMessageDialogCallback, ConfirmMessageDialogCallback, MessageDialogCallback>;

static constexpr float MENU_BACKGROUND_ANIMATION_TIME = 0.5f;

static std::optional<RGBA8Image> LoadTextureImage(const char* path);
static std::shared_ptr<GPUTexture> UploadTexture(const char* path, const RGBA8Image& image);
static void TextureLoaderThread();

static void DrawFileSelector();
static void DrawChoiceDialog();
static void DrawInputDialog();
static void DrawMessageDialog();
static void DrawBackgroundProgressDialogs(ImVec2& position, float spacing);
static void DrawNotifications(ImVec2& position, float spacing);
static void DrawToast();
static bool MenuButtonFrame(const char* str_id, bool enabled, float height, bool* visible, bool* hovered, ImRect* bb,
                            ImGuiButtonFlags flags = 0, float hover_alpha = 1.0f, bool play_confirm_sfx = true);
static void PopulateFileSelectorItems();
static void SetFileSelectorDirectory(std::string dir);
static ImGuiID GetBackgroundProgressID(const char* str_id);

ImFont* g_standard_font = nullptr;
ImFont* g_medium_font = nullptr;
ImFont* g_large_font = nullptr;
ImFont* g_icon_font = nullptr;

float g_layout_scale = 1.0f;
float g_rcp_layout_scale = 1.0f;
float g_layout_padding_left = 0.0f;
float g_layout_padding_top = 0.0f;

ImVec4 UIBackgroundColor;
ImVec4 UIBackgroundTextColor;
ImVec4 UIBackgroundLineColor;
ImVec4 UIBackgroundHighlightColor;
ImVec4 UIPopupBackgroundColor;
ImVec4 UIDisabledColor;
ImVec4 UIPrimaryColor;
ImVec4 UIPrimaryLightColor;
ImVec4 UIPrimaryDarkColor;
ImVec4 UIPrimaryTextColor;
ImVec4 UITextHighlightColor;
ImVec4 UIPrimaryLineColor;
ImVec4 UISecondaryColor;
ImVec4 UISecondaryWeakColor;
ImVec4 UISecondaryStrongColor;
ImVec4 UISecondaryTextColor;

static u32 s_menu_button_index = 0;
static u32 s_close_button_state = 0;
static bool s_focus_reset_queued = false;
static bool s_light_theme = false;
static bool s_anniversary_theme = false;

static LRUCache<std::string, std::shared_ptr<GPUTexture>> s_texture_cache(128, true);
static std::shared_ptr<GPUTexture> s_placeholder_texture;
static std::atomic_bool s_texture_load_thread_quit{false};
static std::mutex s_texture_load_mutex;
static std::condition_variable s_texture_load_cv;
static std::deque<std::string> s_texture_load_queue;
static std::deque<std::pair<std::string, RGBA8Image>> s_texture_upload_queue;
static std::thread s_texture_load_thread;

static SmallString s_fullscreen_footer_text;
static SmallString s_last_fullscreen_footer_text;
static float s_fullscreen_text_change_time;
#ifdef __SWITCH__
static ImGuiFullscreen::SwitchFooterCallback s_switch_footer_renderer = nullptr;
#endif

static bool s_choice_dialog_open = false;
static bool s_choice_dialog_checkable = false;
static std::string s_choice_dialog_title;
static ChoiceDialogOptions s_choice_dialog_options;
static ChoiceDialogCallback s_choice_dialog_callback;
static std::optional<ImRect> s_choice_dialog_anchor;
static float s_choice_dialog_open_t = 1.0f;
static bool s_reduce_animations = false;
static bool s_suppress_background_progress = false;
static ImGuiID s_enum_choice_button_id = 0;
static s32 s_enum_choice_button_value = 0;
static bool s_enum_choice_button_set = false;

static bool s_input_dialog_open = false;
static std::string s_input_dialog_title;
static std::string s_input_dialog_message;
static std::string s_input_dialog_caption;
static std::string s_input_dialog_text;
static std::string s_input_dialog_ok_text;
static InputStringDialogCallback s_input_dialog_callback;

static bool s_message_dialog_open = false;
static bool s_message_dialog_scrollable = false;
static float s_message_dialog_open_t = 1.0f;
static std::string s_message_dialog_title;
static std::string s_message_dialog_message;
static std::array<std::string, 3> s_message_dialog_buttons;
static MessageDialogCallbackVariant s_message_dialog_callback;

static ImAnimatedVec2 s_menu_button_frame_min_animated;
static ImAnimatedVec2 s_menu_button_frame_max_animated;
static bool s_had_hovered_menu_item = false;
static bool s_has_hovered_menu_item = false;
static bool s_rendered_menu_item_border = false;
static ImGuiID s_hovered_menu_window_id = 0;

namespace {
struct FileSelectorItem
{
  FileSelectorItem() = default;
  FileSelectorItem(std::string display_name_, std::string full_path_, bool is_file_)
    : display_name(std::move(display_name_)), full_path(std::move(full_path_)), is_file(is_file_)
  {
  }
  FileSelectorItem(const FileSelectorItem&) = default;
  FileSelectorItem(FileSelectorItem&&) = default;
  ~FileSelectorItem() = default;

  FileSelectorItem& operator=(const FileSelectorItem&) = default;
  FileSelectorItem& operator=(FileSelectorItem&&) = default;

  std::string display_name;
  std::string full_path;
  bool is_file;
};
} // namespace

static bool s_file_selector_open = false;
static bool s_file_selector_directory = false;
static float s_file_selector_open_t = 1.0f;
static std::string s_file_selector_title;
static ImGuiFullscreen::FileSelectorCallback s_file_selector_callback;
static std::string s_file_selector_current_directory;
static std::vector<std::string> s_file_selector_filters;
static std::vector<FileSelectorItem> s_file_selector_items;

static constexpr float NOTIFICATION_FADE_IN_TIME = 0.2f;
static constexpr float NOTIFICATION_FADE_OUT_TIME = 0.8f;

namespace {
struct Notification
{
  std::string key;
  std::string title;
  std::string text;
  std::string badge_path;
  Common::Timer::Value start_time;
  Common::Timer::Value move_time;
  float duration;
  float target_y;
  float last_y;
};
} // namespace

static std::vector<Notification> s_notifications;

static std::string s_toast_title;
static std::string s_toast_message;
static Common::Timer::Value s_toast_start_time;
static float s_toast_duration;

namespace {
struct BackgroundProgressDialogData
{
  std::string message;
  ImGuiID id;
  s32 min;
  s32 max;
  s32 value;
};
} // namespace

static std::vector<BackgroundProgressDialogData> s_background_progress_dialogs;
static std::mutex s_background_progress_lock;
} // namespace ImGuiFullscreen

void ImGuiFullscreen::SetFonts(ImFont* standard_font, ImFont* medium_font, ImFont* large_font)
{
  g_standard_font = standard_font;
  g_medium_font = medium_font;
  g_large_font = large_font;
}

bool ImGuiFullscreen::Initialize(const char* placeholder_image_path)
{
  s_focus_reset_queued = true;
  s_close_button_state = 0;

  s_placeholder_texture = LoadTexture(placeholder_image_path);
  if (!s_placeholder_texture)
  {
    Log_ErrorPrintf("Missing placeholder texture '%s', cannot continue", placeholder_image_path);
    return false;
  }

  s_texture_load_thread_quit.store(false, std::memory_order_release);
  s_texture_load_thread = std::thread(TextureLoaderThread);
  ResetMenuButtonFrame();
  return true;
}

void ImGuiFullscreen::Shutdown()
{
  if (s_texture_load_thread.joinable())
  {
    {
      std::unique_lock lock(s_texture_load_mutex);
      s_texture_load_thread_quit.store(true, std::memory_order_release);
      s_texture_load_cv.notify_one();
    }
    s_texture_load_thread.join();
  }

  s_texture_upload_queue.clear();
  s_placeholder_texture.reset();
  g_standard_font = nullptr;
  g_medium_font = nullptr;
  g_large_font = nullptr;

  s_texture_cache.Clear();

  s_notifications.clear();
  s_background_progress_dialogs.clear();
  s_fullscreen_footer_text.clear();
  s_last_fullscreen_footer_text.clear();
  s_fullscreen_text_change_time = 0.0f;
  CloseInputDialog();
  CloseMessageDialog();
  s_choice_dialog_open = false;
  s_choice_dialog_checkable = false;
  s_choice_dialog_title = {};
  s_choice_dialog_options.clear();
  s_choice_dialog_callback = {};
  s_enum_choice_button_id = 0;
  s_enum_choice_button_value = 0;
  s_enum_choice_button_set = false;
  s_file_selector_open = false;
  s_file_selector_directory = false;
  s_file_selector_title = {};
  s_file_selector_callback = {};
  s_file_selector_current_directory = {};
  s_file_selector_filters.clear();
  s_file_selector_items.clear();
  s_message_dialog_open = false;
  s_message_dialog_title = {};
  s_message_dialog_message = {};
  s_message_dialog_buttons = {};
  s_message_dialog_callback = {};
}

const std::shared_ptr<GPUTexture>& ImGuiFullscreen::GetPlaceholderTexture()
{
  return s_placeholder_texture;
}

std::optional<RGBA8Image> ImGuiFullscreen::LoadTextureImage(const char* path)
{
  std::optional<RGBA8Image> image;
  if (Path::IsAbsolute(path))
  {
    Error error;
    auto fp = FileSystem::OpenManagedCFile(path, "rb", &error);
    if (fp)
    {
      image = RGBA8Image();
      if (!image->LoadFromFile(path, fp.get()))
        Log_ErrorFmt("Failed to read texture file '{}'", path);
    }
    else
    {
      Log_ErrorFmt("Failed to open texture file '{}': {}", path, error.GetDescription());
    }
  }
  else
  {
    std::optional<std::vector<u8>> data = Host::ReadResourceFile(path, true);
    if (data.has_value())
    {
      image = RGBA8Image();
      if (!image->LoadFromBuffer(path, data->data(), data->size()))
      {
        Log_ErrorFmt("Failed to read texture resource '{}'", path);
        image.reset();
      }
    }
    else
    {
      Log_ErrorFmt("Failed to open texture resource '{}'", path);
    }
  }

  return image;
}

std::shared_ptr<GPUTexture> ImGuiFullscreen::UploadTexture(const char* path, const RGBA8Image& image)
{
  std::unique_ptr<GPUTexture> texture =
    g_gpu_device->FetchTexture(image.GetWidth(), image.GetHeight(), 1, 1, 1, GPUTexture::Type::Texture,
                               GPUTexture::Format::RGBA8, image.GetPixels(), image.GetPitch());
  if (!texture)
  {
    Log_ErrorPrintf("failed to create %ux%u texture for resource", image.GetWidth(), image.GetHeight());
    return {};
  }

  Log_DevPrintf("Uploaded texture resource '%s' (%ux%u)", path, image.GetWidth(), image.GetHeight());
  return std::shared_ptr<GPUTexture>(texture.release(), GPUDevice::PooledTextureDeleter());
}

std::shared_ptr<GPUTexture> ImGuiFullscreen::LoadTexture(const std::string_view& path)
{
  std::string path_str(path);
  std::optional<RGBA8Image> image(LoadTextureImage(path_str.c_str()));
  if (image.has_value())
  {
    std::shared_ptr<GPUTexture> ret(UploadTexture(path_str.c_str(), image.value()));
    if (ret)
      return ret;
  }

  return s_placeholder_texture;
}

GPUTexture* ImGuiFullscreen::GetCachedTexture(const std::string_view& name)
{
  std::shared_ptr<GPUTexture>* tex_ptr = s_texture_cache.Lookup(name);
  if (!tex_ptr)
  {
    std::shared_ptr<GPUTexture> tex(LoadTexture(name));
    tex_ptr = s_texture_cache.Insert(std::string(name), std::move(tex));
  }

  return tex_ptr->get();
}

GPUTexture* ImGuiFullscreen::GetCachedTextureAsync(const std::string_view& name)
{
  std::shared_ptr<GPUTexture>* tex_ptr = s_texture_cache.Lookup(name);
  if (!tex_ptr)
  {
    // insert the placeholder
    tex_ptr = s_texture_cache.Insert(std::string(name), s_placeholder_texture);

    // queue the actual load
    std::unique_lock lock(s_texture_load_mutex);
    s_texture_load_queue.emplace_back(name);
    s_texture_load_cv.notify_one();
  }

  return tex_ptr->get();
}

bool ImGuiFullscreen::InvalidateCachedTexture(const std::string& path)
{
  return s_texture_cache.Remove(path);
}

void ImGuiFullscreen::UploadAsyncTextures()
{
  std::unique_lock lock(s_texture_load_mutex);
  while (!s_texture_upload_queue.empty())
  {
    std::pair<std::string, RGBA8Image> it(std::move(s_texture_upload_queue.front()));
    s_texture_upload_queue.pop_front();
    lock.unlock();

    std::shared_ptr<GPUTexture> tex = UploadTexture(it.first.c_str(), it.second);
    if (tex)
      s_texture_cache.Insert(std::move(it.first), std::move(tex));

    lock.lock();
  }
}

void ImGuiFullscreen::TextureLoaderThread()
{
  Threading::SetNameOfCurrentThread("ImGuiFullscreen Texture Loader");

  std::unique_lock lock(s_texture_load_mutex);

  for (;;)
  {
    s_texture_load_cv.wait(lock, []() {
      return (s_texture_load_thread_quit.load(std::memory_order_acquire) || !s_texture_load_queue.empty());
    });

    if (s_texture_load_thread_quit.load(std::memory_order_acquire))
      break;

    while (!s_texture_load_queue.empty())
    {
      std::string path(std::move(s_texture_load_queue.front()));
      s_texture_load_queue.pop_front();

      lock.unlock();
      std::optional<RGBA8Image> image(LoadTextureImage(path.c_str()));
      lock.lock();

      // don't bother queuing back if it doesn't exist
      if (image)
        s_texture_upload_queue.emplace_back(std::move(path), std::move(image.value()));
    }
  }

  s_texture_load_queue.clear();
}

bool ImGuiFullscreen::UpdateLayoutScale()
{
  static constexpr float LAYOUT_RATIO = LAYOUT_SCREEN_WIDTH / LAYOUT_SCREEN_HEIGHT;
  const ImGuiIO& io = ImGui::GetIO();

  const float screen_width = io.DisplaySize.x;
  const float screen_height = io.DisplaySize.y;
  const float screen_ratio = screen_width / screen_height;
  const float old_scale = g_layout_scale;

  if (screen_ratio > LAYOUT_RATIO)
  {
    // screen is wider, use height, pad width
    g_layout_scale = std::max(screen_height / LAYOUT_SCREEN_HEIGHT, 0.1f);
    g_layout_padding_top = 0.0f;
    g_layout_padding_left = (screen_width - (LAYOUT_SCREEN_WIDTH * g_layout_scale)) / 2.0f;
  }
  else
  {
    // screen is taller, use width, pad height
    g_layout_scale = std::max(screen_width / LAYOUT_SCREEN_WIDTH, 0.1f);
    g_layout_padding_top = (screen_height - (LAYOUT_SCREEN_HEIGHT * g_layout_scale)) / 2.0f;
    g_layout_padding_left = 0.0f;
  }

  g_rcp_layout_scale = 1.0f / g_layout_scale;

  return g_layout_scale != old_scale;
}

ImRect ImGuiFullscreen::CenterImage(const ImVec2& fit_size, const ImVec2& image_size)
{
  const float fit_ar = fit_size.x / fit_size.y;
  const float image_ar = image_size.x / image_size.y;

  ImRect ret;
  if (fit_ar > image_ar)
  {
    // center horizontally
    const float width = fit_size.y * image_ar;
    const float offset = (fit_size.x - width) / 2.0f;
    const float height = fit_size.y;
    ret = ImRect(ImVec2(offset, 0.0f), ImVec2(offset + width, height));
  }
  else
  {
    // center vertically
    const float height = fit_size.x / image_ar;
    const float offset = (fit_size.y - height) / 2.0f;
    const float width = fit_size.x;
    ret = ImRect(ImVec2(0.0f, offset), ImVec2(width, offset + height));
  }

  return ret;
}

ImRect ImGuiFullscreen::CenterImage(const ImRect& fit_rect, const ImVec2& image_size)
{
  ImRect ret(CenterImage(fit_rect.Max - fit_rect.Min, image_size));
  ret.Translate(fit_rect.Min);
  return ret;
}

static bool s_slider_focused_curr = false;
static bool s_slider_focused_prev = false;
static ImGuiID s_touch_slider_id = 0;
static ImGuiID s_mouse_slider_capture_id = 0;
static NXSlider::RepeatController s_slider_repeat;

struct SliderAnimState
{
  float visual_norm = 0.0f;
  float focus_t = 0.0f;
  float drag_t = 0.0f;
  bool initialized = false;
};
static std::unordered_map<ImGuiID, SliderAnimState> s_slider_anims;

void ImGuiFullscreen::BeginLayout()
{
  s_slider_focused_prev = s_slider_focused_curr;
  s_slider_focused_curr = false;
  if (!ImGui::IsMouseDown(0))
    s_mouse_slider_capture_id = 0;
  if (s_slider_repeat.active_id != 0 && !s_slider_focused_prev)
    s_slider_repeat.Reset();
#ifdef __SWITCH__
  SwitchInputSource::BeginSliderTouchFrame();
#endif
  // we evict from the texture cache at the start of the frame, in case we go over mid-frame,
  // we need to keep all those textures alive until the end of the frame
  s_texture_cache.ManualEvict();
  PushResetLayout();
}

void ImGuiFullscreen::EndLayout()
{
  DrawFileSelector();
  DrawChoiceDialog();
  DrawInputDialog();
  DrawMessageDialog();

  DrawFullscreenFooter();

  const float notification_margin = LayoutScale(10.0f);
  const float spacing = LayoutScale(10.0f);
  const float notification_vertical_pos = GetNotificationVerticalPosition();
  ImVec2 position(notification_margin,
                  notification_vertical_pos * ImGui::GetIO().DisplaySize.y +
                    ((notification_vertical_pos >= 0.5f) ? -notification_margin : notification_margin));
  DrawBackgroundProgressDialogs(position, spacing);
  DrawNotifications(position, spacing);
  DrawToast();

  PopResetLayout();

#ifdef __SWITCH__
  // Global subtle navigation sound whenever ImGui focus moves inside the same menu window.
  static ImGuiID s_last_sfx_nav_win = 0;
  static ImGuiID s_last_sfx_nav_id = 0;
  if (ImGuiContext* g = ImGui::GetCurrentContext(); g && g->IO.NavVisible && g->NavId != 0 && g->NavWindow)
  {
    if (g->NavWindow->ID == s_last_sfx_nav_win && g->NavId != s_last_sfx_nav_id)
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
    s_last_sfx_nav_win = g->NavWindow->ID;
    s_last_sfx_nav_id = g->NavId;
  }
  else
  {
    s_last_sfx_nav_win = 0;
    s_last_sfx_nav_id = 0;
  }
#endif

  s_fullscreen_footer_text.clear();

  s_rendered_menu_item_border = false;
  s_had_hovered_menu_item = std::exchange(s_has_hovered_menu_item, false);
  if (!s_had_hovered_menu_item)
    s_hovered_menu_window_id = 0;
}

void ImGuiFullscreen::PushResetLayout()
{
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(8.0f, 8.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(4.0f, 3.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, LayoutScale(8.0f, 4.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, LayoutScale(4.0f, 4.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, LayoutScale(4.0f, 2.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, LayoutScale(21.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(14.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, LayoutScale(4.0f));
  ImGui::PushStyleColor(ImGuiCol_Text, UISecondaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, UIDisabledColor);
  ImGui::PushStyleColor(ImGuiCol_Button, UISecondaryColor);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, UIBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, UIBackgroundHighlightColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIBackgroundLineColor);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, UIBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, UIPrimaryColor);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, UIPrimaryLightColor);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPopupBackgroundColor);
#ifdef __SWITCH__
  ImGui::PushStyleColor(ImGuiCol_Header, UIBackgroundHighlightColor);
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered, UIPrimaryLightColor);
  ImGui::PushStyleColor(ImGuiCol_HeaderActive, UIBackgroundHighlightColor);
  ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, UISecondaryStrongColor);
#endif
}

void ImGuiFullscreen::PopResetLayout()
{
#ifdef __SWITCH__
  ImGui::PopStyleColor(5);
#endif
  ImGui::PopStyleColor(11);
  ImGui::PopStyleVar(12);
}

void ImGuiFullscreen::QueueResetFocus()
{
  s_focus_reset_queued = true;
  s_close_button_state = 0;
}

bool ImGuiFullscreen::ResetFocusHere()
{
  if (!s_focus_reset_queued)
    return false;

  // don't take focus from dialogs
  if (ImGui::FindBlockingModal(ImGui::GetCurrentWindow()))
    return false;

  s_focus_reset_queued = false;
  ImGui::SetWindowFocus();

  // only do the active selection magic when we're using keyboard/gamepad
  return (GImGui->NavInputSource == ImGuiInputSource_Keyboard || GImGui->NavInputSource == ImGuiInputSource_Gamepad);
}

bool ImGuiFullscreen::IsFocusResetQueued()
{
  return s_focus_reset_queued;
}

void ImGuiFullscreen::ForceKeyNavEnabled()
{
  ImGuiContext& g = *ImGui::GetCurrentContext();
  if (g.ActiveIdSource == ImGuiInputSource_Mouse)
    g.ActiveIdSource = ImGuiInputSource_Keyboard;
  if (g.NavInputSource != ImGuiInputSource_Gamepad && g.NavInputSource != ImGuiInputSource_Keyboard)
    g.NavInputSource = (g.ActiveIdSource == ImGuiInputSource_Gamepad) ? ImGuiInputSource_Gamepad : ImGuiInputSource_Keyboard;
  g.NavDisableHighlight = false;
  g.NavDisableMouseHover = true;
}

bool ImGuiFullscreen::WantsToCloseMenu()
{
  // Wait for the Close button to be released, THEN pressed
  if (s_close_button_state == 0)
  {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
      s_close_button_state = 1;
    else if (ImGui::IsKeyPressed(ImGuiKey_NavGamepadCancel, false))
      s_close_button_state = 2;
  }
  else if ((s_close_button_state == 1 && ImGui::IsKeyReleased(ImGuiKey_Escape)) ||
           (s_close_button_state == 2 && ImGui::IsKeyReleased(ImGuiKey_NavGamepadCancel)))
  {
    s_close_button_state = 3;
  }
  const bool close = (s_close_button_state > 1);
#ifdef __SWITCH__
  if (close)
  {
    static int s_last_back_sfx_frame = -1;
    const int frame = ImGui::GetFrameCount();
    if (frame != s_last_back_sfx_frame)
    {
      s_last_back_sfx_frame = frame;
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Back);
    }
  }
#endif
  return close;
}

void ImGuiFullscreen::ResetCloseMenuIfNeeded()
{
  // If s_close_button_state reached the "Released" state, reset it after the tick
  if (s_close_button_state > 1)
  {
    s_close_button_state = 0;
  }
}

void ImGuiFullscreen::PushPrimaryColor()
{
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_Button, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, UIPrimaryColor);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, UIPrimaryLightColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLightColor);
}

void ImGuiFullscreen::PopPrimaryColor()
{
  ImGui::PopStyleColor(5);
}

bool ImGuiFullscreen::BeginFullscreenColumns(const char* title, float pos_y, bool expand_to_screen_width, bool footer)
{
  ImGui::SetNextWindowPos(ImVec2(expand_to_screen_width ? 0.0f : g_layout_padding_left, pos_y));
  ImGui::SetNextWindowSize(
    ImVec2(expand_to_screen_width ? ImGui::GetIO().DisplaySize.x : LayoutScale(LAYOUT_SCREEN_WIDTH),
           ImGui::GetIO().DisplaySize.y - pos_y - (footer ? LayoutScale(LAYOUT_FOOTER_HEIGHT) : 0.0f)));

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);

  bool clipped;
  if (title)
  {
    ImGui::PushFont(g_large_font);
    clipped = ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);
    ImGui::PopFont();
  }
  else
  {
    clipped = ImGui::Begin("fullscreen_ui_columns_parent", nullptr,
                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);
  }

  return clipped;
}

void ImGuiFullscreen::EndFullscreenColumns()
{
  ImGui::End();
  ImGui::PopStyleVar(3);
}

bool ImGuiFullscreen::BeginFullscreenColumnWindow(float start, float end, const char* name, const ImVec4& background)
{
  start = LayoutScale(start);
  end = LayoutScale(end);

  if (start < 0.0f)
    start = ImGui::GetIO().DisplaySize.x + start;
  if (end <= 0.0f)
    end = ImGui::GetIO().DisplaySize.x + end;

  const ImVec2 pos(start, 0.0f);
  const ImVec2 size(end - start, ImGui::GetCurrentWindow()->Size.y);

  ImGui::PushStyleColor(ImGuiCol_ChildBg, background);

  ImGui::SetCursorPos(pos);

  return ImGui::BeginChild(name, size, false, ImGuiWindowFlags_NavFlattened);
}

void ImGuiFullscreen::EndFullscreenColumnWindow()
{
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

bool ImGuiFullscreen::BeginFullscreenWindow(float left, float top, float width, float height, const char* name,
                                            const ImVec4& background /* = HEX_TO_IMVEC4(0x212121, 0xFF) */,
                                            float rounding /*= 0.0f*/, float padding /*= 0.0f*/,
                                            ImGuiWindowFlags flags /*= 0*/)
{
  if (left < 0.0f)
    left = (LAYOUT_SCREEN_WIDTH - width) * -left;
  if (top < 0.0f)
    top = (LAYOUT_SCREEN_HEIGHT - height) * -top;

  const ImVec2 pos(ImVec2(LayoutScale(left) + g_layout_padding_left, LayoutScale(top) + g_layout_padding_top));
  const ImVec2 size(LayoutScale(ImVec2(width, height)));
  return BeginFullscreenWindow(pos, size, name, background, rounding, padding, flags);
}

bool ImGuiFullscreen::BeginFullscreenWindow(const ImVec2& position, const ImVec2& size, const char* name,
                                            const ImVec4& background /* = HEX_TO_IMVEC4(0x212121, 0xFF) */,
                                            float rounding /*= 0.0f*/, float padding /*= 0.0f*/,
                                            ImGuiWindowFlags flags /*= 0*/)
{
  ImGui::SetNextWindowPos(position);
  ImGui::SetNextWindowSize(size);

  ImGui::PushStyleColor(ImGuiCol_WindowBg, background);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(padding, padding));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(rounding));

  return ImGui::Begin(name, nullptr,
                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                        ImGuiWindowFlags_NoBringToFrontOnFocus | flags);
}

void ImGuiFullscreen::EndFullscreenWindow()
{
  ImGui::End();
  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor();
}

bool ImGuiFullscreen::IsGamepadInputSource()
{
  return (ImGui::GetCurrentContext()->NavInputSource == ImGuiInputSource_Gamepad);
}

void ImGuiFullscreen::CreateFooterTextString(SmallStringBase& dest,
                                             std::span<const std::pair<const char*, std::string_view>> items)
{
  dest.clear();
  for (const auto& [icon, text] : items)
  {
    if (!dest.empty())
      dest.append("    ");

    dest.append(icon);
    dest.append(' ');
    dest.append(text);
  }
}

void ImGuiFullscreen::SetFullscreenFooterText(std::string_view text)
{
  s_fullscreen_footer_text.assign(text);
}

void ImGuiFullscreen::SetFullscreenFooterText(std::span<const std::pair<const char*, std::string_view>> items)
{
  CreateFooterTextString(s_fullscreen_footer_text, items);
}

#ifdef __SWITCH__
void ImGuiFullscreen::DrawAnniversaryStripes(ImDrawList* dl, ImVec2 pos, float height)
{
  const float width = height * (16.0f/60.0f);
  for (const auto color : AnniversaryColors)
  {
    const float top = pos.x + 0.6f * height;
    dl->AddQuadFilled({top, pos.y}, {top+width, pos.y}, {pos.x+width, pos.y+height}, {pos.x, pos.y+height}, color);
    pos.x += width;
  }
}
#endif

#ifdef __SWITCH__
void ImGuiFullscreen::SetSwitchFooterRenderer(SwitchFooterCallback cb)
{
  s_switch_footer_renderer = cb;
}
#endif

void ImGuiFullscreen::DrawFullscreenFooter()
{
  const ImGuiIO& io = ImGui::GetIO();
  if (s_fullscreen_footer_text.empty())
  {
    s_last_fullscreen_footer_text.clear();
    return;
  }

#ifdef __SWITCH__
  // Render overlays with the EXACT same 64px Switch footer (controllers + Kenney prompts), zero flicker.
  if (s_switch_footer_renderer)
  {
    s_switch_footer_renderer(s_fullscreen_footer_text.c_str());
    return;
  }
#endif

  const float padding = LayoutScale(LAYOUT_FOOTER_PADDING);
  const float height = LayoutScale(LAYOUT_FOOTER_HEIGHT);

  ImDrawList* dl = ImGui::GetForegroundDrawList();
  dl->AddRectFilled(ImVec2(0.0f, io.DisplaySize.y - height), io.DisplaySize, ImGui::GetColorU32(UIPrimaryColor), 0.0f);

  ImFont* const font = g_medium_font;
  const float right = io.DisplaySize.x - (s_anniversary_theme ? height * 1.75f : 0.0f);
  const float max_width = right - padding * 2.0f;
#ifdef __SWITCH__
  if (s_anniversary_theme)
    DrawAnniversaryStripes(dl, {right, io.DisplaySize.y - height}, height);
#endif

  float prev_opacity = 0.0f;
  if (!s_last_fullscreen_footer_text.empty() && s_fullscreen_footer_text != s_last_fullscreen_footer_text)
  {
    if (s_fullscreen_text_change_time == 0.0f)
      s_fullscreen_text_change_time = 0.15f;
    else
      s_fullscreen_text_change_time = std::max(s_fullscreen_text_change_time - io.DeltaTime, 0.0f);

    if (s_fullscreen_text_change_time == 0.0f)
      s_last_fullscreen_footer_text = s_fullscreen_footer_text;

    prev_opacity = s_fullscreen_text_change_time * (1.0f / 0.15f);
    if (prev_opacity > 0.0f)
    {
      const ImVec2 text_size =
        font->CalcTextSizeA(font->FontSize, max_width, 0.0f, s_last_fullscreen_footer_text.c_str(),
                            s_last_fullscreen_footer_text.end_ptr());
      dl->AddText(
        font, font->FontSize,
        ImVec2(right - padding * 2.0f - text_size.x, io.DisplaySize.y - font->FontSize - padding),
        ImGui::GetColorU32(ImVec4(UIPrimaryTextColor.x, UIPrimaryTextColor.y, UIPrimaryTextColor.z, prev_opacity)),
        s_last_fullscreen_footer_text.c_str(), s_last_fullscreen_footer_text.end_ptr());
    }
  }
  else if (s_last_fullscreen_footer_text.empty())
  {
    s_last_fullscreen_footer_text = s_fullscreen_footer_text;
  }

  if (prev_opacity < 1.0f)
  {
#ifdef __SWITCH__
    // Render official Kenney Nintendo Switch PNG prompts inside all ImGuiFullscreen dialog footers.
    auto draw_kenney_footer = [&](const SmallStringBase& raw, float alpha) -> bool {
      std::string_view sv(raw.c_str(), raw.length());
      std::vector<std::pair<const char*, std::string>> items;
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
          const char* tp = (k == "D-Pad") ? "nx/prompts/switch_dpad.png"
                         : (k == "A") ? "nx/prompts/switch_button_a.png"
                         : (k == "B") ? "nx/prompts/switch_button_b.png"
                         : (k == "X") ? "nx/prompts/switch_button_x.png"
                         : (k == "Y") ? "nx/prompts/switch_button_y.png"
                         : (k == "+") ? "nx/prompts/switch_button_plus.png"
                         : (k == "-") ? "nx/prompts/switch_button_minus.png"
                         : (k == "L") ? "nx/prompts/switch_button_l.png"
                         : (k == "R") ? "nx/prompts/switch_button_r.png"
                         : nullptr;
          if (tp && !v.empty())
            items.emplace_back(tp, std::string(v));
        }
        if (sep == std::string_view::npos) break;
        start = sep + 1;
      }
      if (items.empty())
        return false;

      const float is = LayoutScale(26.0f);
      const float fs = LayoutScale(17.5f);
      const float igap = LayoutScale(7.0f);
      const float gap = LayoutScale(22.0f);
      const ImU32 fg = ImGui::GetColorU32(ImVec4(UIPrimaryTextColor.x, UIPrimaryTextColor.y, UIPrimaryTextColor.z, alpha));
      float total_w = 0.0f;
      for (size_t i = 0; i < items.size(); i++)
      {
        if (i > 0) total_w += gap;
        total_w += is + igap + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, items[i].second.c_str()).x;
      }
      float cx = right - padding - total_w;
      const float cy = io.DisplaySize.y - height * 0.5f;
      for (const auto& [tex_path, lbl] : items)
      {
        if (GPUTexture* t = GetCachedTexture(tex_path))
          dl->AddImage(t, ImVec2(std::floor(cx + 0.5f), std::floor(cy - is * 0.5f + 0.5f)),
                       ImVec2(std::floor(cx + is + 0.5f), std::floor(cy + is * 0.5f + 0.5f)),
                       ImVec2(0, 0), ImVec2(1, 1), fg);
        cx += is + igap;
        dl->AddText(font, fs, ImVec2(std::floor(cx + 0.5f), std::floor(cy - fs * 0.52f + 0.5f)), fg, lbl.c_str());
        cx += font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lbl.c_str()).x + gap;
      }
      return true;
    };
    if (!draw_kenney_footer(s_fullscreen_footer_text, 1.0f - prev_opacity))
    {
      const ImVec2 text_size = font->CalcTextSizeA(font->FontSize, max_width, 0.0f, s_fullscreen_footer_text.c_str(),
                                                   s_fullscreen_footer_text.end_ptr());
      dl->AddText(
        font, font->FontSize,
        ImVec2(right - padding * 2.0f - text_size.x, io.DisplaySize.y - font->FontSize - padding),
        ImGui::GetColorU32(ImVec4(UIPrimaryTextColor.x, UIPrimaryTextColor.y, UIPrimaryTextColor.z, 1.0f - prev_opacity)),
        s_fullscreen_footer_text.c_str(), s_fullscreen_footer_text.end_ptr());
    }
#else
    const ImVec2 text_size = font->CalcTextSizeA(font->FontSize, max_width, 0.0f, s_fullscreen_footer_text.c_str(),
                                                 s_fullscreen_footer_text.end_ptr());
    dl->AddText(
      font, font->FontSize,
      ImVec2(right - padding * 2.0f - text_size.x, io.DisplaySize.y - font->FontSize - padding),
      ImGui::GetColorU32(ImVec4(UIPrimaryTextColor.x, UIPrimaryTextColor.y, UIPrimaryTextColor.z, 1.0f - prev_opacity)),
      s_fullscreen_footer_text.c_str(), s_fullscreen_footer_text.end_ptr());
#endif
  }
}

void ImGuiFullscreen::PrerenderMenuButtonBorder()
{
  if (!s_had_hovered_menu_item || s_rendered_menu_item_border ||
      s_hovered_menu_window_id != ImGui::GetCurrentWindow()->ID)
    return;

  // updating might finish the animation
  const ImVec2& min = s_menu_button_frame_min_animated.UpdateAndGetValue();
  const ImVec2& max = s_menu_button_frame_max_animated.UpdateAndGetValue();
  const ImU32 col = ImGui::GetColorU32(ImGuiCol_ButtonHovered);

  const float t = static_cast<float>(std::min(std::abs(std::sin(ImGui::GetTime() * 0.75) * 1.1), 1.0));
  ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ImGuiCol_Border, t));

  ImGui::RenderFrame(min, max, col, true,
#ifdef __SWITCH__
                     LayoutScale(8.0f)
#else
                     0.0f
#endif
  );

  ImGui::PopStyleColor();

  s_rendered_menu_item_border = true;
}

void ImGuiFullscreen::BeginMenuButtons(u32 num_items, float y_align, float x_padding, float y_padding,
                                       float item_height)
{
  s_menu_button_index = 0;

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(x_padding, y_padding));
#ifdef __SWITCH__
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, LayoutScale(8.0f));
#else
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
#endif
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, LayoutScale(1.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));

  if (y_align != 0.0f)
  {
    const float total_size =
      static_cast<float>(num_items) * LayoutScale(item_height + (y_padding * 2.0f)) + LayoutScale(y_padding * 2.0f);
    const float window_height = ImGui::GetWindowHeight();
    if (window_height > total_size)
      ImGui::SetCursorPosY((window_height - total_size) * y_align);
  }

  PrerenderMenuButtonBorder();
}

void ImGuiFullscreen::EndMenuButtons()
{
  ImGui::PopStyleVar(4);
}

void ImGuiFullscreen::DrawWindowTitle(const char* title)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImVec2 pos(window->DC.CursorPos + LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING));
  const ImVec2 size(window->WorkRect.GetWidth() - (LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING) * 2.0f),
                    g_large_font->FontSize + LayoutScale(LAYOUT_MENU_BUTTON_Y_PADDING) * 2.0f);
  const ImRect rect(pos, pos + size);

  ImGui::ItemSize(size);
  if (!ImGui::ItemAdd(rect, window->GetID("window_title")))
    return;

  ImGui::PushFont(g_large_font);
  ImGui::RenderTextClipped(rect.Min, rect.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &rect);
  ImGui::PopFont();

  const ImVec2 line_start(pos.x, pos.y + g_large_font->FontSize + LayoutScale(LAYOUT_MENU_BUTTON_Y_PADDING));
  const ImVec2 line_end(pos.x + size.x, line_start.y);
  const float line_thickness = LayoutScale(1.0f);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddLine(line_start, line_end, ImGui::GetColorU32(UIPrimaryLineColor), line_thickness);
}

void ImGuiFullscreen::GetMenuButtonFrameBounds(float height, ImVec2* pos, ImVec2* size)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  *pos = window->DC.CursorPos;
  *size = ImVec2(window->WorkRect.GetWidth(), LayoutScale(height) + ImGui::GetStyle().FramePadding.y * 2.0f);
}

bool ImGuiFullscreen::MenuButtonFrame(const char* str_id, bool enabled, float height, bool* visible, bool* hovered,
                                      ImRect* bb, ImGuiButtonFlags flags, float hover_alpha, bool play_confirm_sfx)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems)
  {
    *visible = false;
    *hovered = false;
    return false;
  }

  ImVec2 pos, size;
  GetMenuButtonFrameBounds(height, &pos, &size);
  *bb = ImRect(pos, pos + size);

  const ImGuiID id = window->GetID(str_id);
  ImGui::ItemSize(size);
  if (enabled)
  {
    if (!ImGui::ItemAdd(*bb, id))
    {
      *visible = false;
      *hovered = false;
      return false;
    }
  }
  else
  {
    if (ImGui::IsClippedEx(*bb, id))
    {
      *visible = false;
      *hovered = false;
      return false;
    }
  }

  *visible = true;

  bool held;
  bool pressed;
  if (enabled)
  {
    pressed = ImGui::ButtonBehavior(*bb, id, hovered, &held, flags);
#ifdef __SWITCH__
    if (pressed && play_confirm_sfx)
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
#endif
    if (*hovered)
    {
      const ImU32 col = ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, hover_alpha);

      const float t = static_cast<float>(std::min(std::abs(std::sin(ImGui::GetTime() * 0.75) * 1.1), 1.0));
      ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ImGuiCol_Border, t));

      DrawMenuButtonFrame(bb->Min, bb->Max, col, true,
#ifdef __SWITCH__
                          LayoutScale(8.0f)
#else
                          0.0f
#endif
      );

      ImGui::PopStyleColor();
    }
  }
  else
  {
    pressed = false;
    held = false;
  }

  const ImGuiStyle& style = ImGui::GetStyle();
  bb->Min += style.FramePadding;
  bb->Max -= style.FramePadding;

  return pressed;
}

void ImGuiFullscreen::DrawMenuButtonFrame(const ImVec2& p_min, const ImVec2& p_max, ImU32 fill_col,
                                          bool border /* = true */, float rounding /* = 0.0f */)
{
  ImVec2 frame_min = p_min;
  ImVec2 frame_max = p_max;

  const ImGuiIO& io = ImGui::GetIO();
  const ImGuiID current_window_id = ImGui::GetCurrentWindow()->ID;
  const bool switched_window = (s_hovered_menu_window_id != current_window_id);
  if (io.NavVisible)
  {
    if (!s_had_hovered_menu_item || switched_window || io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)
    {
      s_menu_button_frame_min_animated.Reset(frame_min);
      s_menu_button_frame_max_animated.Reset(frame_max);
      s_has_hovered_menu_item = true;
    }
    else
    {
      if (frame_min.x != s_menu_button_frame_min_animated.GetEndValue().x ||
          frame_min.y != s_menu_button_frame_min_animated.GetEndValue().y)
      {
        s_menu_button_frame_min_animated.Start(s_menu_button_frame_min_animated.GetCurrentValue(), frame_min,
                                               MENU_BACKGROUND_ANIMATION_TIME);
      }
      if (frame_max.x != s_menu_button_frame_max_animated.GetEndValue().x ||
          frame_max.y != s_menu_button_frame_max_animated.GetEndValue().y)
      {
        s_menu_button_frame_max_animated.Start(s_menu_button_frame_max_animated.GetCurrentValue(), frame_max,
                                               MENU_BACKGROUND_ANIMATION_TIME);
      }
      frame_min = s_menu_button_frame_min_animated.UpdateAndGetValue();
      frame_max = s_menu_button_frame_max_animated.UpdateAndGetValue();
      s_has_hovered_menu_item = true;
    }
  }

  s_hovered_menu_window_id = current_window_id;
  if (!s_rendered_menu_item_border || switched_window)
  {
    s_rendered_menu_item_border = true;
    ImGui::RenderFrame(frame_min, frame_max, fill_col, border, rounding);
  }
}

bool ImGuiFullscreen::MenuButtonFrame(const char* str_id, bool enabled, float height, bool* visible, bool* hovered,
                                      ImVec2* min, ImVec2* max, ImGuiButtonFlags flags /*= 0*/,
                                      float hover_alpha /*= 0*/, bool play_confirm_sfx /*= true*/)
{
  ImRect bb;
  const bool result = MenuButtonFrame(str_id, enabled, height, visible, hovered, &bb, flags, hover_alpha,
                                      play_confirm_sfx);
  *min = bb.Min;
  *max = bb.Max;
  return result;
}

void ImGuiFullscreen::ResetMenuButtonFrame()
{
  s_had_hovered_menu_item = false;
  s_has_hovered_menu_item = false;
}

void ImGuiFullscreen::MenuHeading(const char* title, bool draw_line /*= true*/)
{
  const float line_thickness = draw_line ? LayoutScale(1.0f) : 0.0f;
  const float line_padding = draw_line ? LayoutScale(5.0f) : 0.0f;

  bool visible, hovered;
  ImRect bb;
  MenuButtonFrame(title, false, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, &visible, &hovered, &bb);
  if (!visible)
    return;

  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
  ImGui::PushFont(g_large_font);
  ImGui::RenderTextClipped(bb.Min, bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &bb);
  ImGui::PopFont();
  ImGui::PopStyleColor();

  if (draw_line)
  {
    const ImVec2 line_start(bb.Min.x, bb.Min.y + g_large_font->FontSize + line_padding);
    const ImVec2 line_end(bb.Max.x, line_start.y);
    ImGui::GetWindowDrawList()->AddLine(line_start, line_end, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                        line_thickness);
  }
}

bool ImGuiFullscreen::MenuHeadingButton(const char* title, const char* value /*= nullptr*/, bool enabled /*= true*/,
                                        bool draw_line /*= true*/)
{
  const float line_thickness = draw_line ? LayoutScale(1.0f) : 0.0f;
  const float line_padding = draw_line ? LayoutScale(5.0f) : 0.0f;

  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY, &visible, &hovered, &bb);
  if (!visible)
    return false;

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
  ImGui::PushFont(g_large_font);
  ImGui::RenderTextClipped(bb.Min, bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &bb);

  if (value)
  {
    const ImVec2 value_size(
      g_large_font->CalcTextSizeA(g_large_font->FontSize, std::numeric_limits<float>::max(), 0.0f, value));
    const ImRect value_bb(ImVec2(bb.Max.x - value_size.x, bb.Min.y), ImVec2(bb.Max.x, bb.Max.y));
    ImGui::RenderTextClipped(value_bb.Min, value_bb.Max, value, nullptr, nullptr, ImVec2(0.0f, 0.0f), &value_bb);
  }

  ImGui::PopFont();
  if (!enabled)
    ImGui::PopStyleColor();

  if (draw_line)
  {
    const ImVec2 line_start(bb.Min.x, bb.Min.y + g_large_font->FontSize + line_padding);
    const ImVec2 line_end(bb.Max.x, line_start.y);
    ImGui::GetWindowDrawList()->AddLine(line_start, line_end, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                        line_thickness);
  }

  return pressed;
}

bool ImGuiFullscreen::ActiveButton(const char* title, bool is_active, bool enabled, float height, ImFont* font)
{
  if (is_active)
  {
    ImVec2 pos, size;
    GetMenuButtonFrameBounds(height, &pos, &size);
#ifdef __SWITCH__
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, pos + size, ImGui::GetColorU32(ModAlpha(UISecondaryWeakColor, 0.42f)), LayoutScale(8.0f));
    dl->AddRectFilled(ImVec2(pos.x + LayoutScale(2.0f), pos.y + LayoutScale(6.0f)),
                      ImVec2(pos.x + LayoutScale(6.0f), pos.y + size.y - LayoutScale(6.0f)),
                      ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(2.0f));
    dl->AddRect(pos, pos + size, ImGui::GetColorU32(ModAlpha(UISecondaryStrongColor, 0.65f)), LayoutScale(8.0f), 0,
                LayoutScale(1.0f));
#else
    ImGui::RenderFrame(pos, pos + size, ImGui::GetColorU32(UIPrimaryColor), false);
#endif
  }

  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

  const ImRect title_bb(bb.GetTL(), bb.GetBR());

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (!enabled)
    ImGui::PopStyleColor();

  s_menu_button_index++;
  return pressed;
}

bool ImGuiFullscreen::MenuButton(const char* title, const char* summary, bool enabled, float height, ImFont* font,
                                 ImFont* summary_font)
{
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
  const ImRect title_bb(bb.Min, ImVec2(bb.Max.x, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), bb.Max);

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  s_menu_button_index++;
  return pressed;
}

bool ImGuiFullscreen::MenuButtonWithoutSummary(const char* title, bool enabled, float height, ImFont* font,
                                               const ImVec2& text_align)
{
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
  const ImRect title_bb(bb.Min, ImVec2(bb.Max.x, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), bb.Max);

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, text_align, &title_bb);
  ImGui::PopFont();

  if (!enabled)
    ImGui::PopStyleColor();

  s_menu_button_index++;
  return pressed;
}

bool ImGuiFullscreen::MenuImageButton(const char* title, const char* summary, ImTextureID user_texture_id,
                                      const ImVec2& image_size, bool enabled, float height, const ImVec2& uv0,
                                      const ImVec2& uv1, ImFont* title_font, ImFont* summary_font)
{
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

  ImGui::GetWindowDrawList()->AddImage(user_texture_id, bb.Min, bb.Min + image_size, uv0, uv1,
                                       enabled ? IM_COL32(255, 255, 255, 255) :
                                                 ImGui::GetColorU32(ImGuiCol_TextDisabled));

  const float midpoint = bb.Min.y + title_font->FontSize + LayoutScale(4.0f);
  const float text_start_x = bb.Min.x + image_size.x + LayoutScale(15.0f);
  const ImRect title_bb(ImVec2(text_start_x, bb.Min.y), ImVec2(bb.Max.x, midpoint));
  const ImRect summary_bb(ImVec2(text_start_x, midpoint), bb.Max);

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(title_font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  s_menu_button_index++;
  return pressed;
}

bool ImGuiFullscreen::FloatingButton(const char* text, float x, float y, float width, float height, float anchor_x,
                                     float anchor_y, bool enabled, ImFont* font, ImVec2* out_position,
                                     bool repeat_button)
{
  const ImVec2 text_size(font->CalcTextSizeA(font->FontSize, std::numeric_limits<float>::max(), 0.0f, text));
  const ImVec2& padding(ImGui::GetStyle().FramePadding);
  if (width < 0.0f)
    width = (padding.x * 2.0f) + text_size.x;
  if (height < 0.0f)
    height = (padding.y * 2.0f) + text_size.y;

  const ImVec2 window_size(ImGui::GetWindowSize());
  if (anchor_x == -1.0f)
    x -= width;
  else if (anchor_x == -0.5f)
    x -= (width * 0.5f);
  else if (anchor_x == 0.5f)
    x = (window_size.x * 0.5f) - (width * 0.5f) - x;
  else if (anchor_x == 1.0f)
    x = window_size.x - width - x;
  if (anchor_y == -1.0f)
    y -= height;
  else if (anchor_y == -0.5f)
    y -= (height * 0.5f);
  else if (anchor_y == 0.5f)
    y = (window_size.y * 0.5f) - (height * 0.5f) - y;
  else if (anchor_y == 1.0f)
    y = window_size.y - height - y;

  if (out_position)
    *out_position = ImVec2(x, y);

  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems)
    return false;

  const ImVec2 base(ImGui::GetWindowPos() + ImVec2(x, y));
  ImRect bb(base, base + ImVec2(width, height));

  const ImGuiID id = window->GetID(text);
  if (enabled)
  {
    if (!ImGui::ItemAdd(bb, id))
      return false;
  }
  else
  {
    if (ImGui::IsClippedEx(bb, id))
      return false;
  }

  bool hovered;
  bool held;
  bool pressed;
  if (enabled)
  {
    pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, repeat_button ? ImGuiButtonFlags_Repeat : 0);
    if (hovered)
    {
      const float t = std::min(static_cast<float>(std::abs(std::sin(ImGui::GetTime() * 0.75) * 1.1)), 1.0f);
      const ImU32 col = ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, 1.0f);
      ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ImGuiCol_Border, t));
      DrawMenuButtonFrame(bb.Min, bb.Max, col, true, 0.0f);
      ImGui::PopStyleColor();
    }
  }
  else
  {
    hovered = false;
    pressed = false;
    held = false;
  }

  bb.Min += padding;
  bb.Max -= padding;

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(bb.Min, bb.Max, text, nullptr, nullptr, ImVec2(0.0f, 0.0f), &bb);
  ImGui::PopFont();

  if (!enabled)
    ImGui::PopStyleColor();

  return pressed;
}

bool ImGuiFullscreen::ToggleButton(const char* title, const char* summary, bool* v, bool enabled, float height,
                                   ImFont* font, ImFont* summary_font)
{
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb, ImGuiButtonFlags_PressedOnClick,
                                 1.0f, false);
  if (!visible)
    return false;

  const float toggle_width = LayoutScale(50.0f);
  const float toggle_height = LayoutScale(25.0f);
  const float toggle_x = LayoutScale(8.0f);
  const float toggle_y = (LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT) - toggle_height) * 0.5f;
  const float toggle_radius = toggle_height * 0.5f;
  const ImVec2 toggle_pos(bb.Max.x - toggle_width - toggle_x, bb.Min.y + toggle_y);

  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
#ifdef __SWITCH__
  const float text_max_x = toggle_pos.x - LayoutScale(20.0f);
#else
  const float text_max_x = bb.Max.x;
#endif
  const ImRect title_bb(bb.Min, ImVec2(text_max_x, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_max_x, bb.Max.y));

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
#ifdef __SWITCH__
    ImDrawList* sdl = ImGui::GetWindowDrawList();
    ImGui::RenderTextEllipsis(sdl, summary_bb.Min, summary_bb.Max, summary_bb.Max.x, summary_bb.Max.x, summary,
                              nullptr, nullptr);
#else
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
#endif
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  if (pressed)
  {
    *v = !*v;
#ifdef __SWITCH__
    SwitchUIAudio::PlaySfx(*v ? SwitchUIAudio::Sfx::ToggleOn : SwitchUIAudio::Sfx::ToggleOff);
#endif
  }

  const ImGuiID toggle_id = ImGui::GetCurrentWindow()->GetID(title);
  static std::unordered_map<ImGuiID, float> s_toggle_anim;
  const float target = *v ? 1.0f : 0.0f;
  float& t = s_toggle_anim.try_emplace(toggle_id, target).first->second;
  if (s_reduce_animations)
    t = target;
  else
    t += (target - t) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);
  if (std::fabs(target - t) < 0.005f)
    t = target;
  ImDrawList* dl = ImGui::GetWindowDrawList();

  ImU32 col_bg;
  ImU32 col_knob;
  if (!enabled)
  {
    col_bg = ImGui::GetColorU32(UIDisabledColor);
    col_knob = IM_COL32(200, 200, 200, 200);
  }
  else
  {
#ifdef __SWITCH__
    const ImVec4 off_color = s_light_theme ? HEX_TO_IMVEC4(0x9BA4B5, 0xff) : HEX_TO_IMVEC4(0x465169, 0xff);
    col_bg = ImGui::GetColorU32(ImLerp(off_color, UISecondaryStrongColor, t));
#else
    col_bg = ImGui::GetColorU32(ImLerp(HEX_TO_IMVEC4(0x8C8C8C, 0xff), UISecondaryStrongColor, t));
#endif
    col_knob = IM_COL32(255, 255, 255, 255);
  }

  dl->AddRectFilled(toggle_pos, ImVec2(toggle_pos.x + toggle_width, toggle_pos.y + toggle_height), col_bg,
                    toggle_height * 0.5f);
  dl->AddCircleFilled(
    ImVec2(toggle_pos.x + toggle_radius + t * (toggle_width - toggle_radius * 2.0f), toggle_pos.y + toggle_radius),
    toggle_radius - 1.5f, col_knob, 32);

  s_menu_button_index++;
  return pressed;
}

bool ImGuiFullscreen::ThreeWayToggleButton(const char* title, const char* summary, std::optional<bool>* v, bool enabled,
                                           float height, ImFont* font, ImFont* summary_font)
{
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb, ImGuiButtonFlags_PressedOnClick,
                                 1.0f, false);
  if (!visible)
    return false;

  const float toggle_width = LayoutScale(50.0f);
  const float toggle_height = LayoutScale(25.0f);
  const float toggle_x = LayoutScale(8.0f);
  const float toggle_y = (LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT) - toggle_height) * 0.5f;
  const float toggle_radius = toggle_height * 0.5f;
  const ImVec2 toggle_pos(bb.Max.x - toggle_width - toggle_x, bb.Min.y + toggle_y);

  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
#ifdef __SWITCH__
  const float text_max_x = toggle_pos.x - LayoutScale(14.0f);
#else
  const float text_max_x = bb.Max.x;
#endif
  const ImRect title_bb(bb.Min, ImVec2(text_max_x, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_max_x, bb.Max.y));

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  if (pressed)
  {
    if (v->has_value() && v->value())
      *v = false;
    else if (v->has_value() && !v->value())
      v->reset();
    else
      *v = true;
  }

  float t = v->has_value() ? (v->value() ? 1.0f : 0.0f) : 0.5f;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGuiContext& g = *GImGui;
  float ANIM_SPEED = 0.08f;
  if (g.LastActiveId == g.CurrentWindow->GetID(title)) // && g.LastActiveIdTimer < ANIM_SPEED)
  {
    float t_anim = ImSaturate(g.LastActiveIdTimer / ANIM_SPEED);
    t = (v->has_value() ? (v->value() ? std::min(t_anim + 0.5f, 1.0f) : (1.0f - t_anim)) : (t_anim * 0.5f));
  }

  const float color_t = v->has_value() ? t : 0.0f;

  ImU32 col_bg;
  if (!enabled)
    col_bg = IM_COL32(0x75, 0x75, 0x75, 0xff);
  else if (hovered)
    col_bg = ImGui::GetColorU32(ImLerp(v->has_value() ? HEX_TO_IMVEC4(0xf05100, 0xff) : HEX_TO_IMVEC4(0x9e9e9e, 0xff),
                                       UISecondaryStrongColor, color_t));
  else
    col_bg = ImGui::GetColorU32(ImLerp(v->has_value() ? HEX_TO_IMVEC4(0xc45100, 0xff) : HEX_TO_IMVEC4(0x757575, 0xff),
                                       UISecondaryStrongColor, color_t));

  dl->AddRectFilled(toggle_pos, ImVec2(toggle_pos.x + toggle_width, toggle_pos.y + toggle_height), col_bg,
                    toggle_height * 0.5f);
  dl->AddCircleFilled(
    ImVec2(toggle_pos.x + toggle_radius + t * (toggle_width - toggle_radius * 2.0f), toggle_pos.y + toggle_radius),
    toggle_radius - 1.5f, IM_COL32(255, 255, 255, 255), 32);

  s_menu_button_index++;
  return pressed;
}

static bool DrawModernSliderVisualAndInput(ImGuiID id, const ImRect& track_rect, const ImRect& hit_rect,
                                           double* io_value, double min_val, double max_val, double step_val,
                                           bool is_int, bool focused, bool enabled, bool muted_visual,
                                           bool allow_controller_lr, bool play_sfx,
                                           ImGuiFullscreen::SliderVisualStyle style)
{
  using namespace ImGuiFullscreen;
  ImGuiWindow* win = ImGui::GetCurrentWindow();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const float dt = std::clamp(io.DeltaTime, 0.001f, 0.05f);

  const double eff_step = NXSlider::ComputeStep(min_val, max_val, step_val, is_int);
  const double total_steps = (eff_step > 0.0) ? ((max_val - min_val) / eff_step) : 1.0;

  if (focused && enabled)
    s_slider_focused_curr = true;

  // Clip hit_rect to current draw-list clip rect so off-screen scrolled rows never steal touches.
  const ImVec2 clip_min = dl->GetClipRectMin();
  const ImVec2 clip_max = dl->GetClipRectMax();
  const ImRect clipped_hit(ImVec2(std::max(hit_rect.Min.x, clip_min.x), std::max(hit_rect.Min.y, clip_min.y)),
                           ImVec2(std::min(hit_rect.Max.x, clip_max.x), std::min(hit_rect.Max.y, clip_max.y)));
  const bool hit_visible = clipped_hit.Max.x > clipped_hit.Min.x && clipped_hit.Max.y > clipped_hit.Min.y;

  const bool win_interactive = (win->Flags & ImGuiWindowFlags_NoMouseInputs) == 0;
  const bool any_popup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
  const bool is_popup_win = (win->RootWindow->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Modal)) != 0;
  const bool input_allowed = enabled && win_interactive && (!any_popup || is_popup_win);

  bool changed = false;
  bool dragging = false;

  auto apply_norm = [&](float u) {
    if (is_int)
    {
      const int nv = NXSlider::NormToInt(u, static_cast<int>(std::lround(min_val)),
                                         static_cast<int>(std::lround(max_val)),
                                         std::max(1, static_cast<int>(std::lround(eff_step))));
      if (static_cast<double>(nv) != *io_value)
      {
        *io_value = static_cast<double>(nv);
        changed = true;
      }
    }
    else
    {
      const float nv = NXSlider::NormToFloat(u, static_cast<float>(min_val), static_cast<float>(max_val),
                                             static_cast<float>(eff_step));
      if (std::abs(static_cast<double>(nv) - *io_value) > 1e-6)
      {
        *io_value = static_cast<double>(nv);
        changed = true;
      }
    }
  };

#ifdef __SWITCH__
  if (input_allowed && hit_visible)
    SwitchInputSource::RegisterSliderTouchRect(id, clipped_hit.Min.x, clipped_hit.Min.y, clipped_hit.Max.x,
                                               clipped_hit.Max.y);

  bool cap_active = false;
  bool cap_started = false;
  float cap_x = 0.0f, cap_y = 0.0f, cap_sx = 0.0f, cap_sy = 0.0f;
  u32 cap_hit_id = 0;
  SwitchInputSource::GetTouchCaptureState(&cap_active, &cap_started, &cap_x, &cap_y, &cap_sx, &cap_sy, &cap_hit_id);

  if (cap_active && input_allowed && (s_touch_slider_id == id || (s_touch_slider_id == 0 && cap_hit_id == id)))
  {
    s_touch_slider_id = id;
    dragging = true;
    ImGui::SetFocusID(id, win);
    if (GImGui->NavWindow != win)
      ImGui::FocusWindow(win);
    apply_norm(NXSlider::PosToNorm(cap_x, track_rect.Min.x, track_rect.Max.x));
  }
  else if (!cap_active && s_touch_slider_id == id)
  {
    s_touch_slider_id = 0;
  }
#endif

  // Mouse / desktop fallback (only when Switch touch capture isn't active)
  if (!dragging && input_allowed
#ifdef __SWITCH__
      && !SwitchInputSource::IsTouchCaptured()
#endif
  )
  {
    if (s_mouse_slider_capture_id == id)
    {
      if (ImGui::IsMouseDown(0))
      {
        dragging = true;
        apply_norm(NXSlider::PosToNorm(io.MousePos.x, track_rect.Min.x, track_rect.Max.x));
      }
      else
      {
        s_mouse_slider_capture_id = 0;
      }
    }
    else if (s_mouse_slider_capture_id == 0 && hit_visible && ImGui::IsMouseClicked(0) &&
             clipped_hit.Contains(io.MousePos) &&
             ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
    {
      s_mouse_slider_capture_id = id;
      dragging = true;
      ImGui::SetFocusID(id, win);
      if (GImGui->NavWindow != win)
        ImGui::FocusWindow(win);
      apply_norm(NXSlider::PosToNorm(io.MousePos.x, track_rect.Min.x, track_rect.Max.x));
    }
  }

  // Controller Left / Right (D-pad + left analog stick + keyboard arrows) with hold acceleration.
  if (allow_controller_lr && focused && input_allowed)
  {
    const bool left_down = ImGui::IsKeyDown(ImGuiKey_GamepadDpadLeft) ||
                           ImGui::IsKeyDown(ImGuiKey_GamepadLStickLeft) ||
                           ImGui::IsKeyDown(ImGuiKey_LeftArrow);
    const bool right_down = ImGui::IsKeyDown(ImGuiKey_GamepadDpadRight) ||
                            ImGui::IsKeyDown(ImGuiKey_GamepadLStickRight) ||
                            ImGui::IsKeyDown(ImGuiKey_RightArrow);
    const bool just_pressed = ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, false) ||
                              ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft, false) ||
                              ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) ||
                              ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false) ||
                              ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight, false) ||
                              ImGui::IsKeyPressed(ImGuiKey_RightArrow, false);
    const int dir = (right_down ? 1 : 0) - (left_down ? 1 : 0);
    if (dir != 0)
    {
      // Prevent horizontal ImGui focus escape while adjusting slider.
      ImGui::NavMoveRequestCancel();
    }
    const int step_count = s_slider_repeat.Step(id, dir, just_pressed, dt, total_steps);
    if (step_count != 0)
    {
      if (is_int)
      {
        const int nv = std::clamp(static_cast<int>(std::lround(*io_value + step_count * eff_step)),
                                  static_cast<int>(std::lround(min_val)), static_cast<int>(std::lround(max_val)));
        if (static_cast<double>(nv) != *io_value)
        {
          *io_value = static_cast<double>(nv);
          changed = true;
        }
      }
      else
      {
        const float nv = std::clamp(static_cast<float>(*io_value + step_count * eff_step),
                                    static_cast<float>(min_val), static_cast<float>(max_val));
        if (std::abs(static_cast<double>(nv) - *io_value) > 1e-6)
        {
          *io_value = static_cast<double>(nv);
          changed = true;
        }
      }
    }
  }
  else if (s_slider_repeat.active_id == id)
  {
    s_slider_repeat.Reset();
  }

#ifdef __SWITCH__
  if (changed && play_sfx)
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
#else
  (void)play_sfx;
#endif

  // Smooth animation state per slider ID
  const float target_norm = (muted_visual || !enabled) ? 0.0f : NXSlider::ValueToNorm(*io_value, min_val, max_val);
  const float target_focus = (focused || dragging) ? 1.0f : 0.0f;
  const float target_drag = dragging ? 1.0f : 0.0f;
  auto& anim = s_slider_anims[id];
  if (!anim.initialized || s_reduce_animations)
  {
    anim.visual_norm = target_norm;
    anim.focus_t = target_focus;
    anim.drag_t = target_drag;
    anim.initialized = true;
  }
  else
  {
    const float k_norm = dragging ? 1.0f : (1.0f - std::exp(-22.0f * dt));
    const float k_ui = 1.0f - std::exp(-18.0f * dt);
    anim.visual_norm += (target_norm - anim.visual_norm) * k_norm;
    anim.focus_t += (target_focus - anim.focus_t) * k_ui;
    anim.drag_t += (target_drag - anim.drag_t) * k_ui;
  }

  // Theme-aware modern rounded capsule track + crisp circular handle
  const bool compact = (style == SliderVisualStyle::CompactPanel);
  const bool dark_focused_row = (!compact && !s_light_theme && focused);
  const float track_h = std::max(LayoutScale(compact ? 6.0f : 7.0f), track_rect.GetHeight());
  const float track_cy = (track_rect.Min.y + track_rect.Max.y) * 0.5f;
  const ImVec2 t_min(track_rect.Min.x, track_cy - track_h * 0.5f);
  const ImVec2 t_max(track_rect.Max.x, track_cy + track_h * 0.5f);
  const float tw = std::max(1.0f, t_max.x - t_min.x);
  const float rounding = track_h * 0.5f;

  ImVec4 track_col;
  if (dark_focused_row)
    track_col = ImVec4(0.05f, 0.11f, 0.25f, 0.52f);
  else if (!s_light_theme)
    track_col = ImVec4(0.19f, 0.24f, 0.34f, 1.0f);
  else if (!s_anniversary_theme)
    track_col = focused ? ImVec4(0.55f, 0.64f, 0.78f, 0.85f) : ImVec4(0.74f, 0.78f, 0.85f, 1.0f);
  else
    track_col = focused ? ImVec4(0.50f, 0.55f, 0.60f, 0.85f) : ImVec4(0.64f, 0.66f, 0.62f, 1.0f);

  ImVec4 fill_col;
  if (muted_visual || !enabled)
    fill_col = s_light_theme ? ImVec4(0.52f, 0.57f, 0.65f, 0.75f) : ImVec4(0.36f, 0.42f, 0.54f, 0.85f);
  else if (dark_focused_row)
    fill_col = ImVec4(1.0f, 1.0f, 1.0f, 0.94f);
  else
    fill_col = UISecondaryStrongColor;

  dl->AddRectFilled(t_min, t_max, ImGui::GetColorU32(track_col), rounding);
  const float fill_w = tw * std::clamp(anim.visual_norm, 0.0f, 1.0f);
  if (fill_w > 1.0f)
    dl->AddRectFilled(t_min, ImVec2(t_min.x + std::max(fill_w, track_h), t_max.y), ImGui::GetColorU32(fill_col),
                      rounding);

  const float base_r = LayoutScale(compact ? 6.5f : 8.0f);
  const float active_r = LayoutScale(compact ? 8.2f : 9.8f);
  const float glow_t = std::max(anim.focus_t, anim.drag_t);
  const float thumb_r = base_r + (active_r - base_r) * glow_t;
  const ImVec2 thumb_c(t_min.x + tw * std::clamp(anim.visual_norm, 0.0f, 1.0f), track_cy);

  // Subtle focus / drag halo ring
  if (glow_t > 0.02f && enabled)
  {
    const float halo_r = thumb_r + LayoutScale(compact ? 3.5f : 4.5f) * glow_t;
    const float halo_a = (0.26f + 0.14f * anim.drag_t) * glow_t;
    const ImVec4 halo_col = dark_focused_row ? ImVec4(1.0f, 1.0f, 1.0f, halo_a * 1.15f)
                                             : ModAlpha(UISecondaryStrongColor, halo_a);
    dl->AddCircleFilled(thumb_c, halo_r, ImGui::GetColorU32(halo_col), 24);
  }

  // Soft drop shadow
  dl->AddCircleFilled(ImVec2(thumb_c.x, thumb_c.y + LayoutScale(1.4f)), thumb_r,
                      IM_COL32(0, 0, 0, s_light_theme ? 45 : 95), 24);

  // Crisp handle body + theme border
  const ImVec4 knob_fill = (muted_visual || !enabled)
                             ? (s_light_theme ? ImVec4(0.84f, 0.86f, 0.90f, 1.0f) : ImVec4(0.62f, 0.67f, 0.76f, 1.0f))
                             : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
  dl->AddCircleFilled(thumb_c, thumb_r, ImGui::GetColorU32(knob_fill), 24);
  if (s_light_theme)
  {
    const ImVec4 bcol = (muted_visual || !enabled) ? ImVec4(0.50f, 0.55f, 0.62f, 0.85f) : UISecondaryStrongColor;
    dl->AddCircle(thumb_c, thumb_r, ImGui::GetColorU32(bcol), 24, LayoutScale(1.6f));
  }
  else if (!dark_focused_row)
  {
    dl->AddCircle(thumb_c, thumb_r, ImGui::GetColorU32(ImVec4(0.08f, 0.12f, 0.20f, 0.45f)), 24, LayoutScale(1.0f));
  }

  return changed;
}

bool ImGuiFullscreen::IsSliderFocused()
{
  return s_slider_focused_curr || s_slider_focused_prev;
}

bool ImGuiFullscreen::IsSliderTouchCaptured()
{
  if (s_mouse_slider_capture_id != 0)
    return true;
#ifdef __SWITCH__
  return SwitchInputSource::IsTouchCaptured();
#else
  return false;
#endif
}

bool ImGuiFullscreen::IsSliderAdjusting()
{
  return IsSliderTouchCaptured() || (s_slider_repeat.dir != 0);
}

bool ImGuiFullscreen::DrawModernSliderInt(ImGuiID id, const ImRect& track_rect, const ImRect& hit_rect, s32* value,
                                          s32 min_val, s32 max_val, s32 step, bool focused, bool enabled,
                                          bool muted_visual, bool allow_controller_lr, bool play_sfx,
                                          SliderVisualStyle style)
{
  double dv = static_cast<double>(*value);
  const bool ch = DrawModernSliderVisualAndInput(id, track_rect, hit_rect, &dv, static_cast<double>(min_val),
                                                 static_cast<double>(max_val), static_cast<double>(step), true,
                                                 focused, enabled, muted_visual, allow_controller_lr, play_sfx, style);
  if (ch)
    *value = static_cast<s32>(std::lround(dv));
  return ch;
}

bool ImGuiFullscreen::DrawModernSliderFloat(ImGuiID id, const ImRect& track_rect, const ImRect& hit_rect, float* value,
                                            float min_val, float max_val, float step, bool focused, bool enabled,
                                            bool muted_visual, bool allow_controller_lr, bool play_sfx,
                                            SliderVisualStyle style)
{
  double dv = static_cast<double>(*value);
  const bool ch = DrawModernSliderVisualAndInput(id, track_rect, hit_rect, &dv, static_cast<double>(min_val),
                                                 static_cast<double>(max_val), static_cast<double>(step), false,
                                                 focused, enabled, muted_visual, allow_controller_lr, play_sfx, style);
  if (ch)
    *value = static_cast<float>(dv);
  return ch;
}

bool ImGuiFullscreen::RangeButton(const char* title, const char* summary, s32* value, s32 min, s32 max, s32 increment,
                                  const char* format, bool enabled /*= true*/,
                                  float height /*= LAYOUT_MENU_BUTTON_HEIGHT*/, ImFont* font /*= g_large_font*/,
                                  ImFont* summary_font /*= g_medium_font*/, const char* unset_label /*= nullptr*/,
                                  bool is_unset /*= false*/)
{
#ifdef __SWITCH__
  const float row_h = height + (summary ? 22.0f : 14.0f);
  ImRect bb;
  bool visible, hovered;
  MenuButtonFrame(title, enabled, row_h, &visible, &hovered, &bb, 0, 0.0f, false);
  if (!visible)
    return false;

  ImGuiWindow* cur_win = ImGui::GetCurrentWindow();
  const ImGuiID item_id = cur_win->GetID(title);
  const bool focused = enabled && (ImGui::IsItemFocused() || (GImGui->NavWindow == cur_win && GImGui->NavId == item_id));
  const bool dark_focused_row = (!s_light_theme && focused);

  const SmallString value_text =
    (is_unset && unset_label) ? SmallString(unset_label) : SmallString::from_sprintf(format, *value);
  const ImVec2 pill_pad = LayoutScale(12.0f, 3.0f);
  const ImVec2 value_size = font->CalcTextSizeA(font->FontSize * 0.86f, FLT_MAX, 0.0f, value_text.c_str());
  const ImVec2 pill_max(bb.Max.x, bb.Min.y + font->FontSize + pill_pad.y * 1.4f);
  const ImVec2 pill_min(pill_max.x - value_size.x - pill_pad.x * 2.0f, bb.Min.y - pill_pad.y * 0.2f);
  const float text_end = pill_min.x - LayoutScale(12.0f);
  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(3.0f);
  const ImRect title_bb(bb.Min, ImVec2(text_end, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_end, bb.Max.y - LayoutScale(20.0f)));

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec4 pill_bg = dark_focused_row ? ImVec4(1.0f, 1.0f, 1.0f, 0.20f)
                                          : (s_light_theme ? UIPrimaryDarkColor : ImVec4(0.10f, 0.14f, 0.21f, 0.95f));
  const ImVec4 pill_fg = dark_focused_row ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f)
                                          : (is_unset || !enabled ? UIDisabledColor : UIPrimaryTextColor);
  dl->AddRectFilled(pill_min, pill_max, ImGui::GetColorU32(pill_bg), (pill_max.y - pill_min.y) * 0.5f);
  dl->AddText(font, font->FontSize * 0.86f,
              ImVec2(std::floor((pill_min.x + pill_max.x - value_size.x) * 0.5f + 0.5f),
                     std::floor((pill_min.y + pill_max.y - value_size.y) * 0.5f + 0.5f)),
              ImGui::GetColorU32(pill_fg), value_text.c_str());

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
  else if (dark_focused_row)
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    if (dark_focused_row)
      ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImVec4(0.92f, 0.96f, 1.0f, 0.90f)));
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    if (dark_focused_row)
      ImGui::PopStyleColor();
    ImGui::PopFont();
  }

  if (!enabled || dark_focused_row)
    ImGui::PopStyleColor();

  const float track_cy = bb.Max.y - LayoutScale(10.0f);
  const ImRect track_rect(ImVec2(bb.Min.x, track_cy - LayoutScale(3.5f)),
                          ImVec2(bb.Max.x, track_cy + LayoutScale(3.5f)));
  const ImRect hit_rect(ImVec2(bb.Min.x - LayoutScale(6.0f), std::min(track_cy - LayoutScale(22.0f), bb.Max.y - LayoutScale(44.0f))),
                        ImVec2(bb.Max.x + LayoutScale(6.0f), bb.Max.y + LayoutScale(8.0f)));
  const bool changed = DrawModernSliderInt(item_id, track_rect, hit_rect, value, min, max, increment, focused, enabled,
                                           is_unset, true, true, SliderVisualStyle::SettingsRow);
  s_menu_button_index++;
  return changed;
#else
  (void)unset_label;
  (void)is_unset;
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

  const SmallString value_text = SmallString::from_sprintf(format, *value);
  const ImVec2 value_size(ImGui::CalcTextSize(value_text.c_str()));

  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
  const float text_end = bb.Max.x - value_size.x;
  const ImRect title_bb(bb.Min, ImVec2(text_end, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_end, bb.Max.y));

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::RenderTextClipped(bb.Min, bb.Max, value_text.c_str(), nullptr, nullptr, ImVec2(1.0f, 0.5f), &bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  if (pressed)
    ImGui::OpenPopup(title);

  bool changed = false;

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 180.0f));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

  if (ImGui::BeginPopupModal(title, nullptr,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    ImGui::SetNextItemWidth(LayoutScale(450.0f));
    changed = ImGui::SliderInt("##value", value, min, max, format, ImGuiSliderFlags_NoInput);

    BeginMenuButtons();
    if (MenuButton("OK", nullptr, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
      ImGui::CloseCurrentPopup();
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleVar(3);
  ImGui::PopFont();

  return changed;
#endif
}

bool ImGuiFullscreen::RangeButton(const char* title, const char* summary, float* value, float min, float max,
                                  float increment, const char* format, bool enabled /*= true*/,
                                  float height /*= LAYOUT_MENU_BUTTON_HEIGHT*/, ImFont* font /*= g_large_font*/,
                                  ImFont* summary_font /*= g_medium_font*/, const char* unset_label /*= nullptr*/,
                                  bool is_unset /*= false*/)
{
#ifdef __SWITCH__
  const float row_h = height + (summary ? 22.0f : 14.0f);
  ImRect bb;
  bool visible, hovered;
  MenuButtonFrame(title, enabled, row_h, &visible, &hovered, &bb, 0, 0.0f, false);
  if (!visible)
    return false;

  ImGuiWindow* cur_win = ImGui::GetCurrentWindow();
  const ImGuiID item_id = cur_win->GetID(title);
  const bool focused = enabled && (ImGui::IsItemFocused() || (GImGui->NavWindow == cur_win && GImGui->NavId == item_id));
  const bool dark_focused_row = (!s_light_theme && focused);

  const SmallString value_text =
    (is_unset && unset_label) ? SmallString(unset_label) : SmallString::from_sprintf(format, *value);
  const ImVec2 pill_pad = LayoutScale(12.0f, 3.0f);
  const ImVec2 value_size = font->CalcTextSizeA(font->FontSize * 0.86f, FLT_MAX, 0.0f, value_text.c_str());
  const ImVec2 pill_max(bb.Max.x, bb.Min.y + font->FontSize + pill_pad.y * 1.4f);
  const ImVec2 pill_min(pill_max.x - value_size.x - pill_pad.x * 2.0f, bb.Min.y - pill_pad.y * 0.2f);
  const float text_end = pill_min.x - LayoutScale(12.0f);
  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(3.0f);
  const ImRect title_bb(bb.Min, ImVec2(text_end, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_end, bb.Max.y - LayoutScale(20.0f)));

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec4 pill_bg = dark_focused_row ? ImVec4(1.0f, 1.0f, 1.0f, 0.20f)
                                          : (s_light_theme ? UIPrimaryDarkColor : ImVec4(0.10f, 0.14f, 0.21f, 0.95f));
  const ImVec4 pill_fg = dark_focused_row ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f)
                                          : (is_unset || !enabled ? UIDisabledColor : UIPrimaryTextColor);
  dl->AddRectFilled(pill_min, pill_max, ImGui::GetColorU32(pill_bg), (pill_max.y - pill_min.y) * 0.5f);
  dl->AddText(font, font->FontSize * 0.86f,
              ImVec2(std::floor((pill_min.x + pill_max.x - value_size.x) * 0.5f + 0.5f),
                     std::floor((pill_min.y + pill_max.y - value_size.y) * 0.5f + 0.5f)),
              ImGui::GetColorU32(pill_fg), value_text.c_str());

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
  else if (dark_focused_row)
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    if (dark_focused_row)
      ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImVec4(0.92f, 0.96f, 1.0f, 0.90f)));
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    if (dark_focused_row)
      ImGui::PopStyleColor();
    ImGui::PopFont();
  }

  if (!enabled || dark_focused_row)
    ImGui::PopStyleColor();

  const float track_cy = bb.Max.y - LayoutScale(10.0f);
  const ImRect track_rect(ImVec2(bb.Min.x, track_cy - LayoutScale(3.5f)),
                          ImVec2(bb.Max.x, track_cy + LayoutScale(3.5f)));
  const ImRect hit_rect(ImVec2(bb.Min.x - LayoutScale(6.0f), std::min(track_cy - LayoutScale(22.0f), bb.Max.y - LayoutScale(44.0f))),
                        ImVec2(bb.Max.x + LayoutScale(6.0f), bb.Max.y + LayoutScale(8.0f)));
  const bool changed = DrawModernSliderFloat(item_id, track_rect, hit_rect, value, min, max, increment, focused,
                                             enabled, is_unset, true, true, SliderVisualStyle::SettingsRow);
  s_menu_button_index++;
  return changed;
#else
  (void)unset_label;
  (void)is_unset;
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

  const SmallString value_text = SmallString::from_sprintf(format, *value);
  const ImVec2 value_size(ImGui::CalcTextSize(value_text.c_str()));

  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
  const float text_end = bb.Max.x - value_size.x;
  const ImRect title_bb(bb.Min, ImVec2(text_end, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_end, bb.Max.y));

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
  ImGui::RenderTextClipped(bb.Min, bb.Max, value_text.c_str(), nullptr, nullptr, ImVec2(1.0f, 0.5f), &bb);
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  if (pressed)
    ImGui::OpenPopup(title);

  bool changed = false;

  ImGui::SetNextWindowSize(LayoutScale(500.0f, 180.0f));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING,
                                                              ImGuiFullscreen::LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));

  if (ImGui::BeginPopupModal(title, nullptr,
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
  {
    ImGui::SetNextItemWidth(LayoutScale(450.0f));
    changed = ImGui::SliderFloat("##value", value, min, max, format, ImGuiSliderFlags_NoInput);

    BeginMenuButtons();
    if (MenuButton("OK", nullptr, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
      ImGui::CloseCurrentPopup();
    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleVar(3);
  ImGui::PopFont();

  return changed;
#endif
}

bool ImGuiFullscreen::MenuButtonWithValue(const char* title, const char* summary, const char* value, bool enabled,
                                          float height, ImFont* font, ImFont* summary_font)
{
  ImRect bb;
  bool visible, hovered;
  bool pressed = MenuButtonFrame(title, enabled, height, &visible, &hovered, &bb);
  if (!visible)
    return false;

#ifdef __SWITCH__
  ImFont* pill_font = g_medium_font ? g_medium_font : font;
  float pill_font_size = LayoutScale(17.5f);
  const float max_pill_w = (bb.Max.x - bb.Min.x) * 0.56f;
  const float pill_pad_x = LayoutScale(14.0f);
  const float pill_pad_y = LayoutScale(6.0f);
  ImVec2 value_size(pill_font->CalcTextSizeA(pill_font_size, FLT_MAX, 0.0f, value));
  const float max_text_w = std::max(LayoutScale(40.0f), max_pill_w - pill_pad_x * 2.0f);
  if (value_size.x > max_text_w && value_size.x > 0.0f)
  {
    pill_font_size = std::max(LayoutScale(13.0f), pill_font_size * (max_text_w / value_size.x));
    value_size = pill_font->CalcTextSizeA(pill_font_size, FLT_MAX, 0.0f, value);
  }
  const float pill_w = std::min(value_size.x + pill_pad_x * 2.0f, max_pill_w);
  const float pill_h = std::max(font->FontSize + LayoutScale(8.0f), pill_font_size + pill_pad_y * 2.0f);
  const float pill_y = std::floor(bb.Min.y + ((bb.Max.y - bb.Min.y) - pill_h) * 0.5f + 0.5f);
  const ImRect pill_bb(ImVec2(std::floor(bb.Max.x - pill_w + 0.5f), pill_y),
                       ImVec2(std::floor(bb.Max.x + 0.5f), pill_y + pill_h));
  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
  const float text_end = pill_bb.Min.x - LayoutScale(14.0f);
#else
  const ImVec2 value_size(ImGui::CalcTextSize(value));
  const float midpoint = bb.Min.y + font->FontSize + LayoutScale(4.0f);
  const float text_end = bb.Max.x - value_size.x;
#endif
  const ImRect title_bb(bb.Min, ImVec2(text_end, midpoint));
  const ImRect summary_bb(ImVec2(bb.Min.x, midpoint), ImVec2(text_end, bb.Max.y));

  if (!enabled)
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(title_bb.Min, title_bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &title_bb);
#ifdef __SWITCH__
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pill_bb.Min, pill_bb.Max, ImGui::GetColorU32(UIPrimaryDarkColor), LayoutScale(6.0f));
    dl->AddRect(pill_bb.Min, pill_bb.Max, ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(6.0f));
    const ImRect value_inner(ImVec2(pill_bb.Min.x + pill_pad_x * 0.65f, pill_bb.Min.y),
                             ImVec2(pill_bb.Max.x - pill_pad_x * 0.65f, pill_bb.Max.y));
    const float tx = std::floor(std::max(value_inner.Min.x, pill_bb.Min.x + (pill_w - value_size.x) * 0.5f) + 0.5f);
    const float ty = std::floor(pill_bb.Min.y + (pill_h - value_size.y) * 0.5f + 0.5f);
    dl->PushClipRect(value_inner.Min, value_inner.Max, true);
    dl->AddText(pill_font, pill_font_size, ImVec2(tx, ty),
                ImGui::GetColorU32(enabled ? UIPrimaryTextColor : UIDisabledColor), value);
    dl->PopClipRect();
  }
#else
  ImGui::RenderTextClipped(bb.Min, bb.Max, value, nullptr, nullptr, ImVec2(1.0f, 0.5f), &bb);
#endif
  ImGui::PopFont();

  if (summary)
  {
    ImGui::PushFont(summary_font);
    ImGui::RenderTextClipped(summary_bb.Min, summary_bb.Max, summary, nullptr, nullptr, ImVec2(0.0f, 0.0f),
                             &summary_bb);
    ImGui::PopFont();
  }

  if (!enabled)
    ImGui::PopStyleColor();

  return pressed;
}

bool ImGuiFullscreen::EnumChoiceButtonImpl(const char* title, const char* summary, s32* value_pointer,
                                           const char* (*to_display_name_function)(s32 value, void* opaque),
                                           void* opaque, u32 count, bool enabled, float height, ImFont* font,
                                           ImFont* summary_font)
{
  const bool pressed = MenuButtonWithValue(title, summary, to_display_name_function(*value_pointer, opaque), enabled,
                                           height, font, summary_font);

  if (pressed)
  {
    s_enum_choice_button_id = ImGui::GetID(title);
    s_enum_choice_button_value = *value_pointer;
    s_enum_choice_button_set = false;

    ChoiceDialogOptions options;
    options.reserve(count);
    for (u32 i = 0; i < count; i++)
      options.emplace_back(to_display_name_function(static_cast<s32>(i), opaque),
                           static_cast<u32>(*value_pointer) == i);
    OpenChoiceDialog(title, false, std::move(options), [](s32 index, const std::string& title, bool checked) {
      if (index >= 0)
        s_enum_choice_button_value = index;

      s_enum_choice_button_set = true;
      CloseChoiceDialog();
    });
  }

  bool changed = false;
  if (s_enum_choice_button_set && s_enum_choice_button_id == ImGui::GetID(title))
  {
    changed = s_enum_choice_button_value != *value_pointer;
    if (changed)
      *value_pointer = s_enum_choice_button_value;

    s_enum_choice_button_id = 0;
    s_enum_choice_button_value = 0;
    s_enum_choice_button_set = false;
  }

  return changed;
}

void ImGuiFullscreen::DrawShadowedText(ImDrawList* dl, ImFont* font, const ImVec2& pos, u32 col, const char* text,
                                       const char* text_end /*= nullptr*/, float wrap_width /*= 0.0f*/)
{
  dl->AddText(font, font->FontSize, pos + LayoutScale(1.0f, 1.0f),
              s_light_theme ? IM_COL32(255, 255, 255, 100) : IM_COL32(0, 0, 0, 100), text, text_end, wrap_width);
  dl->AddText(font, font->FontSize, pos, col, text, text_end, wrap_width);
}

void ImGuiFullscreen::BeginNavBar(float x_padding /*= LAYOUT_MENU_BUTTON_X_PADDING*/,
                                  float y_padding /*= LAYOUT_MENU_BUTTON_Y_PADDING*/)
{
  s_menu_button_index = 0;

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, LayoutScale(x_padding, y_padding));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, LayoutScale(1.0f, 1.0f));
  PushPrimaryColor();
}

void ImGuiFullscreen::EndNavBar()
{
  PopPrimaryColor();
  ImGui::PopStyleVar(4);
}

void ImGuiFullscreen::NavTitle(const char* title, float height /*= LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY*/,
                               ImFont* font /*= g_large_font*/)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems)
    return;

  s_menu_button_index++;

  const ImVec2 text_size(font->CalcTextSizeA(font->FontSize, std::numeric_limits<float>::max(), 0.0f, title));
  const ImVec2 pos(window->DC.CursorPos);
  const ImGuiStyle& style = ImGui::GetStyle();
  const ImVec2 size = ImVec2(text_size.x, LayoutScale(height) + style.FramePadding.y * 2.0f);

  ImGui::ItemSize(
    ImVec2(size.x + style.FrameBorderSize + style.ItemSpacing.x, size.y + style.FrameBorderSize + style.ItemSpacing.y));
  ImGui::SameLine();

  ImRect bb(pos, pos + size);
  if (ImGui::IsClippedEx(bb, 0))
    return;

  bb.Min.y += style.FramePadding.y;
  bb.Max.y -= style.FramePadding.y;

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(bb.Min, bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &bb);
  ImGui::PopFont();
}

void ImGuiFullscreen::RightAlignNavButtons(u32 num_items /*= 0*/,
                                           float item_width /*= LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY*/,
                                           float item_height /*= LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY*/)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiStyle& style = ImGui::GetStyle();

  const float total_item_width =
    style.FramePadding.x * 2.0f + style.FrameBorderSize + style.ItemSpacing.x + LayoutScale(item_width);
  const float margin = total_item_width * static_cast<float>(num_items);
  ImGui::SetCursorPosX(window->InnerClipRect.Max.x - margin - style.FramePadding.x);
}

bool ImGuiFullscreen::NavButton(const char* title, bool is_active, bool enabled /* = true */, float width /* = -1.0f */,
                                float height /* = LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY */,
                                ImFont* font /* = g_large_font */)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems)
    return false;

  s_menu_button_index++;

  const ImVec2 text_size(font->CalcTextSizeA(font->FontSize, std::numeric_limits<float>::max(), 0.0f, title));
  const ImVec2 pos(window->DC.CursorPos);
  const ImGuiStyle& style = ImGui::GetStyle();
  const ImVec2 size = ImVec2(((width < 0.0f) ? text_size.x : LayoutScale(width)) + style.FramePadding.x * 2.0f,
                             LayoutScale(height) + style.FramePadding.y * 2.0f);

  ImGui::ItemSize(
    ImVec2(size.x + style.FrameBorderSize + style.ItemSpacing.x, size.y + style.FrameBorderSize + style.ItemSpacing.y));
  ImGui::SameLine();

  ImRect bb(pos, pos + size);
  const ImGuiID id = window->GetID(title);
  if (enabled)
  {
    // bit contradictory - we don't want this button to be used for *gamepad* navigation, since they're usually
    // activated with the bumpers and/or the back button.
    if (!ImGui::ItemAdd(bb, id, nullptr, ImGuiItemFlags_NoNav | ImGuiItemFlags_NoNavDefaultFocus))
      return false;
  }
  else
  {
    if (ImGui::IsClippedEx(bb, id))
      return false;
  }

  bool held;
  bool pressed;
  bool hovered;
  if (enabled)
  {
    pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, ImGuiButtonFlags_NoNavFocus);
    if (hovered)
    {
      const ImU32 col = ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, 1.0f);
      DrawMenuButtonFrame(bb.Min, bb.Max, col, true, 0.0f);
    }
  }
  else
  {
    pressed = false;
    held = false;
    hovered = false;
  }

  bb.Min += style.FramePadding;
  bb.Max -= style.FramePadding;

  ImGui::PushStyleColor(
    ImGuiCol_Text,
    ImGui::GetColorU32(enabled ? (is_active ? ImGuiCol_Text : ImGuiCol_TextDisabled) : ImGuiCol_ButtonHovered));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(bb.Min, bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &bb);
  ImGui::PopFont();

  ImGui::PopStyleColor();

  return pressed;
}

bool ImGuiFullscreen::NavTab(const char* title, bool is_active, bool enabled /* = true */, float width, float height,
                             const ImVec4& background, ImFont* font /* = g_large_font */)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems)
    return false;

  s_menu_button_index++;

  const ImVec2 text_size(font->CalcTextSizeA(font->FontSize, std::numeric_limits<float>::max(), 0.0f, title));
  const ImVec2 pos(window->DC.CursorPos);
  const ImVec2 size = ImVec2(((width < 0.0f) ? text_size.x : LayoutScale(width)), LayoutScale(height));

  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
  ImGui::ItemSize(ImVec2(size.x, size.y));
  ImGui::SameLine();
  ImGui::PopStyleVar();

  ImRect bb(pos, pos + size);
  const ImGuiID id = window->GetID(title);
  if (enabled)
  {
    // bit contradictory - we don't want this button to be used for *gamepad* navigation, since they're usually
    // activated with the bumpers and/or the back button.
    if (!ImGui::ItemAdd(bb, id, nullptr, ImGuiItemFlags_NoNav | ImGuiItemFlags_NoNavDefaultFocus))
      return false;
  }
  else
  {
    if (ImGui::IsClippedEx(bb, id))
      return false;
  }

  bool held;
  bool pressed;
  bool hovered;
  if (enabled)
  {
    pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, ImGuiButtonFlags_NoNavFocus);
  }
  else
  {
    pressed = false;
    held = false;
    hovered = false;
  }

  const ImU32 col =
    hovered ? ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, 1.0f) :
              ImGui::GetColorU32(is_active ? background : ImVec4(background.x, background.y, background.z, 0.5f));

  DrawMenuButtonFrame(bb.Min, bb.Max, col, true, 0.0f);

  if (is_active)
  {
    const float line_thickness = LayoutScale(2.0f);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(bb.Min.x, bb.Max.y - line_thickness),
                                        ImVec2(bb.Max.x, bb.Max.y - line_thickness),
                                        ImGui::GetColorU32(ImGuiCol_TextDisabled), line_thickness);
  }

  const ImVec2 pad(std::max((size.x - text_size.x) * 0.5f, 0.0f), std::max((size.y - text_size.y) * 0.5f, 0.0f));
  bb.Min += pad;
  bb.Max -= pad;

  ImGui::PushStyleColor(
    ImGuiCol_Text,
    ImGui::GetColorU32(enabled ? (is_active ? ImGuiCol_Text : ImGuiCol_TextDisabled) : ImGuiCol_ButtonHovered));

  ImGui::PushFont(font);
  ImGui::RenderTextClipped(bb.Min, bb.Max, title, nullptr, nullptr, ImVec2(0.0f, 0.0f), &bb);
  ImGui::PopFont();

  ImGui::PopStyleColor();

  return pressed;
}

static float s_horizontal_item_width;
bool ImGuiFullscreen::BeginHorizontalMenu(const char* name, const ImVec2& position, const ImVec2& size, u32 num_items)
{
  s_menu_button_index = 0;

  const float item_padding = LayoutScale(LAYOUT_HORIZONTAL_MENU_PADDING);
  const float item_spacing = LayoutScale(30.0f);
  const float item_width = std::min(LayoutScale(LAYOUT_HORIZONTAL_MENU_ITEM_WIDTH),
    (size.x-LayoutScale(40.0f)-item_spacing*static_cast<float>(num_items-1))/static_cast<float>(num_items));
  s_horizontal_item_width=item_width;
  const float menu_width = static_cast<float>(num_items) * (item_width + item_spacing) - item_spacing;
  const float menu_height = LayoutScale(LAYOUT_HORIZONTAL_MENU_HEIGHT);

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(item_padding, item_padding));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, LayoutScale(1.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(item_spacing, 0.0f));

  if (!BeginFullscreenWindow(position, size, name, UIBackgroundColor, 0.0f, 0.0f))
    return false;

  ImGui::SetCursorPos(ImVec2((size.x - menu_width) * 0.5f, (size.y - menu_height) * 0.5f));

  PrerenderMenuButtonBorder();
  return true;
}

void ImGuiFullscreen::EndHorizontalMenu()
{
  ImGui::PopStyleVar(4);
  EndFullscreenWindow();
}

bool ImGuiFullscreen::HorizontalMenuItem(GPUTexture* icon, const char* title, const char* description)
{
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems)
    return false;

  const ImVec2 pos = window->DC.CursorPos;
  const ImVec2 size(s_horizontal_item_width,LayoutScale(LAYOUT_HORIZONTAL_MENU_HEIGHT));
  ImRect bb = ImRect(pos, pos + size);

  const ImGuiID id = window->GetID(title);
  ImGui::ItemSize(size);
  if (!ImGui::ItemAdd(bb, id))
    return false;

  bool held;
  bool hovered;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, 0);
  if (hovered)
  {
    const ImU32 col = ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered, 1.0f);

    const float t = static_cast<float>(std::min(std::abs(std::sin(ImGui::GetTime() * 0.75) * 1.1), 1.0));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ImGuiCol_Border, t));

    DrawMenuButtonFrame(bb.Min, bb.Max, col, true, 0.0f);

    ImGui::PopStyleColor();
  }

  const ImGuiStyle& style = ImGui::GetStyle();
  bb.Min += style.FramePadding;
  bb.Max -= style.FramePadding;

  const float avail_width = bb.Max.x - bb.Min.x;
  const float icon_size = std::min(LayoutScale(150.0f),avail_width);
  const ImVec2 icon_pos = bb.Min + ImVec2((avail_width - icon_size) * 0.5f, 0.0f);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddImage(reinterpret_cast<ImTextureID>(icon), icon_pos, icon_pos + ImVec2(icon_size, icon_size));

  ImFont* title_font = g_large_font;
  const ImVec2 title_size = title_font->CalcTextSizeA(title_font->FontSize, avail_width, 0.0f, title);
  const ImVec2 title_pos =
    ImVec2(bb.Min.x + (avail_width - title_size.x) * 0.5f, icon_pos.y + icon_size + LayoutScale(10.0f));
  const ImVec4 title_bb = ImVec4(title_pos.x, title_pos.y, title_pos.x + title_size.x, title_pos.y + title_size.y);

  dl->AddText(title_font, title_font->FontSize, title_pos, ImGui::GetColorU32(ImGuiCol_Text), title, nullptr, 0.0f,
              &title_bb);

  ImFont* desc_font = g_medium_font;
  const ImVec2 desc_size = desc_font->CalcTextSizeA(desc_font->FontSize, avail_width, avail_width, description);
  const ImVec2 desc_pos = ImVec2(bb.Min.x + (avail_width - desc_size.x) * 0.5f, title_bb.w + LayoutScale(10.0f));
  const ImVec4 desc_bb = ImVec4(desc_pos.x, desc_pos.y, desc_pos.x + desc_size.x, desc_pos.y + desc_size.y);

  dl->AddText(desc_font, desc_font->FontSize, desc_pos, ImGui::GetColorU32(ImGuiCol_Text), description, nullptr,
              avail_width, &desc_bb);

  ImGui::SameLine();

  s_menu_button_index++;
  return pressed;
}

void ImGuiFullscreen::PopulateFileSelectorItems()
{
  s_file_selector_items.clear();

  if (s_file_selector_current_directory.empty())
  {
    for (std::string& root_path : FileSystem::GetRootDirectoryList())
      s_file_selector_items.emplace_back(fmt::format(ICON_FA_FOLDER " {}", root_path), std::move(root_path), false);
  }
  else
  {
    FileSystem::FindResultsArray results;
    FileSystem::FindFiles(s_file_selector_current_directory.c_str(), "*",
                          FILESYSTEM_FIND_FILES | FILESYSTEM_FIND_FOLDERS | FILESYSTEM_FIND_HIDDEN_FILES |
                            FILESYSTEM_FIND_RELATIVE_PATHS,
                          &results);

    std::string parent_path;
    std::string::size_type sep_pos = s_file_selector_current_directory.rfind(FS_OSPATH_SEPARATOR_CHARACTER);
    if (sep_pos != std::string::npos)
      parent_path = Path::Canonicalize(s_file_selector_current_directory.substr(0, sep_pos));

#ifdef __SWITCH__
    s_file_selector_items.emplace_back(ICON_FA_FOLDER_OPEN "  Up One Folder", std::move(parent_path), false);
#else
    s_file_selector_items.emplace_back(ICON_FA_FOLDER_OPEN "  <Parent Directory>", std::move(parent_path), false);
#endif
    std::sort(results.begin(), results.end(), [](const FILESYSTEM_FIND_DATA& lhs, const FILESYSTEM_FIND_DATA& rhs) {
      if ((lhs.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY) !=
          (rhs.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY))
        return (lhs.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY) != 0;

      // return std::lexicographical_compare(lhs.FileName.begin(), lhs.FileName.end(), rhs.FileName.begin(),
      // rhs.FileName.end());
      return (StringUtil::Strcasecmp(lhs.FileName.c_str(), rhs.FileName.c_str()) < 0);
    });

    for (const FILESYSTEM_FIND_DATA& fd : results)
    {
      std::string full_path =
        fmt::format("{}" FS_OSPATH_SEPARATOR_STR "{}", s_file_selector_current_directory, fd.FileName);

      if (fd.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY)
      {
        std::string title = fmt::format(ICON_FA_FOLDER " {}", fd.FileName);
        s_file_selector_items.emplace_back(std::move(title), std::move(full_path), false);
      }
      else
      {
        if (s_file_selector_filters.empty() ||
            std::none_of(s_file_selector_filters.begin(), s_file_selector_filters.end(),
                         [&fd](const std::string& filter) {
                           return StringUtil::WildcardMatch(fd.FileName.c_str(), filter.c_str());
                         }))
        {
          continue;
        }

        std::string title = fmt::format(ICON_FA_FILE " {}", fd.FileName);
        s_file_selector_items.emplace_back(std::move(title), std::move(full_path), true);
      }
    }
  }
}

void ImGuiFullscreen::SetFileSelectorDirectory(std::string dir)
{
  while (!dir.empty() && dir.back() == FS_OSPATH_SEPARATOR_CHARACTER)
    dir.erase(dir.size() - 1);

  s_file_selector_current_directory = std::move(dir);
  PopulateFileSelectorItems();
}

bool ImGuiFullscreen::IsFileSelectorOpen()
{
  return s_file_selector_open;
}

void ImGuiFullscreen::OpenFileSelector(std::string_view title, bool select_directory, FileSelectorCallback callback,
                                       FileSelectorFilters filters, std::string initial_directory)
{
  if (s_file_selector_open)
    CloseFileSelector();

  s_file_selector_open = true;
  s_file_selector_directory = select_directory;
  s_file_selector_open_t = 0.0f;
  s_file_selector_title = fmt::format("{}##file_selector", title);
  s_file_selector_callback = std::move(callback);
  s_file_selector_filters = std::move(filters);

  if (initial_directory.empty() || !FileSystem::DirectoryExists(initial_directory.c_str()))
    initial_directory = FileSystem::GetWorkingDirectory();
  SetFileSelectorDirectory(std::move(initial_directory));
  QueueResetFocus();
}

void ImGuiFullscreen::CloseFileSelector()
{
  if (!s_file_selector_open)
    return;

  s_file_selector_open = false;
  s_file_selector_directory = false;
  std::string().swap(s_file_selector_title);
  FileSelectorCallback().swap(s_file_selector_callback);
  FileSelectorFilters().swap(s_file_selector_filters);
  std::string().swap(s_file_selector_current_directory);
  s_file_selector_items.clear();
  ImGui::CloseCurrentPopup();
  QueueResetFocus();
}

void ImGuiFullscreen::DrawFileSelector()
{
  if (!s_file_selector_open)
    return;

#ifdef __SWITCH__
  s_file_selector_open_t = s_reduce_animations ? 1.0f : std::min(1.0f, s_file_selector_open_t + ImGui::GetIO().DeltaTime * 9.5f);
  const float fs_ease = 1.0f - (1.0f - s_file_selector_open_t) * (1.0f - s_file_selector_open_t) * (1.0f - s_file_selector_open_t);
  ImGui::SetNextWindowSize(LayoutScale(980.0f, 580.0f));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f + ImVec2(0.0f, (1.0f - fs_ease) * LayoutScale(10.0f)),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
#else
  ImGui::SetNextWindowSize(LayoutScale(1000.0f, 650.0f));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
#endif
  ImGui::OpenPopup(s_file_selector_title.c_str());

  FileSelectorItem* selected = nullptr;

  ImGui::PushFont(g_large_font);
#ifdef __SWITCH__
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(16.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.2f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(22.0f, 18.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.25f, fs_ease));
#else
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
#endif
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBg, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBgActive, UIPrimaryColor);
#ifdef __SWITCH__
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPopupBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, s_light_theme ? ImVec4(0.08f, 0.12f, 0.20f, 0.34f * fs_ease)
                                                                 : ImVec4(0.03f, 0.05f, 0.10f, 0.58f * fs_ease));
#endif

  bool is_open = !WantsToCloseMenu();
  bool directory_selected = false;
  const ImGuiWindowFlags fs_flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
#ifdef __SWITCH__
    | ImGuiWindowFlags_NoTitleBar
#endif
    ;
  if (ImGui::BeginPopupModal(s_file_selector_title.c_str(), &is_open, fs_flags))
  {
#ifdef __SWITCH__
    {
      const std::string_view hdr = RemoveHash(s_file_selector_title);
      ImGui::TextColored(UIPrimaryTextColor, "%.*s", static_cast<int>(hdr.size()), hdr.data());
      if (!s_file_selector_current_directory.empty())
      {
        ImGui::PushFont(g_medium_font);
        ImGui::TextColored(UIDisabledColor, ICON_FA_FOLDER_OPEN "  %s", s_file_selector_current_directory.c_str());
        ImGui::PopFont();
      }
      const ImVec2 lp = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddLine(ImVec2(lp.x, lp.y + LayoutScale(6.0f)),
                                          ImVec2(lp.x + ImGui::GetContentRegionAvail().x, lp.y + LayoutScale(6.0f)),
                                          ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(1.0f));
      ImGui::Dummy(ImVec2(0, LayoutScale(12.0f)));
    }
#endif
    ImGui::PushStyleColor(ImGuiCol_Text, UIBackgroundTextColor);

    BeginMenuButtons();
    ResetFocusHere();

#ifndef __SWITCH__
    if (!s_file_selector_current_directory.empty())
    {
      MenuButton(fmt::format(ICON_FA_FOLDER_OPEN " {}", s_file_selector_current_directory).c_str(), nullptr, false,
                 LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY);
    }
#endif

    if (s_file_selector_directory && !s_file_selector_current_directory.empty())
    {
      if (MenuButton(ICON_FA_FOLDER_PLUS " <Use This Directory>", nullptr, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
        directory_selected = true;
    }

    for (FileSelectorItem& item : s_file_selector_items)
    {
      if (MenuButton(item.display_name.c_str(), nullptr, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
        selected = &item;
    }

    EndMenuButtons();

    ImGui::PopStyleColor(1);

    ImGui::EndPopup();
  }
  else
  {
    is_open = false;
  }

  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(3);
#ifdef __SWITCH__
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(3);
#endif
  ImGui::PopFont();

  if (is_open)
    GetFileSelectorHelpText(s_fullscreen_footer_text);

  if (selected)
  {
    if (selected->is_file)
    {
      // The handler may close or replace the selector. Its captures and path
      // must outlive that dialog, as with the choice dialog below.
      const auto callback = s_file_selector_callback;
      const std::string path = selected->full_path;
      callback(path);
    }
    else
    {
      SetFileSelectorDirectory(std::move(selected->full_path));
      QueueResetFocus();
    }
  }
  else if (directory_selected)
  {
    const auto callback = s_file_selector_callback;
    const std::string path = s_file_selector_current_directory;
    callback(path);
  }
  else if (!is_open)
  {
    auto callback = std::move(s_file_selector_callback);
    CloseFileSelector();
    callback({});
  }
  else
  {
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false) || ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu, false))
    {
      if (!s_file_selector_items.empty() && s_file_selector_items.front().display_name == ICON_FA_FOLDER_OPEN
#ifdef __SWITCH__
                                              "  Up One Folder")
#else
                                              "  <Parent Directory>")
#endif
      {
        SetFileSelectorDirectory(std::move(s_file_selector_items.front().full_path));
        QueueResetFocus();
      }
    }
  }
}

void ImGuiFullscreen::SetReduceAnimations(bool reduce)
{
  s_reduce_animations = reduce;
}

bool ImGuiFullscreen::GetReduceAnimations()
{
  return s_reduce_animations;
}

void ImGuiFullscreen::SetBackgroundProgressSuppressed(bool suppressed)
{
  s_suppress_background_progress = suppressed;
}

bool ImGuiFullscreen::IsChoiceDialogOpen()
{
  return s_choice_dialog_open;
}

void ImGuiFullscreen::OpenChoiceDialog(std::string_view title, bool checkable, ChoiceDialogOptions options,
                                       ChoiceDialogCallback callback)
{
  if (s_choice_dialog_open)
    CloseChoiceDialog();

  s_choice_dialog_open = true;
  s_choice_dialog_checkable = checkable;
  s_choice_dialog_title = fmt::format("{}##choice_dialog", title);
  s_choice_dialog_options = std::move(options);
  s_choice_dialog_callback = std::move(callback);
  s_choice_dialog_anchor.reset();
  s_choice_dialog_open_t = s_reduce_animations ? 1.0f : 0.0f;
#ifdef __SWITCH__
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
#endif
  QueueResetFocus();
}

void ImGuiFullscreen::OpenAnchoredChoiceDialog(std::string_view title, const ImRect& anchor, bool checkable,
                                               ChoiceDialogOptions options, ChoiceDialogCallback callback)
{
  OpenChoiceDialog(title, checkable, std::move(options), std::move(callback));
  s_choice_dialog_anchor = anchor;
}

void ImGuiFullscreen::CloseChoiceDialog()
{
  if (!s_choice_dialog_open)
    return;

  s_choice_dialog_open = false;
  s_choice_dialog_checkable = false;
  s_choice_dialog_anchor.reset();
  s_choice_dialog_open_t = 1.0f;
#ifdef __SWITCH__
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
#endif
  std::string().swap(s_choice_dialog_title);
  ChoiceDialogOptions().swap(s_choice_dialog_options);
  ChoiceDialogCallback().swap(s_choice_dialog_callback);
  QueueResetFocus();
}

void ImGuiFullscreen::DrawChoiceDialog()
{
  if (!s_choice_dialog_open)
    return;

  if (s_reduce_animations)
    s_choice_dialog_open_t = 1.0f;
  else
    s_choice_dialog_open_t = std::min(1.0f, s_choice_dialog_open_t + ImGui::GetIO().DeltaTime * 9.5f);
  const float ease = 1.0f - (1.0f - s_choice_dialog_open_t) * (1.0f - s_choice_dialog_open_t) *
                              (1.0f - s_choice_dialog_open_t);

  ImGui::PushFont(g_large_font);
#ifdef __SWITCH__
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(16.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.2f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 16.0f));
#else
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
#endif
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBg, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBgActive, UIPrimaryColor);
#ifdef __SWITCH__
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.25f, ease));
  const bool anchored = s_choice_dialog_anchor.has_value();
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPopupBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg,
                        anchored ? (s_light_theme ? ImVec4(0.08f, 0.12f, 0.20f, 0.18f * ease)
                                                  : ImVec4(0.03f, 0.05f, 0.10f, 0.30f * ease))
                                 : (s_light_theme ? ImVec4(0.08f, 0.12f, 0.20f, 0.34f * ease)
                                                  : ImVec4(0.03f, 0.05f, 0.10f, 0.58f * ease)));
  float width = LayoutScale(640.0f);
  const float title_height = anchored ? LayoutScale(32.0f) : LayoutScale(84.0f);
  if (anchored)
  {
    float max_label = LayoutScale(180.0f);
    for (const auto& opt : s_choice_dialog_options)
    {
      const float lw = g_large_font->CalcTextSizeA(g_large_font->FontSize, FLT_MAX, 0.0f, opt.first.c_str()).x;
      max_label = std::max(max_label, lw);
    }
    width = std::clamp(max_label + LayoutScale(92.0f), LayoutScale(260.0f), LayoutScale(520.0f));
  }
  const float height =
    std::min(LayoutScale(anchored ? 390.0f : 560.0f),
             title_height + LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + (LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f)) *
                              static_cast<float>(std::max<size_t>(1, s_choice_dialog_options.size())));
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  ImVec2 pos = (display - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f;
  ImVec2 pivot(0.5f, 0.5f);
  if (anchored)
  {
    const ImRect& a = *s_choice_dialog_anchor;
    const float margin = LayoutScale(14.0f);
    const float max_y = display.y - LayoutScale(LAYOUT_FOOTER_HEIGHT + 16.0f) - height;
    float px = a.Max.x - width;
    px = std::clamp(px, margin, std::max(margin, display.x - width - margin));
    float py = a.Max.y + LayoutScale(6.0f);
    if (py > max_y && (a.Min.y - height - LayoutScale(6.0f)) >= margin)
      py = a.Min.y - height - LayoutScale(6.0f);
    py = std::clamp(py, margin, std::max(margin, max_y));
    pos = ImVec2(std::floor(px + 0.5f), std::floor(py + (1.0f - ease) * LayoutScale(8.0f) + 0.5f));
    pivot = ImVec2(0.0f, 0.0f);
  }
  else
  {
    pos.y += (1.0f - ease) * LayoutScale(10.0f);
  }
  ImGui::SetNextWindowSize(ImVec2(width, height));
  ImGui::SetNextWindowPos(pos, ImGuiCond_Always, pivot);
#else
  const bool anchored = false;
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.25f, ease));
  const float width = LayoutScale(600.0f);
  const float title_height =
    g_large_font->FontSize + ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetStyle().WindowPadding.y * 2.0f;
  const float height =
    std::min(LayoutScale(480.0f),
             title_height + LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY + (LAYOUT_MENU_BUTTON_Y_PADDING * 2.0f)) *
                              static_cast<float>(s_choice_dialog_options.size()));
  ImGui::SetNextWindowSize(ImVec2(width, height));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
#endif
  ImGui::OpenPopup(s_choice_dialog_title.c_str());

  bool is_open = !WantsToCloseMenu();
  s32 choice = -1;
  const ImGuiWindowFlags flags =
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
#ifdef __SWITCH__
    | ImGuiWindowFlags_NoTitleBar
#else
    | (anchored ? ImGuiWindowFlags_NoTitleBar : 0)
#endif
    ;

  if (ImGui::BeginPopupModal(s_choice_dialog_title.c_str(), &is_open, flags))
  {
#ifdef __SWITCH__
    if (anchored && ImGui::IsMouseClicked(0))
    {
      const ImVec2 wmin = ImGui::GetWindowPos();
      const ImVec2 wmax = wmin + ImGui::GetWindowSize();
      if (!ImGui::IsMouseHoveringRect(wmin, wmax, false))
        is_open = false;
    }
    if (!anchored)
    {
      const std::string_view hdr = RemoveHash(s_choice_dialog_title);
      if (!hdr.empty())
      {
        ImGui::TextColored(UIPrimaryTextColor, "%.*s", static_cast<int>(hdr.size()), hdr.data());
        const ImVec2 lp = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(lp.x, lp.y + LayoutScale(6.0f)),
                                            ImVec2(lp.x + ImGui::GetContentRegionAvail().x, lp.y + LayoutScale(6.0f)),
                                            ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(1.0f));
        ImGui::Dummy(ImVec2(0, LayoutScale(12.0f)));
      }
    }
#endif
    ImGui::PushStyleColor(ImGuiCol_Text, UIBackgroundTextColor);

    BeginMenuButtons();
    ResetFocusHere();

    if (s_choice_dialog_checkable)
    {
      for (s32 i = 0; i < static_cast<s32>(s_choice_dialog_options.size()); i++)
      {
        auto& option = s_choice_dialog_options[i];

        const std::string title(
          fmt::format("{0} {1}", option.second ? ICON_FA_CHECK_SQUARE : ICON_FA_SQUARE, option.first));
        if (MenuButton(title.c_str(), nullptr, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
        {
          choice = i;
          option.second = !option.second;
        }
      }
    }
    else
    {
      for (s32 i = 0; i < static_cast<s32>(s_choice_dialog_options.size()); i++)
      {
        auto& option = s_choice_dialog_options[i];
        std::string title;
        if (option.second)
          title += ICON_FA_CHECK " ";
        title += option.first;

        if (ActiveButton(title.c_str(), option.second, true, LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY))
        {
          choice = i;
          for (s32 j = 0; j < static_cast<s32>(s_choice_dialog_options.size()); j++)
            s_choice_dialog_options[j].second = (j == i);
        }
      }
    }

    EndMenuButtons();

    ImGui::PopStyleColor(1);

    ImGui::EndPopup();
  }
  else
  {
    is_open = false;
  }

  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(4);
#ifdef __SWITCH__
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(2);
#endif
  ImGui::PopFont();

  if (choice >= 0)
  {
    // A callback can close/replace this dialog. Own both its captures and the
    // selected label until it returns, independently of the dialog globals.
    const auto option = s_choice_dialog_options[choice];
    const auto callback = s_choice_dialog_callback;
    if (callback)
      callback(choice, option.first, option.second);
  }
  else if (!is_open)
  {
    auto callback = std::move(s_choice_dialog_callback);
    CloseChoiceDialog();
    std::string no_string;
    if (callback)
      callback(-1, no_string, false);
  }
  else
  {
    GetChoiceDialogHelpText(s_fullscreen_footer_text);
  }
}

bool ImGuiFullscreen::IsInputDialogOpen()
{
#ifdef __SWITCH__
  return s_input_dialog_open || Host::IsSwitchSoftwareKeyboardOpen();
#else
  return s_input_dialog_open;
#endif
}

void ImGuiFullscreen::OpenInputStringDialog(std::string title, std::string message, std::string caption,
                                            std::string ok_button_text, InputStringDialogCallback callback)
{
#ifdef __SWITCH__
  Host::ShowSwitchSoftwareKeyboard(
    std::move(title), std::move(message), std::move(caption), 256u, true, false,
    [cb = std::move(callback)](bool ok, std::string text) {
      if (ok && cb)
        cb(std::move(text));
    });
  return;
#endif
  s_input_dialog_open = true;
  s_input_dialog_title = std::move(title);
  s_input_dialog_message = std::move(message);
  s_input_dialog_caption = std::move(caption);
  s_input_dialog_ok_text = std::move(ok_button_text);
  s_input_dialog_callback = std::move(callback);
  QueueResetFocus();
}

void ImGuiFullscreen::DrawInputDialog()
{
  if (!s_input_dialog_open)
    return;

  ImGui::SetNextWindowSize(LayoutScale(700.0f, 0.0f));
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::OpenPopup(s_input_dialog_title.c_str());

  ImGui::PushFont(g_large_font);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBg, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBgActive, UIPrimaryColor);

  bool is_open = true;
  if (ImGui::BeginPopupModal(s_input_dialog_title.c_str(), &is_open,
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoMove))
  {
    ResetFocusHere();
    ImGui::TextWrapped("%s", s_input_dialog_message.c_str());

    BeginMenuButtons();

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));

    if (!s_input_dialog_caption.empty())
    {
      const float prev = ImGui::GetCursorPosX();
      ImGui::TextUnformatted(s_input_dialog_caption.c_str());
      ImGui::SetNextItemWidth(ImGui::GetCursorPosX() - prev);
    }
    else
    {
      ImGui::SetNextItemWidth(ImGui::GetCurrentWindow()->WorkRect.GetWidth());
    }
    ImGui::InputText("##input", &s_input_dialog_text);

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(10.0f));

    const bool ok_enabled = !s_input_dialog_text.empty();

    if (ActiveButton(s_input_dialog_ok_text.c_str(), false, ok_enabled) && ok_enabled)
    {
      // have to move out in case they open another dialog in the callback
      InputStringDialogCallback cb(std::move(s_input_dialog_callback));
      std::string text(std::move(s_input_dialog_text));
      CloseInputDialog();
      ImGui::CloseCurrentPopup();
      cb(std::move(text));
    }

    if (ActiveButton(ICON_FA_TIMES " Cancel", false))
    {
      CloseInputDialog();

      ImGui::CloseCurrentPopup();
    }

    EndMenuButtons();

    ImGui::EndPopup();
  }
  if (!is_open)
    CloseInputDialog();
  else
    GetInputDialogHelpText(s_fullscreen_footer_text);

  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(3);
  ImGui::PopFont();
}

void ImGuiFullscreen::CloseInputDialog()
{
  if (!s_input_dialog_open)
    return;

  s_input_dialog_open = false;
  s_input_dialog_title = {};
  s_input_dialog_message = {};
  s_input_dialog_caption = {};
  s_input_dialog_ok_text = {};
  s_input_dialog_text = {};
  s_input_dialog_callback = {};
}

bool ImGuiFullscreen::IsMessageBoxDialogOpen()
{
  return s_message_dialog_open;
}

void ImGuiFullscreen::OpenConfirmMessageDialog(std::string title, std::string message,
                                               ConfirmMessageDialogCallback callback, std::string yes_button_text,
                                               std::string no_button_text)
{
  CloseMessageDialog();

  s_message_dialog_open = true;
  s_message_dialog_open_t = 0.0f;
  s_message_dialog_title = std::move(title);
  s_message_dialog_message = std::move(message);
  s_message_dialog_callback = std::move(callback);
  s_message_dialog_buttons[0] = std::move(yes_button_text);
  s_message_dialog_buttons[1] = std::move(no_button_text);
  QueueResetFocus();
}

void ImGuiFullscreen::OpenInfoMessageDialog(std::string title, std::string message, InfoMessageDialogCallback callback,
                                            std::string button_text)
{
  CloseMessageDialog();

  s_message_dialog_open = true;
  s_message_dialog_open_t = 0.0f;
  s_message_dialog_title = std::move(title);
  s_message_dialog_message = std::move(message);
  s_message_dialog_callback = std::move(callback);
  s_message_dialog_buttons[0] = std::move(button_text);
  QueueResetFocus();
}

void ImGuiFullscreen::OpenMessageDialog(std::string title, std::string message, MessageDialogCallback callback,
                                        std::string first_button_text, std::string second_button_text,
                                        std::string third_button_text)
{
  CloseMessageDialog();

  s_message_dialog_open = true;
  s_message_dialog_open_t = 0.0f;
  s_message_dialog_title = std::move(title);
  s_message_dialog_message = std::move(message);
  s_message_dialog_callback = std::move(callback);
  s_message_dialog_buttons[0] = std::move(first_button_text);
  s_message_dialog_buttons[1] = std::move(second_button_text);
  s_message_dialog_buttons[2] = std::move(third_button_text);
  QueueResetFocus();
}

void ImGuiFullscreen::OpenScrollableMessageDialog(std::string title, std::string message,
                                                 MessageDialogCallback callback, std::string first_button_text,
                                                 std::string second_button_text, std::string third_button_text)
{
  OpenMessageDialog(std::move(title), std::move(message), std::move(callback), std::move(first_button_text),
                    std::move(second_button_text), std::move(third_button_text));
  s_message_dialog_scrollable = true;
}

void ImGuiFullscreen::CloseMessageDialog()
{
  if (!s_message_dialog_open)
    return;

  s_message_dialog_open = false;
  s_message_dialog_scrollable = false;
  s_message_dialog_title = {};
  s_message_dialog_message = {};
  s_message_dialog_buttons = {};
  s_message_dialog_callback = {};
  QueueResetFocus();
}

void ImGuiFullscreen::DrawMessageDialog()
{
  if (!s_message_dialog_open)
    return;

#ifdef __SWITCH__
  s_message_dialog_open_t = s_reduce_animations ? 1.0f : std::min(1.0f, s_message_dialog_open_t + ImGui::GetIO().DeltaTime * 9.5f);
  const float md_ease = 1.0f - (1.0f - s_message_dialog_open_t) * (1.0f - s_message_dialog_open_t) * (1.0f - s_message_dialog_open_t);
#endif
  const char* win_id = s_message_dialog_title.empty() ? "##messagedialog" : s_message_dialog_title.c_str();

  if (s_message_dialog_scrollable)
    ImGui::SetNextWindowSize(ImVec2(std::min(LayoutScale(900.0f), ImGui::GetIO().DisplaySize.x - LayoutScale(60.0f)),
                                   std::min(LayoutScale(600.0f), ImGui::GetIO().DisplaySize.y - LayoutScale(100.0f))));
  else
    ImGui::SetNextWindowSize(LayoutScale(700.0f, 0.0f));
#ifdef __SWITCH__
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f + ImVec2(0.0f, (1.0f - md_ease) * LayoutScale(10.0f)),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
#else
  ImGui::SetNextWindowPos((ImGui::GetIO().DisplaySize - LayoutScale(0.0f, LAYOUT_FOOTER_HEIGHT)) * 0.5f,
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
#endif
  ImGui::OpenPopup(win_id);

  ImGui::PushFont(g_large_font);
#ifdef __SWITCH__
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(24.0f, 20.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(16.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.2f));
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.25f, md_ease));
#else
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(20.0f, 20.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(10.0f));
#endif
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      LayoutScale(LAYOUT_MENU_BUTTON_X_PADDING, LAYOUT_MENU_BUTTON_Y_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, UIPrimaryTextColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBg, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_TitleBgActive, UIPrimaryColor);
#ifdef __SWITCH__
  ImGui::PushStyleColor(ImGuiCol_PopupBg, UIPopupBackgroundColor);
  ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, s_light_theme ? ImVec4(0.08f, 0.12f, 0.20f, 0.34f * md_ease)
                                                                 : ImVec4(0.03f, 0.05f, 0.10f, 0.58f * md_ease));
#endif

#ifdef __SWITCH__
  bool is_open = !WantsToCloseMenu();
#else
  bool is_open = !s_message_dialog_scrollable || !WantsToCloseMenu();
#endif
  const u32 flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
#ifdef __SWITCH__
                    | ImGuiWindowFlags_NoTitleBar
#else
                    | (s_message_dialog_title.empty() ? ImGuiWindowFlags_NoTitleBar : 0)
#endif
    ;
  std::optional<s32> result;

  if (ImGui::BeginPopupModal(win_id, &is_open, flags))
  {
#ifdef __SWITCH__
    {
      const std::string_view hdr = RemoveHash(s_message_dialog_title);
      if (!hdr.empty())
      {
        ImGui::TextColored(UIPrimaryTextColor, "%.*s", static_cast<int>(hdr.size()), hdr.data());
        const ImVec2 lp = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(lp.x, lp.y + LayoutScale(6.0f)),
                                            ImVec2(lp.x + ImGui::GetContentRegionAvail().x, lp.y + LayoutScale(6.0f)),
                                            ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(1.0f));
        ImGui::Dummy(ImVec2(0, LayoutScale(12.0f)));
      }
    }
#endif
    BeginMenuButtons();

    if (s_message_dialog_scrollable)
    {
      ImGui::PushFont(g_medium_font);
      ImGui::TextUnformatted("L/R or Page Up/Down: scroll. Back: close.");
      const size_t buttons = std::count_if(s_message_dialog_buttons.begin(), s_message_dialog_buttons.end(),
                                           [](const std::string& text) { return !text.empty(); });
      const float actions_height = static_cast<float>(buttons) *
        (LayoutScale(LAYOUT_MENU_BUTTON_HEIGHT_NO_SUMMARY) + ImGui::GetStyle().FramePadding.y * 2.0f +
         ImGui::GetStyle().ItemSpacing.y) + LayoutScale(30.0f);
      ImGui::BeginChild("report_text", ImVec2(0, -actions_height),
                        ImGuiChildFlags_Border, ImGuiWindowFlags_AlwaysVerticalScrollbar);
      const float page = ImGui::GetWindowHeight() * 0.8f;
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1) || ImGui::IsKeyPressed(ImGuiKey_PageUp))
        ImGui::SetScrollY(std::max(0.0f, ImGui::GetScrollY() - page));
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1) || ImGui::IsKeyPressed(ImGuiKey_PageDown))
        ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), ImGui::GetScrollY() + page));
      ImGui::TextWrapped("%s", s_message_dialog_message.c_str());
      ImGui::EndChild();
      ImGui::PopFont();
    }
    else
    {
#ifdef __SWITCH__
      ImGui::PushFont(g_medium_font);
      ImGui::PushStyleColor(ImGuiCol_Text, UIDisabledColor);
      ImGui::TextWrapped("%s", s_message_dialog_message.c_str());
      ImGui::PopStyleColor();
      ImGui::PopFont();
#else
      ImGui::TextWrapped("%s", s_message_dialog_message.c_str());
#endif
    }
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(20.0f));
    ResetFocusHere();

    for (s32 button_index = 0; button_index < static_cast<s32>(s_message_dialog_buttons.size()); button_index++)
    {
      if (!s_message_dialog_buttons[button_index].empty() &&
          ActiveButton(s_message_dialog_buttons[button_index].c_str(), false))
      {
        result = button_index;
        ImGui::CloseCurrentPopup();
      }
    }

    EndMenuButtons();

    ImGui::EndPopup();
  }

  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(4);
#ifdef __SWITCH__
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(2);
#endif
  ImGui::PopFont();

  if (!is_open || result.has_value())
  {
    // have to move out in case they open another dialog in the callback
    auto cb = (std::move(s_message_dialog_callback));
    CloseMessageDialog();

    if (std::holds_alternative<InfoMessageDialogCallback>(cb))
    {
      const InfoMessageDialogCallback& func = std::get<InfoMessageDialogCallback>(cb);
      if (func)
        func();
    }
    else if (std::holds_alternative<ConfirmMessageDialogCallback>(cb))
    {
      const ConfirmMessageDialogCallback& func = std::get<ConfirmMessageDialogCallback>(cb);
      if (func)
        func(result.value_or(1) == 0);
    }
    else if (std::holds_alternative<MessageDialogCallback>(cb))
    {
      const MessageDialogCallback& func = std::get<MessageDialogCallback>(cb);
      if (func)
        func(result.value_or(-1));
    }
  }
  else
  {
    GetChoiceDialogHelpText(s_fullscreen_footer_text);
  }
}

static float s_notification_vertical_position = 0.15f;
static float s_notification_vertical_direction = 1.0f;

float ImGuiFullscreen::GetNotificationVerticalPosition()
{
  return s_notification_vertical_position;
}

float ImGuiFullscreen::GetNotificationVerticalDirection()
{
  return s_notification_vertical_direction;
}

void ImGuiFullscreen::SetNotificationVerticalPosition(float position, float direction)
{
  s_notification_vertical_position = position;
  s_notification_vertical_direction = direction;
}

ImGuiID ImGuiFullscreen::GetBackgroundProgressID(const char* str_id)
{
  return ImHashStr(str_id);
}

void ImGuiFullscreen::OpenBackgroundProgressDialog(const char* str_id, std::string message, s32 min, s32 max, s32 value)
{
  const ImGuiID id = GetBackgroundProgressID(str_id);

  std::unique_lock<std::mutex> lock(s_background_progress_lock);

#ifdef _DEBUG
  for (const BackgroundProgressDialogData& data : s_background_progress_dialogs)
  {
    DebugAssert(data.id != id);
  }
#endif

  BackgroundProgressDialogData data;
  data.id = id;
  data.message = std::move(message);
  data.min = min;
  data.max = max;
  data.value = value;
  s_background_progress_dialogs.push_back(std::move(data));
}

void ImGuiFullscreen::UpdateBackgroundProgressDialog(const char* str_id, std::string message, s32 min, s32 max,
                                                     s32 value)
{
  const ImGuiID id = GetBackgroundProgressID(str_id);

  std::unique_lock<std::mutex> lock(s_background_progress_lock);

  for (BackgroundProgressDialogData& data : s_background_progress_dialogs)
  {
    if (data.id == id)
    {
      data.message = std::move(message);
      data.min = min;
      data.max = max;
      data.value = value;
      return;
    }
  }

  Panic("Updating unknown progress entry.");
}

void ImGuiFullscreen::CloseBackgroundProgressDialog(const char* str_id)
{
  const ImGuiID id = GetBackgroundProgressID(str_id);

  std::unique_lock<std::mutex> lock(s_background_progress_lock);

  for (auto it = s_background_progress_dialogs.begin(); it != s_background_progress_dialogs.end(); ++it)
  {
    if (it->id == id)
    {
      s_background_progress_dialogs.erase(it);
      return;
    }
  }

  Panic("Closing unknown progress entry.");
}

void ImGuiFullscreen::DrawBackgroundProgressDialogs(ImVec2& position, float spacing)
{
  if (s_suppress_background_progress)
    return;
  std::unique_lock<std::mutex> lock(s_background_progress_lock);
  if (s_background_progress_dialogs.empty())
    return;

  const float window_width = LayoutScale(500.0f);
  const float window_height = LayoutScale(75.0f);

  ImGui::PushStyleColor(ImGuiCol_WindowBg, UIPrimaryDarkColor);
  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, UISecondaryStrongColor);
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, LayoutScale(4.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, LayoutScale(1.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, LayoutScale(10.0f, 10.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, LayoutScale(10.0f, 10.0f));
  ImGui::PushFont(g_medium_font);

  ImDrawList* dl = ImGui::GetForegroundDrawList();

  for (const BackgroundProgressDialogData& data : s_background_progress_dialogs)
  {
    const float window_pos_x = position.x;
    const float window_pos_y = position.y - ((s_notification_vertical_direction < 0.0f) ? window_height : 0.0f);

#ifdef __SWITCH__
    const ImVec2 ca(window_pos_x, window_pos_y);
    const ImVec2 cb(window_pos_x + window_width, window_pos_y + window_height);
    dl->AddRectFilled(ca, cb, ImGui::GetColorU32(UIPopupBackgroundColor), LayoutScale(14.0f));
    dl->AddRect(ca, cb, ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(14.0f), 0, LayoutScale(1.2f));

    const float pad = LayoutScale(16.0f);
    dl->AddText(g_medium_font, LayoutScale(15.5f), ImVec2(ca.x + pad, ca.y + LayoutScale(13.0f)),
                ImGui::GetColorU32(UIPrimaryTextColor), data.message.c_str(), nullptr, 0.0f);
    const ImVec2 ba(ca.x + pad, cb.y - LayoutScale(24.0f));
    const ImVec2 bb(cb.x - pad, cb.y - LayoutScale(14.0f));
    dl->AddRectFilled(ba, bb, ImGui::GetColorU32(UIPrimaryDarkColor), LayoutScale(5.0f));
    if (data.min != data.max)
    {
      const float fraction = std::clamp(static_cast<float>(data.value - data.min) /
                                          static_cast<float>(data.max - data.min),
                                        0.0f, 1.0f);
      if (fraction > 0.0f)
        dl->AddRectFilled(ba, ImVec2(ba.x + fraction * (bb.x - ba.x), bb.y),
                          ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(5.0f));
      const auto text = TinyString::from_format("{}%", static_cast<int>(std::round(fraction * 100.0f)));
      const ImVec2 text_size = g_medium_font->CalcTextSizeA(LayoutScale(14.0f), FLT_MAX, 0.0f, text.c_str(), text.end_ptr());
      dl->AddText(g_medium_font, LayoutScale(14.0f), ImVec2(bb.x - text_size.x, ca.y + LayoutScale(14.0f)),
                  ImGui::GetColorU32(UIDisabledColor), text.c_str(), text.end_ptr());
    }
    else
    {
      const float track_w = bb.x - ba.x;
      const float seg_w = track_w * 0.25f;
      const float frac = static_cast<float>(std::fmod(ImGui::GetTime() * 0.9, 1.0));
      const float sx = ba.x + (track_w - seg_w) * (0.5f - 0.5f * std::cos(frac * 6.2831853f));
      dl->AddRectFilled(ImVec2(sx, ba.y), ImVec2(sx + seg_w, bb.y),
                        ImGui::GetColorU32(UISecondaryStrongColor), LayoutScale(5.0f));
    }
#else
    dl->AddRectFilled(ImVec2(window_pos_x, window_pos_y),
                      ImVec2(window_pos_x + window_width, window_pos_y + window_height),
                      ImGui::GetColorU32(UIPopupBackgroundColor), LayoutScale(10.0f));

    ImVec2 pos(window_pos_x + LayoutScale(10.0f), window_pos_y + LayoutScale(10.0f));
    dl->AddText(g_medium_font, g_medium_font->FontSize, pos, ImGui::GetColorU32(UIPrimaryTextColor), data.message.c_str(),
                nullptr, 0.0f);
    pos.y += g_medium_font->FontSize + LayoutScale(10.0f);

    const ImVec2 box_end(pos.x + window_width - LayoutScale(10.0f * 2.0f), pos.y + LayoutScale(25.0f));
    dl->AddRectFilled(pos, box_end, ImGui::GetColorU32(UIPrimaryDarkColor));

    if (data.min != data.max)
    {
      const float fraction = static_cast<float>(data.value - data.min) / static_cast<float>(data.max - data.min);
      dl->AddRectFilled(pos, ImVec2(pos.x + fraction * (box_end.x - pos.x), box_end.y),
                        ImGui::GetColorU32(UISecondaryColor));

      const auto text = TinyString::from_format("{}%", static_cast<int>(std::round(fraction * 100.0f)));
      const ImVec2 text_size(ImGui::CalcTextSize(text));
      const ImVec2 text_pos(pos.x + ((box_end.x - pos.x) / 2.0f) - (text_size.x / 2.0f),
                            pos.y + ((box_end.y - pos.y) / 2.0f) - (text_size.y / 2.0f));
      dl->AddText(g_medium_font, g_medium_font->FontSize, text_pos, ImGui::GetColorU32(UIPrimaryTextColor),
                  text.c_str(), text.end_ptr());
    }
    else
    {
      // indeterminate, so draw a scrolling bar
      const float bar_width = LayoutScale(30.0f);
      const float fraction = static_cast<float>(std::fmod(ImGui::GetTime(), 2.0) * 0.5);
      const ImVec2 bar_start(pos.x + ImLerp(0.0f, box_end.x, fraction) - bar_width, pos.y);
      const ImVec2 bar_end(std::min(bar_start.x + bar_width, box_end.x), pos.y + LayoutScale(25.0f));
      dl->AddRectFilled(ImClamp(bar_start, pos, box_end), ImClamp(bar_end, pos, box_end),
                        ImGui::GetColorU32(UISecondaryColor));
    }
#endif

    position.y += s_notification_vertical_direction * (window_height + spacing);
  }

  ImGui::PopFont();
  ImGui::PopStyleVar(4);
  ImGui::PopStyleColor(2);
}

//////////////////////////////////////////////////////////////////////////
// Notifications
//////////////////////////////////////////////////////////////////////////

void ImGuiFullscreen::AddNotification(std::string key, float duration, std::string title, std::string text,
                                      std::string image_path)
{
  const Common::Timer::Value current_time = Common::Timer::GetCurrentValue();

  if (!key.empty())
  {
    for (auto it = s_notifications.begin(); it != s_notifications.end(); ++it)
    {
      if (it->key == key)
      {
        it->duration = duration;
        it->title = std::move(title);
        it->text = std::move(text);
        it->badge_path = std::move(image_path);

        // Don't fade it in again
        const float time_passed =
          static_cast<float>(Common::Timer::ConvertValueToSeconds(current_time - it->start_time));
        it->start_time =
          current_time - Common::Timer::ConvertSecondsToValue(std::min(time_passed, NOTIFICATION_FADE_IN_TIME));
        return;
      }
    }
  }

  Notification notif;
  notif.key = std::move(key);
  notif.duration = duration;
  notif.title = std::move(title);
  notif.text = std::move(text);
  notif.badge_path = std::move(image_path);
  notif.start_time = current_time;
  notif.move_time = current_time;
  notif.target_y = -1.0f;
  notif.last_y = -1.0f;
  s_notifications.push_back(std::move(notif));
}

void ImGuiFullscreen::ClearNotifications()
{
  s_notifications.clear();
}

void ImGuiFullscreen::DrawNotifications(ImVec2& position, float spacing)
{
  if (s_notifications.empty())
    return;

  static constexpr float MOVE_DURATION = 0.5f;
  const Common::Timer::Value current_time = Common::Timer::GetCurrentValue();

  const float horizontal_padding = ImGuiFullscreen::LayoutScale(20.0f);
  const float vertical_padding = ImGuiFullscreen::LayoutScale(10.0f);
  const float horizontal_spacing = ImGuiFullscreen::LayoutScale(10.0f);
  const float vertical_spacing = ImGuiFullscreen::LayoutScale(4.0f);
  const float badge_size = ImGuiFullscreen::LayoutScale(48.0f);
  const float min_width = ImGuiFullscreen::LayoutScale(200.0f);
  const float max_width = ImGuiFullscreen::LayoutScale(800.0f);
  const float max_text_width = max_width - badge_size - (horizontal_padding * 2.0f) - horizontal_spacing;
  const float min_height = (vertical_padding * 2.0f) + badge_size;
  const float shadow_size = ImGuiFullscreen::LayoutScale(4.0f);
  const float rounding = ImGuiFullscreen::LayoutScale(4.0f);

  ImFont* const title_font = ImGuiFullscreen::g_large_font;
  ImFont* const text_font = ImGuiFullscreen::g_medium_font;

  const u32 toast_background_color = ImGui::GetColorU32(UIPopupBackgroundColor);
  const u32 toast_border_color = ImGui::GetColorU32(UIPrimaryLineColor);
  const u32 toast_title_color = ImGui::GetColorU32(UIPrimaryTextColor);
  const u32 toast_text_color = ImGui::GetColorU32(UISecondaryTextColor);

  for (u32 index = 0; index < static_cast<u32>(s_notifications.size());)
  {
    Notification& notif = s_notifications[index];
    const float time_passed = static_cast<float>(Common::Timer::ConvertValueToSeconds(current_time - notif.start_time));
    if (time_passed >= notif.duration)
    {
      s_notifications.erase(s_notifications.begin() + index);
      continue;
    }

    const ImVec2 title_size(text_font->CalcTextSizeA(title_font->FontSize, max_text_width, max_text_width,
                                                     notif.title.c_str(), notif.title.c_str() + notif.title.size()));

    const ImVec2 text_size(text_font->CalcTextSizeA(text_font->FontSize, max_text_width, max_text_width,
                                                    notif.text.c_str(), notif.text.c_str() + notif.text.size()));

    const float box_width = std::max(
      (horizontal_padding * 2.0f) + badge_size + horizontal_spacing + std::max(title_size.x, text_size.x), min_width);
    const float box_height =
      std::max((vertical_padding * 2.0f) + title_size.y + vertical_spacing + text_size.y, min_height);

    u8 opacity;
    if (time_passed < NOTIFICATION_FADE_IN_TIME)
      opacity = static_cast<u8>((time_passed / NOTIFICATION_FADE_IN_TIME) * 255.0f);
    else if (time_passed > (notif.duration - NOTIFICATION_FADE_OUT_TIME))
      opacity = static_cast<u8>(std::min((notif.duration - time_passed) / NOTIFICATION_FADE_OUT_TIME, 1.0f) * 255.0f);
    else
      opacity = 255;

    const float expected_y = position.y - ((s_notification_vertical_direction < 0.0f) ? box_height : 0.0f);
    float actual_y = notif.last_y;
    if (notif.target_y != expected_y)
    {
      notif.move_time = current_time;
      notif.target_y = expected_y;
      notif.last_y = (notif.last_y < 0.0f) ? expected_y : notif.last_y;
      actual_y = notif.last_y;
    }
    else if (actual_y != expected_y)
    {
      const float time_since_move =
        static_cast<float>(Common::Timer::ConvertValueToSeconds(current_time - notif.move_time));
      if (time_since_move >= MOVE_DURATION)
      {
        notif.move_time = current_time;
        notif.last_y = notif.target_y;
        actual_y = notif.last_y;
      }
      else
      {
        const float frac = Easing::OutExpo(time_since_move / MOVE_DURATION);
        actual_y = notif.last_y - ((notif.last_y - notif.target_y) * frac);
      }
    }

    const bool is_trophy = notif.key.starts_with("achievement_unlock_") || notif.key == "achievement_mastery" ||
                           notif.title.find(ICON_FA_TROPHY) != std::string::npos;
    float slide_offset_x = 0.0f;
    if (is_trophy && !s_reduce_animations)
    {
      if (time_passed < NOTIFICATION_FADE_IN_TIME)
        slide_offset_x = (1.0f - Easing::OutExpo(time_passed / NOTIFICATION_FADE_IN_TIME)) * LayoutScale(64.0f);
      else if (time_passed > (notif.duration - NOTIFICATION_FADE_OUT_TIME))
        slide_offset_x = (1.0f - std::min((notif.duration - time_passed) / NOTIFICATION_FADE_OUT_TIME, 1.0f)) * LayoutScale(36.0f);
    }

    const ImVec2 box_min(position.x + slide_offset_x, actual_y);
    const ImVec2 box_max(box_min.x + box_width, box_min.y + box_height);
    const float card_rounding = is_trophy ? LayoutScale(12.0f) : rounding;
    const u32 background_color = (toast_background_color & ~IM_COL32_A_MASK) | (opacity << IM_COL32_A_SHIFT);
    u32 border_color = (toast_border_color & ~IM_COL32_A_MASK) | (opacity << IM_COL32_A_SHIFT);

    u32 tier_accent = IM_COL32(106, 174, 255, opacity);
    if (is_trophy)
    {
      if (notif.title.find("Platinum") != std::string::npos)
        tier_accent = IM_COL32(137, 196, 255, opacity);
      else if (notif.title.find("Gold") != std::string::npos)
        tier_accent = IM_COL32(242, 201, 76, opacity);
      else if (notif.title.find("Silver") != std::string::npos)
        tier_accent = IM_COL32(203, 213, 225, opacity);
      else if (notif.title.find("Bronze") != std::string::npos)
        tier_accent = IM_COL32(217, 138, 84, opacity);
      border_color = (tier_accent & ~IM_COL32_A_MASK) | (((opacity * 175u) / 255u) << IM_COL32_A_SHIFT);
    }

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(ImVec2(box_min.x + shadow_size, box_min.y + shadow_size),
                      ImVec2(box_max.x + shadow_size, box_max.y + shadow_size),
                      IM_COL32(10, 14, 24, (190 * opacity) / 255u), card_rounding, ImDrawFlags_RoundCornersAll);
    dl->AddRectFilled(box_min, box_max, background_color, card_rounding, ImDrawFlags_RoundCornersAll);
    if (is_trophy)
    {
      // Metallic PlayStation-style tier accent bar on the left edge
      const float bar_w = LayoutScale(6.0f);
      dl->AddRectFilled(box_min, ImVec2(box_min.x + bar_w, box_max.y), tier_accent, card_rounding,
                        ImDrawFlags_RoundCornersLeft);
    }
    dl->AddRect(box_min, box_max, border_color, card_rounding, ImDrawFlags_RoundCornersAll,
                ImGuiFullscreen::LayoutScale(is_trophy ? 1.6f : 1.0f));

    const ImVec2 badge_min(box_min.x + horizontal_padding, box_min.y + vertical_padding);
    const ImVec2 badge_max(badge_min.x + badge_size, badge_min.y + badge_size);
    if (is_trophy)
    {
      const float pad = LayoutScale(2.0f);
      dl->AddRectFilled(ImVec2(badge_min.x - pad, badge_min.y - pad),
                        ImVec2(badge_max.x + pad, badge_max.y + pad),
                        IM_COL32(8, 12, 20, (128 * opacity) / 255u), LayoutScale(9.0f));
      dl->AddRect(ImVec2(badge_min.x - pad, badge_min.y - pad),
                  ImVec2(badge_max.x + pad, badge_max.y + pad),
                  (tier_accent & ~IM_COL32_A_MASK) | (((opacity * 195u) / 255u) << IM_COL32_A_SHIFT),
                  LayoutScale(9.0f), 0, LayoutScale(1.2f));
    }
    if (!notif.badge_path.empty())
    {
      GPUTexture* tex = GetCachedTexture(notif.badge_path.c_str());
      if (tex)
      {
        dl->AddImage(tex, badge_min, badge_max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                     IM_COL32(255, 255, 255, opacity));
      }
    }
    else if (is_trophy)
    {
#ifdef __SWITCH__
      const char* trophy_rel = "nx/trophies/trophy_bronze.png";
      if (notif.title.find("Platinum") != std::string::npos || notif.key == "achievement_mastery")
        trophy_rel = "nx/trophies/trophy_platinum.png";
      else if (notif.title.find("Gold") != std::string::npos)
        trophy_rel = "nx/trophies/trophy_gold.png";
      else if (notif.title.find("Silver") != std::string::npos)
        trophy_rel = "nx/trophies/trophy_silver.png";
      if (GPUTexture* ttex = GetCachedTexture(trophy_rel))
        dl->AddImage(ttex, badge_min, badge_max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                     IM_COL32(255, 255, 255, opacity));
#endif
    }

    const ImVec2 title_min(badge_max.x + horizontal_spacing, box_min.y + vertical_padding);
    const ImVec2 title_max(title_min.x + title_size.x, title_min.y + title_size.y);
    const u32 title_col = (toast_title_color & ~IM_COL32_A_MASK) | (opacity << IM_COL32_A_SHIFT);
    dl->AddText(title_font, title_font->FontSize, title_min, title_col, notif.title.c_str(),
                notif.title.c_str() + notif.title.size(), max_text_width);

    const ImVec2 text_min(badge_max.x + horizontal_spacing, title_max.y + vertical_spacing);
    const ImVec2 text_max(text_min.x + text_size.x, text_min.y + text_size.y);
    const u32 text_col = (toast_text_color & ~IM_COL32_A_MASK) | (opacity << IM_COL32_A_SHIFT);
    dl->AddText(text_font, text_font->FontSize, text_min, text_col, notif.text.c_str(),
                notif.text.c_str() + notif.text.size(), max_text_width);

    position.y += s_notification_vertical_direction * (box_height + shadow_size + spacing);
    index++;
  }
}

void ImGuiFullscreen::ShowToast(std::string title, std::string message, float duration)
{
  s_toast_title = std::move(title);
  s_toast_message = std::move(message);
  s_toast_start_time = Common::Timer::GetCurrentValue();
  s_toast_duration = duration;
}

void ImGuiFullscreen::ClearToast()
{
  s_toast_message = {};
  s_toast_title = {};
  s_toast_start_time = 0;
  s_toast_duration = 0.0f;
}

void ImGuiFullscreen::DrawToast()
{
  if (s_toast_title.empty() && s_toast_message.empty())
    return;

  const float elapsed =
    static_cast<float>(Common::Timer::ConvertValueToSeconds(Common::Timer::GetCurrentValue() - s_toast_start_time));
  if (elapsed >= s_toast_duration)
  {
    ClearToast();
    return;
  }

  // fade out the last second
  const float alpha = std::min(std::min(elapsed * 4.0f, s_toast_duration - elapsed), 1.0f);

  const float max_width = LayoutScale(600.0f);

  ImFont* title_font = g_large_font;
  ImFont* message_font = g_medium_font;
  const float padding = LayoutScale(20.0f);
  const float total_padding = padding * 2.0f;
  const float margin = LayoutScale(20.0f + (s_fullscreen_footer_text.empty() ? 0.0f : LAYOUT_FOOTER_HEIGHT));
  const float spacing = s_toast_title.empty() ? 0.0f : LayoutScale(10.0f);
  const ImVec2 display_size(ImGui::GetIO().DisplaySize);
  const ImVec2 title_size(s_toast_title.empty() ?
                            ImVec2(0.0f, 0.0f) :
                            title_font->CalcTextSizeA(title_font->FontSize, FLT_MAX, max_width, s_toast_title.c_str(),
                                                      s_toast_title.c_str() + s_toast_title.length()));
  const ImVec2 message_size(s_toast_message.empty() ?
                              ImVec2(0.0f, 0.0f) :
                              message_font->CalcTextSizeA(message_font->FontSize, FLT_MAX, max_width,
                                                          s_toast_message.c_str(),
                                                          s_toast_message.c_str() + s_toast_message.length()));
  const ImVec2 comb_size(std::max(title_size.x, message_size.x), title_size.y + spacing + message_size.y);

  const ImVec2 box_size(comb_size.x + total_padding, comb_size.y + total_padding);
  const ImVec2 box_pos((display_size.x - box_size.x) * 0.5f, (display_size.y - margin - box_size.y));

  ImDrawList* dl = ImGui::GetForegroundDrawList();
  dl->AddRectFilled(box_pos, box_pos + box_size, ImGui::GetColorU32(ModAlpha(UIPrimaryColor, alpha)), padding);
  if (!s_toast_title.empty())
  {
    const float offset = (comb_size.x - title_size.x) * 0.5f;
    dl->AddText(title_font, title_font->FontSize, box_pos + ImVec2(offset + padding, padding),
                ImGui::GetColorU32(ModAlpha(UIPrimaryTextColor, alpha)), s_toast_title.c_str(),
                s_toast_title.c_str() + s_toast_title.length(), max_width);
  }
  if (!s_toast_message.empty())
  {
    const float offset = (comb_size.x - message_size.x) * 0.5f;
    dl->AddText(message_font, message_font->FontSize,
                box_pos + ImVec2(offset + padding, padding + spacing + title_size.y),
                ImGui::GetColorU32(ModAlpha(UIPrimaryTextColor, alpha)), s_toast_message.c_str(),
                s_toast_message.c_str() + s_toast_message.length(), max_width);
  }
}

void ImGuiFullscreen::SetTheme(bool light, bool anniversary)
{
  s_light_theme = light;
  s_anniversary_theme = anniversary;
#ifdef __SWITCH__
  // Completely redesigned surface palettes:
  //   Dark:        Obsidian OLED (#0A0D14 bg, #141A26 surface, #3B82F6 accent)
  //   Light:       Nordic Mist Light Grey (#D8DDE5 bg, #E8ECF1 surface, NO pure white)
  //   Anniversary: 1994 Heritage Grey (#C9CAC4 bg, #DCDDD7 surface, #165AC8 accent)
  if (!light)
  {
    UIBackgroundColor = HEX_TO_IMVEC4(0x0a0d14, 0xff);
    UIBackgroundTextColor = HEX_TO_IMVEC4(0xf3f6fc, 0xff);
    UIBackgroundLineColor = HEX_TO_IMVEC4(0x232d42, 0xff);
    UIBackgroundHighlightColor = HEX_TO_IMVEC4(0x2563eb, 0xff);
    UIPopupBackgroundColor = HEX_TO_IMVEC4(0x121824, 0xf6);
    UIPrimaryColor = HEX_TO_IMVEC4(0x141a26, 0xec);
    UIPrimaryLightColor = HEX_TO_IMVEC4(0x1d2536, 0xff);
    UIPrimaryDarkColor = HEX_TO_IMVEC4(0x0e131d, 0xff);
    UIPrimaryTextColor = HEX_TO_IMVEC4(0xf3f6fc, 0xff);
    UIDisabledColor = HEX_TO_IMVEC4(0x8e9bb5, 0xff);
    UITextHighlightColor = HEX_TO_IMVEC4(0x60a5fa, 0xff);
    UIPrimaryLineColor = HEX_TO_IMVEC4(0x2a354d, 0xff);
    UISecondaryColor = HEX_TO_IMVEC4(0x192131, 0xff);
    UISecondaryStrongColor = HEX_TO_IMVEC4(0x3b82f6, 0xff);
    UISecondaryWeakColor = HEX_TO_IMVEC4(0x17294a, 0xff);
    UISecondaryTextColor = HEX_TO_IMVEC4(0xf3f6fc, 0xff);
  }
  else if (!anniversary)
  {
    UIBackgroundColor = HEX_TO_IMVEC4(0xd8dde5, 0xff);
    UIBackgroundTextColor = HEX_TO_IMVEC4(0x161c26, 0xff);
    UIBackgroundLineColor = HEX_TO_IMVEC4(0xb5bfce, 0xff);
    UIBackgroundHighlightColor = HEX_TO_IMVEC4(0x9bc0f7, 0xff);
    UIPopupBackgroundColor = HEX_TO_IMVEC4(0xeceff4, 0xf8);
    UIPrimaryColor = HEX_TO_IMVEC4(0xe8ecf1, 0xf0);
    UIPrimaryLightColor = HEX_TO_IMVEC4(0xc5daf8, 0xff);
    UIPrimaryDarkColor = HEX_TO_IMVEC4(0xccd3de, 0xff);
    UIPrimaryTextColor = HEX_TO_IMVEC4(0x161c26, 0xff);
    UIDisabledColor = HEX_TO_IMVEC4(0x586578, 0xff);
    UITextHighlightColor = HEX_TO_IMVEC4(0x1e64da, 0xff);
    UIPrimaryLineColor = HEX_TO_IMVEC4(0xb5bfce, 0xff);
    UISecondaryColor = HEX_TO_IMVEC4(0xf2f4f8, 0xff);
    UISecondaryStrongColor = HEX_TO_IMVEC4(0x1e64da, 0xff);
    UISecondaryWeakColor = HEX_TO_IMVEC4(0xc9dcf8, 0xff);
    UISecondaryTextColor = HEX_TO_IMVEC4(0x161c26, 0xff);
  }
  else
  {
    UIBackgroundColor = HEX_TO_IMVEC4(0xc9cac4, 0xff);
    UIBackgroundTextColor = HEX_TO_IMVEC4(0x1b1e23, 0xff);
    UIBackgroundLineColor = HEX_TO_IMVEC4(0xa5a89f, 0xff);
    UIBackgroundHighlightColor = HEX_TO_IMVEC4(0x9cb9e8, 0xff);
    UIPopupBackgroundColor = HEX_TO_IMVEC4(0xe3e4df, 0xf8);
    UIPrimaryColor = HEX_TO_IMVEC4(0xdcddd7, 0xf2);
    UIPrimaryLightColor = HEX_TO_IMVEC4(0xc8d4e8, 0xff);
    UIPrimaryDarkColor = HEX_TO_IMVEC4(0xbabcb5, 0xff);
    UIPrimaryTextColor = HEX_TO_IMVEC4(0x1b1e23, 0xff);
    UIDisabledColor = HEX_TO_IMVEC4(0x545861, 0xff);
    UITextHighlightColor = HEX_TO_IMVEC4(0x165ac8, 0xff);
    UIPrimaryLineColor = HEX_TO_IMVEC4(0xa5a89f, 0xff);
    UISecondaryColor = HEX_TO_IMVEC4(0xe8e9e4, 0xff);
    UISecondaryStrongColor = HEX_TO_IMVEC4(0x165ac8, 0xff);
    UISecondaryWeakColor = HEX_TO_IMVEC4(0xc5d0e3, 0xff);
    UISecondaryTextColor = HEX_TO_IMVEC4(0x1b1e23, 0xff);
  }
  return;
#endif

  if (!light)
  {
    // dark
    UIBackgroundColor = HEX_TO_IMVEC4(0x212121, 0xff);
    UIBackgroundTextColor = HEX_TO_IMVEC4(0xffffff, 0xff);
    UIBackgroundLineColor = HEX_TO_IMVEC4(0xf0f0f0, 0xff);
    UIBackgroundHighlightColor = HEX_TO_IMVEC4(0x4b4b4b, 0xff);
    UIPopupBackgroundColor = HEX_TO_IMVEC4(0x212121, 0xf2);
    UIPrimaryColor = HEX_TO_IMVEC4(0x2e2e2e, 0xff);
    UIPrimaryLightColor = HEX_TO_IMVEC4(0x484848, 0xff);
    UIPrimaryDarkColor = HEX_TO_IMVEC4(0x000000, 0xff);
    UIPrimaryTextColor = HEX_TO_IMVEC4(0xffffff, 0xff);
    UIDisabledColor = HEX_TO_IMVEC4(0xaaaaaa, 0xff);
    UITextHighlightColor = HEX_TO_IMVEC4(0x90caf9, 0xff);
    UIPrimaryLineColor = HEX_TO_IMVEC4(0xffffff, 0xff);
    UISecondaryColor = HEX_TO_IMVEC4(0x0d47a1, 0xff);
    UISecondaryStrongColor = HEX_TO_IMVEC4(0x63a4ff, 0xff);
    UISecondaryWeakColor = HEX_TO_IMVEC4(0x002171, 0xff);
    UISecondaryTextColor = HEX_TO_IMVEC4(0xffffff, 0xff);
  }
  else
  {
    // light
    UIBackgroundColor = HEX_TO_IMVEC4(0xc8c8c8, 0xff);
    UIBackgroundTextColor = HEX_TO_IMVEC4(0x000000, 0xff);
    UIBackgroundLineColor = HEX_TO_IMVEC4(0xe1e2e1, 0xff);
    UIBackgroundHighlightColor = HEX_TO_IMVEC4(0xe1e2e1, 0xff);
    UIPopupBackgroundColor = HEX_TO_IMVEC4(0xd8d8d8, 0xf2);
    UIPrimaryColor = HEX_TO_IMVEC4(0x2a3e78, 0xff);
    UIPrimaryLightColor = HEX_TO_IMVEC4(0x235cd9, 0xff);
    UIPrimaryDarkColor = HEX_TO_IMVEC4(0x1d2953, 0xff);
    UIPrimaryTextColor = HEX_TO_IMVEC4(0xffffff, 0xff);
    UIDisabledColor = HEX_TO_IMVEC4(0x999999, 0xff);
    UITextHighlightColor = HEX_TO_IMVEC4(0x8e8e8e, 0xff);
    UIPrimaryLineColor = HEX_TO_IMVEC4(0x000000, 0xff);
    UISecondaryColor = HEX_TO_IMVEC4(0x2a3e78, 0xff);
    UISecondaryStrongColor = HEX_TO_IMVEC4(0x464db1, 0xff);
    UISecondaryWeakColor = HEX_TO_IMVEC4(0xc0cfff, 0xff);
    UISecondaryTextColor = HEX_TO_IMVEC4(0x000000, 0xff);
  }
}
