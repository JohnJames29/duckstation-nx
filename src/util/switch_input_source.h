#pragma once
#include "input_source.h"
#include "switch_input_policy.h"
#include "switch_touch_gesture.h"
#include "nx_slider.h"
#include <atomic>
#include <array>
#include <functional>
#include <mutex>
#include <switch.h>
#include <vector>

class SettingsInterface;

class SwitchInputSource final : public InputSource
{
public:
  SwitchInputSource();
  ~SwitchInputSource();

  bool Initialize(SettingsInterface& si, std::unique_lock<std::mutex>& settings_lock) override;
  void UpdateSettings(SettingsInterface& si, std::unique_lock<std::mutex>& settings_lock) override;
  void Shutdown() override;
  bool ReloadDevices() override;

  void PollEvents() override;
  std::vector<std::pair<std::string, std::string>> EnumerateDevices() override;
  std::vector<InputBindingKey> EnumerateMotors() override;
  bool GetGenericBindingMapping(const std::string_view& device, GenericInputBindingMapping* mapping) override;
  void UpdateMotorState(InputBindingKey key, float intensity) override;
  void UpdateMotorState(InputBindingKey large_key, InputBindingKey small_key, float large_intensity,
                        float small_intensity) override;

  std::optional<InputBindingKey> ParseKeyString(const std::string_view& device,
                                                const std::string_view& binding) override;
  TinyString ConvertKeyToString(InputBindingKey key) override;
  TinyString ConvertKeyToIcon(InputBindingKey key) override;

  // Call on the CPU thread, except RequestInputReset (applet hook safe).
  static bool ConnectControllers(bool force, bool allow_handheld = false);
  static bool PrepareForGame(bool show_pairing = false);
  static void RequestInputReset();
  static bool IsPairing();
  static void ApplyPlayerConfiguration(SettingsInterface& si);
  static int PlayerForPad(u32 pad);
  static SwitchInputPolicy::Layout PlayerLayout(u32 player);
  static std::string ProfileSection(u32 player, SwitchInputPolicy::Layout layout);
  static std::string DefaultBinding(GenericInputBinding binding, u32 player,
                                    SwitchInputPolicy::Layout layout, std::string_view serial = {});
  static void ResolvePadBindings(SettingsInterface& output, SettingsInterface& legacy, u32 pad);

  struct ControllerIndicator
  {
    u32 style = 0;            // HidNpadStyleTag (Handheld, JoyDual, JoyLeft, JoyRight, FullKey, Gc)
    u32 left_body_rgba = 0;   // libnx RGBA8 (R=byte0, G=byte1, B=byte2, A=byte3); 0 = unset
    u32 left_btn_rgba = 0;
    u32 right_body_rgba = 0;
    u32 right_btn_rgba = 0;
    u32 single_body_rgba = 0;
    u32 single_btn_rgba = 0;
    u8 halves_mask = 0;       // bit0 = left half connected, bit1 = right half connected
    u8 battery_level = 4;     // 0..4
    bool connected = false;   // active within player_limit
    bool physical = false;    // physically connected
  };

  static u32 PhysicalStyle(u32 player);
  static bool IsPlayer1SingleJoyCon();
  static SwitchInputPolicy::QuickMenuShortcutKind Player1QuickMenuShortcut();
  static ControllerIndicator GetControllerIndicator(u32 player);
  static bool ConsumeTouchTap(float* out_x, float* out_y);
  static bool ConsumeTouchLongPress(float* out_x, float* out_y);
  static bool ConsumeTouchDragDelta(float* out_dx, float* out_dy, float* out_start_x, float* out_start_y);
  static bool IsTouchDragging();
  static void BeginSliderTouchFrame();
  static void RegisterSliderTouchRect(u32 id, float x0, float y0, float x1, float y1);
  static bool GetTouchCaptureState(bool* active, bool* just_started, float* cur_x, float* cur_y,
                                   float* start_x, float* start_y, u32* hit_id);
  static bool IsTouchCaptured();

  enum : u32
  {
    NUM_CONTROLLERS = 8,
    NUM_BUTTONS = 28,
    NUM_AXIS = 4,
  };
private:
  struct ControllerData
  {
    HidVibrationDeviceHandle vibration_handles[2]{};
    unsigned vibration_count = 0;

    PadState pad_state{};
    bool connected = false;
    u64 buttons = 0;
    u32 style = 0;
    HidNpadIdType id = HidNpadIdType_No1;
    std::array<float,4> axes{};
    SwitchInputPolicy::Layout layout = SwitchInputPolicy::Layout::Full;
    bool is_single_joycon = false;
    SwitchInputPolicy::ReleaseBarrier barrier;
    SwitchInputPolicy::MenuGesture menu;
    SwitchInputPolicy::StickNav ui_stick_nav;
    u64 ui_dpad_buttons = 0;
    u64 ui_shoulder_buttons = 0;
    Event style_event{};
    bool has_style_event = false;
  };

  using ControllerDataArray = std::array<ControllerData, NUM_CONTROLLERS>;

  ControllerDataArray m_controllers{};
  PadState m_handheld{};
  unsigned m_player_limit = 8;
  bool m_prefer_handheld = true;
  HidNpadIdType m_single_player_id = HidNpadIdType_No1;
  u32 m_last_handheld_attributes = ~0u;
  bool m_last_use_handheld = false;
  static std::atomic<bool> s_reset_requested;
  static std::atomic<bool> s_pairing;
  static SwitchInputSource* s_instance;

  // Eight numbered npads and the independent Handheld ID. Remember the last
  // player assignment so a disappearing native device keeps its original label.
  std::array<SwitchInputPolicy::PhysicalConnection, NUM_CONTROLLERS + 1> m_connections{};
  std::array<u32, NUM_CONTROLLERS + 1> m_last_player{};
  int m_operation_mode = -1;
  bool m_baseline_connections = true;

  void UpdateState(u32 controller);
  void UpdateTouch();
  void ReleaseState(u32 controller);
  void ResetAll();
  bool RefreshTopology();

  SwitchTouchGesture m_touch_gesture;
  bool m_touch_active = false;
  u32 m_touch_finger_id = 0;
  double m_touch_last_time = 0.0;
  int m_last_tap_imgui_frame = -1;
  void ReloadBindings();
};
