#include "switch_input_source.h"
#include "common/string_util.h"
#include "core/host.h"
#include "core/system.h"
#include "core/controller.h"
#include "core/settings.h"
#include "core/game_database.h"
#include "core/fullscreen_ui.h"
#include "common/settings_interface.h"
#include "common/timer.h"
#include "common/switch_startup.h"
#include "imgui_manager.h"
#include "imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

#include "common/bitutils.h"

static const char* s_switch_button_names[] = {
  "A",     "B",     "X",        "Y",      "LStick",    "RStick",   "L",       "R",       "ZL",    "ZR",
  "Plus",  "Minus", "DPadLeft", "DPadUp", "DPadRight", "DPadDown", nullptr,   nullptr,   nullptr, nullptr,
  nullptr, nullptr, nullptr,    nullptr,  "LeftSL",    "LeftSR",   "RightSL", "RightSR",
};

static const char* s_switch_axis_names[] = {"LeftX", "LeftY", "RightX", "RightY"};
static const GenericInputBinding s_switch_generic_axis[][2] = {
  {GenericInputBinding::LeftStickLeft, GenericInputBinding::LeftStickRight},
  {GenericInputBinding::LeftStickUp, GenericInputBinding::LeftStickDown},
  {GenericInputBinding::RightStickLeft, GenericInputBinding::RightStickRight},
  {GenericInputBinding::RightStickUp, GenericInputBinding::RightStickDown},
};

static const GenericInputBinding s_switch_generic_binding_button_mapping[] = {
  GenericInputBinding::Circle,   GenericInputBinding::Cross,   GenericInputBinding::Triangle,
  GenericInputBinding::Square,   GenericInputBinding::L3,      GenericInputBinding::R3,
  GenericInputBinding::L1,       GenericInputBinding::R1,      GenericInputBinding::L2,
  GenericInputBinding::R2,       GenericInputBinding::Start,   GenericInputBinding::Select,
  GenericInputBinding::DPadLeft, GenericInputBinding::DPadUp,  GenericInputBinding::DPadRight,
  GenericInputBinding::DPadDown, GenericInputBinding::Unknown, GenericInputBinding::Unknown,
  GenericInputBinding::Unknown,  GenericInputBinding::Unknown, GenericInputBinding::Unknown,
  GenericInputBinding::Unknown,  GenericInputBinding::Unknown, GenericInputBinding::Unknown,
  GenericInputBinding::Unknown,  GenericInputBinding::Unknown, GenericInputBinding::Unknown,
  GenericInputBinding::Unknown,
};

static_assert(std::size(s_switch_button_names) == SwitchInputSource::NUM_BUTTONS);
static_assert(std::size(s_switch_generic_binding_button_mapping) == SwitchInputSource::NUM_BUTTONS);


using namespace SwitchInputPolicy;
static std::array<std::atomic<u32>, SwitchInputSource::NUM_CONTROLLERS> s_physical_styles{};
static std::mutex s_indicator_mutex;
static std::array<SwitchInputSource::ControllerIndicator, SwitchInputSource::NUM_CONTROLLERS> s_indicators{};
u32 SwitchInputSource::PhysicalStyle(u32 player)
{
  return s_physical_styles.at(player).load(std::memory_order_relaxed);
}
bool SwitchInputSource::IsPlayer1SingleJoyCon()
{
  return SwitchInputPolicy::IsSingleHorizontalJoyConStyle(PhysicalStyle(0));
}
SwitchInputPolicy::QuickMenuShortcutKind SwitchInputSource::Player1QuickMenuShortcut()
{
  return SwitchInputPolicy::QuickMenuShortcutForStyle(PhysicalStyle(0));
}
SwitchInputSource::ControllerIndicator SwitchInputSource::GetControllerIndicator(u32 player)
{
  if (player >= NUM_CONTROLLERS)
    return {};
  std::lock_guard<std::mutex> lock(s_indicator_mutex);
  return s_indicators[player];
}
SwitchInputSource* SwitchInputSource::s_instance = nullptr;
std::atomic<bool> SwitchInputSource::s_reset_requested{false};
std::atomic<bool> SwitchInputSource::s_pairing{false};
static_assert(static_cast<u64>(A) == HidNpadButton_A && static_cast<u64>(RSR) == HidNpadButton_RightSR);
static_assert(static_cast<u32>(StyleFullKey) == HidNpadStyleTag_NpadFullKey &&
              static_cast<u32>(StyleHandheld) == HidNpadStyleTag_NpadHandheld &&
              static_cast<u32>(StyleJoyDual) == HidNpadStyleTag_NpadJoyDual &&
              static_cast<u32>(StyleJoyLeft) == HidNpadStyleTag_NpadJoyLeft &&
              static_cast<u32>(StyleJoyRight) == HidNpadStyleTag_NpadJoyRight &&
              static_cast<u32>(StyleGc) == HidNpadStyleTag_NpadGc);
SwitchInputSource::SwitchInputSource() = default;
SwitchInputSource::~SwitchInputSource() { if (s_instance==this) s_instance=nullptr; }

bool SwitchInputSource::Initialize(SettingsInterface&, std::unique_lock<std::mutex>&)
{
  SwitchStartup::Stage("native-controller-initialize");
  s_instance=this;
  padConfigureInput(NUM_CONTROLLERS, HidNpadStyleSet_NpadStandard | HidNpadStyleTag_NpadGc);
  hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
  hidInitializeTouchScreen();
  padInitialize(&m_handheld, HidNpadIdType_Handheld);
  for (u32 i=0;i<NUM_CONTROLLERS;i++) {
    m_controllers[i].id=static_cast<HidNpadIdType>(i);
    padInitialize(&m_controllers[i].pad_state, static_cast<HidNpadIdType>(i));
    m_controllers[i].has_style_event=R_SUCCEEDED(hidAcquireNpadStyleSetUpdateEventHandle(
      static_cast<HidNpadIdType>(i),&m_controllers[i].style_event,true));
  }
  SwitchStartup::Detail("native controller slots initialized=%u",NUM_CONTROLLERS);
  return true;
}
void SwitchInputSource::UpdateSettings(SettingsInterface&, std::unique_lock<std::mutex>&) { s_reset_requested=true; }
void SwitchInputSource::Shutdown() {
  ResetAll();
  for (auto& style : s_physical_styles) style.store(0, std::memory_order_relaxed);
  {
    std::lock_guard<std::mutex> lock(s_indicator_mutex);
    s_indicators.fill({});
  }
  for(auto& data:m_controllers) if(data.has_style_event) { eventClose(&data.style_event); data.has_style_event=false; }
  if(s_instance==this) s_instance=nullptr;
}
void SwitchInputSource::RequestInputReset() { s_reset_requested=true; }
bool SwitchInputSource::IsPairing() { return s_pairing.load(); }
bool SwitchInputSource::ReloadDevices() { s_reset_requested=true; return true; }

void SwitchInputSource::ReleaseState(u32 player)
{
  ControllerData& data=m_controllers[player];
  // Clear binding state without synthesizing a pressed hotkey on the next poll.
  InputManager::ClearBindStateFromSource(MakeGenericControllerButtonKey(InputSourceType::Switch,player,0),true);
  InputManager::ClearBindStateFromSource(MakeGenericControllerAxisKey(InputSourceType::Switch,player,0),true);
  if (player==0) {
    for (u32 b=0;b<NUM_BUTTONS;b++)
      if(s_switch_generic_binding_button_mapping[b]!=GenericInputBinding::Unknown)
        ImGuiManager::ProcessGenericInputEvent(s_switch_generic_binding_button_mapping[b],0.f);
    for (const auto& a:s_switch_generic_axis)
      for(auto b:a) ImGuiManager::ProcessGenericInputEvent(b,0.f);
  }
  for(unsigned v=0;v<data.vibration_count;v++) {
    HidVibrationValue stop={0.f,160.f,0.f,320.f};
    hidSendVibrationValue(data.vibration_handles[v],&stop);
  }
  data.buttons=0; data.axes={}; data.barrier.Reset(); data.menu.Reset(); data.ui_stick_nav.Reset(); data.ui_dpad_buttons=0; data.ui_shoulder_buttons=0;
}
void SwitchInputSource::ResetAll() { for(u32 i=0;i<NUM_CONTROLLERS;i++) ReleaseState(i); }

// libnx padUpdate prefers SystemExt when it coexists with a physical style.
// Single Joy-Con normalization needs the physical feed (rail buttons, native
// stick side/orientation), not the system menu's unified controller feed.
static void UpdateNativePad(PadState* pad, HidNpadIdType id)
{
  const u32 style = id <= HidNpadIdType_No8 ? hidGetNpadStyleSet(id) : 0;
  const bool left = (style & HidNpadStyleTag_NpadJoyLeft) != 0;
  const bool right = (style & HidNpadStyleTag_NpadJoyRight) != 0;
  if ((!left && !right) || (style & (HidNpadStyleTag_NpadFullKey | HidNpadStyleTag_NpadJoyDual |
                                    HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadGc)))
  {
    padUpdate(pad);
    return;
  }
  HidNpadCommonState state{};
  const size_t count = left ? hidGetNpadStatesJoyLeft(id, &state, 1) : hidGetNpadStatesJoyRight(id, &state, 1);
  const bool connected = count && (state.attributes & HidNpadAttribute_IsConnected);
  pad->buttons_old = pad->buttons_cur;
  pad->active_handheld = false;
  pad->style_set = connected ? (left ? HidNpadStyleTag_NpadJoyLeft : HidNpadStyleTag_NpadJoyRight) : 0;
  pad->attributes = connected ? state.attributes : 0;
  pad->active_id_mask = connected ? (1U << static_cast<unsigned>(id)) : 0;
  pad->buttons_cur = connected ? state.buttons : 0;
  pad->sticks[0] = connected ? state.analog_stick_l : HidAnalogStickState{};
  pad->sticks[1] = connected ? state.analog_stick_r : HidAnalogStickState{};
  pad->gc_triggers[0] = pad->gc_triggers[1] = 0;
}

bool SwitchInputSource::RefreshTopology()
{
  padUpdate(&m_handheld);
  // libnx marks this source active only after a connected Handheld sample.
  // Per-half wired flags are not required by that contract (and can be absent).
  const auto mode = appletGetOperationMode();
  const bool handheld=mode==AppletOperationMode_Handheld &&
    padIsConnected(&m_handheld) && padIsHandheld(&m_handheld);
  const HidNpadIdType primary=m_single_player_id;
  PadState external;
  padInitialize(&external,primary);
  UpdateNativePad(&external, primary);
  const bool use_handheld=handheld&&(m_prefer_handheld||!padIsConnected(&external));
  const bool baseline = m_baseline_connections || m_operation_mode != static_cast<int>(mode);
  m_operation_mode = static_cast<int>(mode);
  std::array<u32, NUM_CONTROLLERS + 1> native_styles{};
  native_styles[NUM_CONTROLLERS]=handheld ? padGetStyleSet(&m_handheld) : 0;
  // Handheld plus eight external IDs can coexist. Track the unassigned last
  // external device independently when the handheld occupies the first slot.
  if(use_handheld) {
    PadState last;
    padInitialize(&last,HidNpadIdType_No8);
    UpdateNativePad(&last,HidNpadIdType_No8);
    native_styles[NUM_CONTROLLERS-1]=padIsConnected(&last) ? padGetStyleSet(&last) : 0;
  }
  m_baseline_connections = false;
  const u32 handheld_attributes=padGetAttributes(&m_handheld);
  if(handheld_attributes!=m_last_handheld_attributes || use_handheld!=m_last_use_handheld) {
    SwitchStartup::Detail("handheld active=%u attributes=0x%x selected=%u player_limit=%u",
      padIsHandheld(&m_handheld)?1:0,handheld_attributes,use_handheld?1:0,m_player_limit);
    m_last_handheld_attributes=handheld_attributes; m_last_use_handheld=use_handheld;
  }
  bool changed=false;
  for(u32 i=0;i<NUM_CONTROLLERS;i++) {
    auto& data=m_controllers[i];
    const HidNpadIdType id=static_cast<HidNpadIdType>(NativeIdForPlayer(i,use_handheld,primary));
    const bool id_changed=data.id!=id;
    if(id_changed) { data.id=id; padInitialize(&data.pad_state,id); }
    UpdateNativePad(&data.pad_state, id);
    const u32 physical_style = padIsConnected(&data.pad_state) ? padGetStyleSet(&data.pad_state) : 0;
    u32 indicator_style=physical_style;
    if(physical_style & HidNpadStyleTag_NpadJoyDual) {
      const auto halves=padGetAttributes(&data.pad_state) & (HidNpadAttribute_IsLeftConnected|HidNpadAttribute_IsRightConnected);
      if(halves==HidNpadAttribute_IsLeftConnected) indicator_style=HidNpadStyleTag_NpadJoyLeft;
      if(halves==HidNpadAttribute_IsRightConnected) indicator_style=HidNpadStyleTag_NpadJoyRight;
    }
    if (s_physical_styles[i].load(std::memory_order_relaxed) != indicator_style)
      s_physical_styles[i].store(indicator_style, std::memory_order_relaxed);
    data.is_single_joycon = IsSingleHorizontalJoyConStyle(indicator_style);
    const bool physically_connected = physical_style != 0;
    const u32 native = (id == HidNpadIdType_Handheld) ? NUM_CONTROLLERS : static_cast<u32>(id);
    native_styles[native] = physical_style;
    if (physically_connected) m_last_player[native] = i+1;
    const bool connected = physically_connected && i < m_player_limit;
    const u32 style=connected?padGetStyleSet(&data.pad_state):0;

    ControllerIndicator ind{};
    ind.style = indicator_style;
    ind.physical = physically_connected;
    ind.connected = connected;
    if (physically_connected)
    {
      const u32 attrs = padGetAttributes(&data.pad_state);
      if (indicator_style & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadJoyDual))
      {
        if (attrs & HidNpadAttribute_IsLeftConnected) ind.halves_mask |= 0x1;
        if (attrs & HidNpadAttribute_IsRightConnected) ind.halves_mask |= 0x2;
        if (ind.halves_mask == 0) ind.halves_mask = 0x3;
      }
      else if (indicator_style & HidNpadStyleTag_NpadJoyLeft)
      {
        ind.halves_mask = 0x1;
      }
      else if (indicator_style & HidNpadStyleTag_NpadJoyRight)
      {
        ind.halves_mask = 0x2;
      }
      else
      {
        ind.halves_mask = 0x3;
      }

      HidNpadControllerColor c_single{}, c_left{}, c_right{};
      if (R_SUCCEEDED(hidGetNpadControllerColorSingle(id, &c_single)))
      {
        ind.single_body_rgba = c_single.main;
        ind.single_btn_rgba = c_single.sub;
      }
      if (R_SUCCEEDED(hidGetNpadControllerColorSplit(id, &c_left, &c_right)))
      {
        ind.left_body_rgba = c_left.main;
        ind.left_btn_rgba = c_left.sub;
        ind.right_body_rgba = c_right.main;
        ind.right_btn_rgba = c_right.sub;
      }
      if ((indicator_style & HidNpadStyleTag_NpadJoyLeft) && ind.left_body_rgba == 0 && ind.single_body_rgba != 0)
      {
        ind.left_body_rgba = ind.single_body_rgba;
        ind.left_btn_rgba = ind.single_btn_rgba;
      }
      if ((indicator_style & HidNpadStyleTag_NpadJoyRight) && ind.right_body_rgba == 0 && ind.single_body_rgba != 0)
      {
        ind.right_body_rgba = ind.single_body_rgba;
        ind.right_btn_rgba = ind.single_btn_rgba;
      }

      if (indicator_style & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadJoyDual))
      {
        HidPowerInfo p_left{}, p_right{};
        hidGetNpadPowerInfoSplit(id, &p_left, &p_right);
        u32 min_bat = 4;
        if (ind.halves_mask & 0x1) min_bat = std::min(min_bat, p_left.battery_level);
        if (ind.halves_mask & 0x2) min_bat = std::min(min_bat, p_right.battery_level);
        ind.battery_level = static_cast<u8>(std::min<u32>(min_bat, 4));
      }
      else
      {
        HidPowerInfo p_single{};
        hidGetNpadPowerInfoSingle(id, &p_single);
        ind.battery_level = static_cast<u8>(std::min<u32>(p_single.battery_level, 4));
      }
    }
    {
      std::lock_guard<std::mutex> lock(s_indicator_mutex);
      s_indicators[i] = ind;
    }

    if (data.has_style_event) eventWait(&data.style_event,0);
    if(id_changed || connected!=data.connected || style!=data.style) {
      SwitchStartup::Detail("controller player=%u native_id=%u connected=%u style=0x%x l=0x%08x/0x%08x r=0x%08x/0x%08x fk=0x%08x/0x%08x",
          i+1,static_cast<unsigned>(id),connected?1:0,style,
          ind.left_body_rgba,ind.left_btn_rgba,
          ind.right_body_rgba,ind.right_btn_rgba,
          ind.single_body_rgba,ind.single_btn_rgba);
      ReleaseState(i);
      data.connected=connected; data.style=style;
      data.layout=(style&HidNpadStyleTag_NpadJoyLeft)?Layout::Left:
                  (style&HidNpadStyleTag_NpadJoyRight)?Layout::Right:Layout::Full;
      data.vibration_count=0;
      if(connected) {
        const unsigned count=(data.layout==Layout::Full && !(style&HidNpadStyleTag_NpadGc))?2:1;
        if(R_SUCCEEDED(hidInitializeVibrationDevices(data.vibration_handles,count,id,static_cast<HidNpadStyleTag>(style))))
          data.vibration_count=count;
      }
      changed=true;
    }
  }
  for (u32 native = 0; native < native_styles.size(); ++native) {
    const u32 assignment = m_last_player[native];
    const u32 physical_style = native_styles[native];
    const ConnectionChange edge = m_connections[native].Observe(physical_style != 0, baseline);
    if (!assignment) continue;
    const u32 i=assignment-1;
    if (edge == ConnectionChange::Disconnected) {
      Host::OnInputDeviceDisconnected(fmt::format("P{}", i));
      if (i == 0 && System::IsValid() && Host::GetBoolSettingValue("SwitchInput", "PauseOnDisconnect", true))
        FullscreenUI::OpenPauseMenu();
    } else if (edge == ConnectionChange::Connected) {
      const char* name = (physical_style & HidNpadStyleTag_NpadJoyLeft) ? "Left Joy-Con" :
                         (physical_style & HidNpadStyleTag_NpadJoyRight) ? "Right Joy-Con" :
                         (physical_style & HidNpadStyleTag_NpadHandheld) ? "Handheld" :
                         (physical_style & HidNpadStyleTag_NpadJoyDual) ? "Joy-Con pair" : "Controller";
      Host::OnInputDeviceConnected(fmt::format("P{}", i), fmt::format("Player {} ({})", i+1, name));
    }
  }
  return changed;
}
void SwitchInputSource::ReloadBindings()
{
  ResetAll();
  auto lock=Host::GetSettingsLock();
  InputManager::ReloadBindings(*Host::GetSettingsInterface(),*Host::GetSettingsInterfaceForBindings());
}
namespace {
std::atomic<bool> s_touch_tap_pending{false};
std::atomic<float> s_touch_tap_x{0.0f};
std::atomic<float> s_touch_tap_y{0.0f};
std::atomic<bool> s_touch_lp_pending{false};
std::atomic<float> s_touch_lp_x{0.0f};
std::atomic<float> s_touch_lp_y{0.0f};
std::atomic<bool> s_touch_dragging_flag{false};
std::atomic<bool> s_touch_drag_pending{false};
std::atomic<float> s_touch_drag_dx{0.0f};
std::atomic<float> s_touch_drag_dy{0.0f};
std::atomic<float> s_touch_drag_sx{0.0f};
std::atomic<float> s_touch_drag_sy{0.0f};
NXSlider::TouchCaptureRegistry s_slider_capture_registry;
std::atomic<bool> s_touch_cap_active{false};
std::atomic<bool> s_touch_cap_started{false};
std::atomic<u32> s_touch_cap_hit_id{0};
std::atomic<float> s_touch_cap_x{0.0f};
std::atomic<float> s_touch_cap_y{0.0f};
std::atomic<float> s_touch_cap_sx{0.0f};
std::atomic<float> s_touch_cap_sy{0.0f};

void ClearTouchCaptureState()
{
  s_slider_capture_registry.Clear();
  s_touch_cap_active.store(false, std::memory_order_relaxed);
  s_touch_cap_started.store(false, std::memory_order_relaxed);
  s_touch_cap_hit_id.store(0, std::memory_order_relaxed);
}
} // namespace

void SwitchInputSource::PollEvents()
{
  if(!System::IsValidOrInitializing()) m_player_limit=8;
  if(s_reset_requested.exchange(false)) { ResetAll(); m_baseline_connections = true; }
  // HID input while HOME or a system applet owns focus can report temporary absence.
  if(appletGetFocusState()!=AppletFocusState_InFocus) {
    ResetAll();
    m_touch_active = false;
    m_touch_gesture.Reset();
    m_last_tap_imgui_frame = -1;
    s_touch_dragging_flag.store(false, std::memory_order_relaxed);
    s_touch_tap_pending.store(false, std::memory_order_relaxed);
    s_touch_lp_pending.store(false, std::memory_order_relaxed);
    s_touch_drag_pending.store(false, std::memory_order_relaxed);
    ClearTouchCaptureState();
    m_baseline_connections = true;
    return;
  }
  if(RefreshTopology()) ReloadBindings();
  for(u32 i=0;i<NUM_CONTROLLERS;i++) if(m_controllers[i].connected) UpdateState(i);
  UpdateTouch();
}

bool SwitchInputSource::ConsumeTouchTap(float* out_x, float* out_y)
{
  if (!s_touch_tap_pending.exchange(false, std::memory_order_acq_rel))
    return false;
  if (out_x) *out_x = s_touch_tap_x.load(std::memory_order_relaxed);
  if (out_y) *out_y = s_touch_tap_y.load(std::memory_order_relaxed);
  return true;
}

bool SwitchInputSource::ConsumeTouchLongPress(float* out_x, float* out_y)
{
  if (!s_touch_lp_pending.exchange(false, std::memory_order_acq_rel))
    return false;
  if (out_x) *out_x = s_touch_lp_x.load(std::memory_order_relaxed);
  if (out_y) *out_y = s_touch_lp_y.load(std::memory_order_relaxed);
  return true;
}

bool SwitchInputSource::ConsumeTouchDragDelta(float* out_dx, float* out_dy, float* out_start_x, float* out_start_y)
{
  if (!s_touch_drag_pending.exchange(false, std::memory_order_acq_rel))
    return false;
  if (out_dx) *out_dx = s_touch_drag_dx.load(std::memory_order_relaxed);
  if (out_dy) *out_dy = s_touch_drag_dy.load(std::memory_order_relaxed);
  if (out_start_x) *out_start_x = s_touch_drag_sx.load(std::memory_order_relaxed);
  if (out_start_y) *out_start_y = s_touch_drag_sy.load(std::memory_order_relaxed);
  return true;
}

bool SwitchInputSource::IsTouchDragging()
{
  return s_touch_dragging_flag.load(std::memory_order_relaxed);
}

void SwitchInputSource::BeginSliderTouchFrame()
{
  s_slider_capture_registry.BeginFrame();
}

void SwitchInputSource::RegisterSliderTouchRect(u32 id, float x0, float y0, float x1, float y1)
{
  s_slider_capture_registry.RegisterRect(id, x0, y0, x1, y1);
}

bool SwitchInputSource::GetTouchCaptureState(bool* active, bool* just_started, float* cur_x, float* cur_y,
                                             float* start_x, float* start_y, u32* hit_id)
{
  const bool is_active = s_touch_cap_active.load(std::memory_order_acquire);
  const bool started = s_touch_cap_started.exchange(false, std::memory_order_acq_rel);
  if (active) *active = is_active;
  if (just_started) *just_started = started;
  if (cur_x) *cur_x = s_touch_cap_x.load(std::memory_order_relaxed);
  if (cur_y) *cur_y = s_touch_cap_y.load(std::memory_order_relaxed);
  if (start_x) *start_x = s_touch_cap_sx.load(std::memory_order_relaxed);
  if (start_y) *start_y = s_touch_cap_sy.load(std::memory_order_relaxed);
  if (hit_id) *hit_id = s_touch_cap_hit_id.load(std::memory_order_relaxed);
  return is_active;
}

bool SwitchInputSource::IsTouchCaptured()
{
  return s_touch_cap_active.load(std::memory_order_acquire);
}

void SwitchInputSource::UpdateTouch()
{
  if (!ImGui::GetCurrentContext())
    return;

  InputBindingKey left_btn{};
  left_btn.source_type = InputSourceType::Pointer;
  left_btn.source_subtype = InputSubclass::PointerButton;
  left_btn.data = 0;

  if (!FullscreenUI::HasActiveWindow())
  {
    m_touch_gesture.Reset();
    m_touch_active = false;
    m_last_tap_imgui_frame = -1;
    s_touch_dragging_flag.store(false, std::memory_order_relaxed);
    s_touch_tap_pending.store(false, std::memory_order_relaxed);
    s_touch_lp_pending.store(false, std::memory_order_relaxed);
    s_touch_drag_pending.store(false, std::memory_order_relaxed);
    ClearTouchCaptureState();
    ImGuiManager::UpdateMousePosition(-FLT_MAX, -FLT_MAX);
    return;
  }

  HidTouchScreenState state{};
  hidGetTouchScreenStates(&state, 1);

  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  const float sx = disp.x > 0.0f ? (disp.x / 1280.0f) : 1.0f;
  const float sy = disp.y > 0.0f ? (disp.y / 720.0f) : 1.0f;
  const double now = static_cast<double>(Common::Timer::GetCurrentValue()) /
                     static_cast<double>(Common::Timer::ConvertSecondsToValue(1.0));
  const float dt = (m_touch_last_time > 0.0) ? static_cast<float>(now - m_touch_last_time) : (1.0f / 60.0f);
  m_touch_last_time = now;

  bool finger_down = false;
  u32 finger_id = m_touch_finger_id;
  float tx = 0.0f, ty = 0.0f;
  if (state.count > 0)
  {
    const HidTouchState* chosen = &state.touches[0];
    if (m_touch_active)
    {
      for (s32 i = 0; i < state.count; i++)
      {
        if (state.touches[i].finger_id == m_touch_finger_id)
        {
          chosen = &state.touches[i];
          break;
        }
      }
    }
    finger_down = true;
    finger_id = chosen->finger_id;
    m_touch_finger_id = finger_id;
    tx = static_cast<float>(chosen->x) * sx;
    ty = static_cast<float>(chosen->y) * sy;
  }
  const bool was_touch_active = m_touch_active;
  m_touch_active = finger_down;

  u32 cap_hit = 0;
  if (!was_touch_active && finger_down)
    cap_hit = s_slider_capture_registry.HitTest(tx, ty);

  const int cur_frame = ImGui::GetFrameCount();
  const bool allow_tap_advance = (cur_frame != m_last_tap_imgui_frame);
  const auto out = m_touch_gesture.Update(finger_down, finger_id, tx, ty, sx, sy, now, dt, allow_tap_advance,
                                          cap_hit != 0);
  s_touch_dragging_flag.store(out.is_dragging, std::memory_order_relaxed);

  if (out.is_captured)
  {
    s_touch_cap_x.store(out.capture_x, std::memory_order_relaxed);
    s_touch_cap_y.store(out.capture_y, std::memory_order_relaxed);
    s_touch_cap_sx.store(out.capture_start_x, std::memory_order_relaxed);
    s_touch_cap_sy.store(out.capture_start_y, std::memory_order_relaxed);
    if (out.capture_just_started)
    {
      s_touch_cap_hit_id.store(cap_hit, std::memory_order_relaxed);
      s_touch_cap_started.store(true, std::memory_order_release);
    }
    s_touch_cap_active.store(true, std::memory_order_release);
    if (out.park_mouse)
      ImGuiManager::UpdateMousePosition(-FLT_MAX, -FLT_MAX);
    return;
  }
  if (out.capture_just_ended || s_touch_cap_active.load(std::memory_order_relaxed))
  {
    s_touch_cap_active.store(false, std::memory_order_release);
    s_touch_cap_hit_id.store(0, std::memory_order_relaxed);
    if (out.capture_just_ended && out.park_mouse)
      ImGuiManager::UpdateMousePosition(-FLT_MAX, -FLT_MAX);
    if (out.capture_just_ended)
      return;
  }

  if (out.tap_just_completed)
  {
    s_touch_tap_x.store(out.mouse_x, std::memory_order_relaxed);
    s_touch_tap_y.store(out.mouse_y, std::memory_order_relaxed);
    s_touch_tap_pending.store(true, std::memory_order_release);
  }
  if (out.tap_stepped)
    m_last_tap_imgui_frame = cur_frame;

  if (out.set_mouse_pos)
    ImGuiManager::UpdateMousePosition(out.mouse_x, out.mouse_y);
  if (out.emit_mouse_down)
    ImGuiManager::ProcessPointerButtonEvent(left_btn, 1.0f);
  if (out.emit_mouse_up)
    ImGuiManager::ProcessPointerButtonEvent(left_btn, 0.0f);
  if (out.park_mouse)
    ImGuiManager::UpdateMousePosition(-FLT_MAX, -FLT_MAX);

  if (out.long_press_triggered)
  {
    s_touch_lp_x.store(out.long_press_x, std::memory_order_relaxed);
    s_touch_lp_y.store(out.long_press_y, std::memory_order_relaxed);
    s_touch_lp_pending.store(true, std::memory_order_release);
  }
  if (out.is_dragging)
  {
    s_touch_drag_dx.store(out.drag_dx, std::memory_order_relaxed);
    s_touch_drag_dy.store(out.drag_dy, std::memory_order_relaxed);
    s_touch_drag_sx.store(out.drag_start_x, std::memory_order_relaxed);
    s_touch_drag_sy.store(out.drag_start_y, std::memory_order_relaxed);
    s_touch_drag_pending.store(true, std::memory_order_release);
  }

  const bool has_drag_origin = out.is_dragging || (out.drag_start_x != 0.0f || out.drag_start_y != 0.0f);
  if (std::abs(out.wheel_y) > 0.001f)
  {
    if (has_drag_origin)
      ImGuiManager::UpdateMousePosition(out.drag_start_x, out.drag_start_y);
    InputBindingKey wy{};
    wy.source_type = InputSourceType::Pointer;
    wy.source_subtype = InputSubclass::PointerAxis;
    wy.data = static_cast<u32>(InputPointerAxis::WheelY);
    ImGuiManager::ProcessPointerAxisEvent(wy, out.wheel_y);
  }
  if (std::abs(out.wheel_x) > 0.001f && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
  {
    if (has_drag_origin)
      ImGuiManager::UpdateMousePosition(out.drag_start_x, out.drag_start_y);
    InputBindingKey wx{};
    wx.source_type = InputSourceType::Pointer;
    wx.source_subtype = InputSubclass::PointerAxis;
    wx.data = static_cast<u32>(InputPointerAxis::WheelX);
    ImGuiManager::ProcessPointerAxisEvent(wx, out.wheel_x);
  }
}
void SwitchInputSource::UpdateState(u32 player)
{
  auto& data=m_controllers[player];
  const auto left=padGetStickPos(&data.pad_state,0), right=padGetStickPos(&data.pad_state,1);
  const u64 raw_buttons = padGetButtons(&data.pad_state);
  Sample sample=Normalize(data.layout,raw_buttons,
    {left.x/32767.f,left.y/32767.f,right.x/32767.f,right.y/32767.f});
  const u64 physical_dpad = (data.layout == Layout::Full) ? (sample.buttons & (Left | Up | Right | Down)) : 0ULL;
  if(data.layout==Layout::Full) {
    for(u32 pad=0;pad<NUM_CONTROLLER_AND_CARD_PORTS;pad++) {
      if(PlayerForPad(pad)!=static_cast<int>(player)||g_settings.controller_types[pad]!=ControllerType::DigitalController) continue;
      if(sample.axes[0]<-0.5f) sample.buttons|=Left;
      if(sample.axes[0]>0.5f) sample.buttons|=Right;
      if(sample.axes[1]<-0.5f) sample.buttons|=Up;
      if(sample.axes[1]>0.5f) sample.buttons|=Down;
    }
  }
  if(!data.barrier.Accept(sample)) return;
  if (player == 0 && !m_touch_active &&
      (sample.buttons != 0 || std::abs(sample.axes[0]) > 0.30f || std::abs(sample.axes[1]) > 0.30f) &&
      FullscreenUI::HasActiveWindow())
  {
    ImGuiManager::UpdateMousePosition(-FLT_MAX, -FLT_MAX);
  }
  if (System::IsValid()) {
    if (data.menu.Update(data.layout, sample,
                         Common::Timer::GetCurrentValue()/static_cast<double>(Common::Timer::ConvertSecondsToValue(1.0)),
                         data.is_single_joycon)) {
      ResetAll();
      FullscreenUI::OpenPauseMenu();
      return;
    }
  } else {
    data.menu.Reset();
  }
  for(u32 axis=0;axis<4;axis++) {
    const float value=std::clamp(sample.axes[axis],-1.f,1.f);
    InputManager::InvokeEvents(MakeGenericControllerAxisKey(InputSourceType::Switch,player,axis),value,GenericInputBinding::Unknown);
    data.axes[axis]=value;
  }
  // UI directional navigation is owned by player one. Route left stick through
  // hysteresis-gated D-pad events instead of raw GamepadLStick* so ImGui focus
  // nav works identically whether Port 1 is Digital or Analog/DualShock.
  if (player == 0)
  {
    const u64 stick_dir = data.ui_stick_nav.Update(sample.axes[0], sample.axes[1]);
    const u64 next_ui_dpad = physical_dpad | stick_dir;
    u64 ui_dpad_diff = next_ui_dpad ^ data.ui_dpad_buttons;
    data.ui_dpad_buttons = next_ui_dpad;
    while (ui_dpad_diff)
    {
      const u32 button = CountTrailingZeros(ui_dpad_diff);
      ui_dpad_diff &= ~(1ULL << button);
      ImGuiManager::ProcessGenericInputEvent(s_switch_generic_binding_button_mapping[button],
                                             (next_ui_dpad & (1ULL << button)) ? 1.0f : 0.0f);
    }

    const u64 next_ui_shoulders = UiShoulders(data.layout, data.is_single_joycon, raw_buttons, sample.buttons);
    u64 ui_shoulder_diff = next_ui_shoulders ^ data.ui_shoulder_buttons;
    data.ui_shoulder_buttons = next_ui_shoulders;
    while (ui_shoulder_diff)
    {
      const u32 button = CountTrailingZeros(ui_shoulder_diff);
      ui_shoulder_diff &= ~(1ULL << button);
      ImGuiManager::ProcessGenericInputEvent(s_switch_generic_binding_button_mapping[button],
                                             (next_ui_shoulders & (1ULL << button)) ? 1.0f : 0.0f);
    }
  }
  u64 diff=sample.buttons^data.buttons;
  data.buttons=sample.buttons;
  while(diff) {
    const u32 button=CountTrailingZeros(diff); diff&=~(1ULL<<button);
    const bool ui_handled = ((1ULL << button) & (Left | Up | Right | Down | L | R)) != 0;
    InputManager::InvokeEvents(MakeGenericControllerButtonKey(InputSourceType::Switch,player,button),
      (sample.buttons&(1ULL<<button))?1.f:0.f,
      (player==0 && !ui_handled)?s_switch_generic_binding_button_mapping[button]:GenericInputBinding::Unknown);
  }
}

bool SwitchInputSource::ConnectControllers(bool force, bool allow_handheld)
{
  SwitchStartup::Detail("controller check force=%u",force?1:0);
  if(!s_instance || appletGetAppletType()!=AppletType_Application) return false;
  auto& self=*s_instance;
  if(self.RefreshTopology()) self.ReloadBindings();
  if(!force&&self.m_controllers[0].connected) return true;
  const bool paused=System::IsPaused();
  if(System::IsValid()) System::PauseSystem(true);
  self.ResetAll();
  HidLaControllerSupportArg arg;
  hidLaCreateControllerSupportArg(&arg);
  arg.hdr.player_count_min=1;
  arg.hdr.player_count_max=static_cast<s8>(self.m_player_limit);
  arg.hdr.enable_take_over_connection=1;
  arg.hdr.enable_left_justify=1;
  arg.hdr.enable_permit_joy_dual=1;
  // libnx's multiplayer applet explicitly forbids Handheld. At game launch,
  // attached Joy-Cons need the single-player selection UI even for a game
  // whose maximum is four/eight. This changes the applet, not emulated ports.
  // Manual Change Grip / Order keeps the multiplayer assignment UI.
  const bool handheld_available=appletGetOperationMode()==AppletOperationMode_Handheld &&
    padIsConnected(&self.m_handheld) && padIsHandheld(&self.m_handheld);
  arg.hdr.enable_single_mode=self.m_player_limit==1 || (allow_handheld && handheld_available);
  HidLaControllerSupportResultInfo result{};
  s_pairing=true;
  // false selects Change Grip / Order directly; true opens qlaunch's Controllers menu.
  SwitchStartup::Detail("controller applet system_route=%u qlaunch_menu=0 max_players=%u single_mode=%u handheld=%u",
    force?1:0,self.m_player_limit,arg.hdr.enable_single_mode,handheld_available?1:0);
  const Result rc=force?hidLaShowControllerSupportForSystem(&result,&arg,false):hidLaShowControllerSupport(&result,&arg);
  SwitchStartup::Detail("controller applet result=0x%08x selected=%u players=%d",rc,result.selected_id,result.player_count);
  s_pairing=false;
  if(R_SUCCEEDED(rc)) {
    self.m_prefer_handheld=result.selected_id==HidNpadIdType_Handheld;
    self.m_single_player_id=arg.hdr.enable_single_mode && result.selected_id<=HidNpadIdType_No8?
      static_cast<HidNpadIdType>(result.selected_id):HidNpadIdType_No1;
  }
  self.m_baseline_connections = true;
  self.RefreshTopology(); self.ReloadBindings();
  const bool valid=R_SUCCEEDED(rc)&&self.m_controllers[0].connected;
  if(System::IsValid()&&!paused&&valid) System::PauseSystem(false);
  if(!valid&&System::IsValid()) FullscreenUI::OpenPauseMenu();
  return valid;
}
bool SwitchInputSource::PrepareForGame(bool show_pairing)
{
  if (s_instance) s_instance->m_baseline_connections = true;
  return ConnectControllers(show_pairing, true);
}
Layout SwitchInputSource::PlayerLayout(u32 player)
{
  return s_instance&&player<NUM_CONTROLLERS?s_instance->m_controllers[player].layout:Layout::Full;
}
std::string SwitchInputSource::ProfileSection(u32 player, Layout layout)
{
  return fmt::format("SwitchPlayer{}{}",player+1,LayoutName(layout));
}
void SwitchInputSource::ApplyPlayerConfiguration(SettingsInterface& si)
{
  const auto* game=System::GetGameDatabaseEntry();
  const unsigned limit=game?std::clamp<unsigned>(game->max_players,1,8):1;
  if(s_instance) s_instance->m_player_limit=System::GetGameSerial().empty()?8:limit;
  const bool automatic=game&&si.GetBoolValue("SwitchInput","AutoPlayers",true);
  if(automatic)
    g_settings.multitap_mode=limit>4?MultitapMode::BothPorts:limit>2?MultitapMode::Port1Only:MultitapMode::Disabled;
  // Existing digital/analog choices are retained. Only absent players get a usable type.
  for(u32 pad=0;pad<NUM_CONTROLLER_AND_CARD_PORTS;pad++) {
    const int player=PlayerForPad(pad);
    if(player<0) { g_settings.controller_types[pad]=ControllerType::None; continue; }
    // Read the stored type again after automatic multitap configuration: the
    // normal loader ignores slots that weren't enabled by the saved mode.
    if(automatic) {
      const std::string type=si.GetStringValue(Controller::GetSettingsSection(pad).c_str(),"Type");
      const auto parsed=Settings::ParseControllerTypeName(type.c_str());
      g_settings.controller_types[pad]=(parsed&&*parsed!=ControllerType::None)?*parsed:
        (g_settings.controller_types[pad]==ControllerType::None?ControllerType::DigitalController:g_settings.controller_types[pad]);
    }
    const std::string type=si.GetStringValue(fmt::format("SwitchPlayer{}",player+1).c_str(),"Type");
    if(const auto parsed=Settings::ParseControllerTypeName(type.c_str());parsed)
      g_settings.controller_types[pad]=*parsed;
  }
  SwitchStartup::Detail("game controllers serial=%s database=%u auto=%u max_players=%u multitap=%s",
    System::GetGameSerial().c_str(),game?1:0,automatic?1:0,limit,Settings::GetMultitapModeName(g_settings.multitap_mode));
  for(u32 pad=0;pad<NUM_CONTROLLER_AND_CARD_PORTS;pad++)
    if(g_settings.controller_types[pad]!=ControllerType::None)
      SwitchStartup::Detail("game pad=%u player=%d type=%s",pad+1,PlayerForPad(pad)+1,
        Settings::GetControllerTypeName(g_settings.controller_types[pad]));
}
int SwitchInputSource::PlayerForPad(u32 pad)
{
  return PlayerForSlot(pad,g_settings.IsMultitapPortEnabled(0),g_settings.IsMultitapPortEnabled(1),
                       s_instance?s_instance->m_player_limit:8);
}
std::string SwitchInputSource::DefaultBinding(GenericInputBinding binding,u32 player,Layout layout,std::string_view serial)
{
  // Singles expose proportional left-stick movement AND a thresholded D-pad.
  // A single stick cannot supply two independent PlayStation analog sticks.
  {
    for(u32 axis=0;axis<(layout==Layout::Full?4u:2u);axis++) for(u32 dir=0;dir<2;dir++)
      if(s_switch_generic_axis[axis][dir]==binding)
        return fmt::format("P{}/{}{}",player,dir?'+':'-',s_switch_axis_names[axis]);
  }
  if(layout!=Layout::Full&&(binding==GenericInputBinding::L3||binding==GenericInputBinding::R3)) return {};
  for(u32 b=0;b<NUM_BUTTONS;b++)
    if(binding!=GenericInputBinding::Unknown&&s_switch_generic_binding_button_mapping[b]==binding)
      return fmt::format("P{}/{}",player,s_switch_button_names[CountTrailingZeros(PresetShoulder(GamePreset(serial),layout,1ULL<<b))]);
  return {};
}
void SwitchInputSource::ResolvePadBindings(SettingsInterface& output,SettingsInterface& legacy,u32 pad)
{
  const int player=PlayerForPad(pad);
  if(player<0) return;
  const auto layout=PlayerLayout(player);
  const std::string section=Controller::GetSettingsSection(pad), profile=ProfileSection(player,layout);
  // Do not mutate saved settings during connection, replacement, or default selection.
  output.SetKeyValueList(section.c_str(),legacy.GetKeyValueList(section.c_str()));
  const auto* info=Controller::GetControllerInfo(g_settings.controller_types[pad]);
  auto* game=Host::Internal::GetGameSettingsLayer();
  auto* global=Host::Internal::GetBaseSettingsLayer();
  const bool game_legacy=game&&game->GetBoolValue("ControllerPorts","UseGameSettingsForController",
                                              game->GetBoolValue("Pad","UseGameSettingsForController",false));
  for(const auto& binding:info->bindings) {
    SettingsInterface* source=nullptr;
    const char* source_section=profile.c_str();
    // A selected legacy input profile remains applicable to full controllers.
    // If a game profile has no value, fall back to the saved global preference.
    SettingsInterface* inherited=legacy.ContainsValue(section.c_str(),binding.name)?&legacy:global;
    const auto old=inherited->GetStringList(section.c_str(),binding.name);
    const bool old_valid=inherited->ContainsValue(section.c_str(),binding.name)&&
      (old.empty()||std::any_of(old.begin(),old.end(),[](const std::string& v){return v.empty()||v.starts_with("P");}));
    switch(SelectPreference(layout,game&&game->ContainsValue(profile.c_str(),binding.name),
      game_legacy&&game->ContainsValue(section.c_str(),binding.name),
      global->ContainsValue(profile.c_str(),binding.name),old_valid)) {
      case Preference::Game: source=game; break;
      case Preference::GameLegacy: source=game; source_section=section.c_str(); break;
      case Preference::Global: source=global; break;
      case Preference::GlobalLegacy: source=inherited; source_section=section.c_str(); break;
      case Preference::Automatic: break;
    }
    if(source) output.SetStringList(section.c_str(),binding.name,source->GetStringList(source_section,binding.name));
    else output.SetStringValue(section.c_str(),binding.name,DefaultBinding(binding.generic_mapping,player,layout,System::GetGameSerial()).c_str());
  }
  for(const char* motor:{"SmallMotor","LargeMotor"})
    if(layout!=Layout::Full||!output.ContainsValue(section.c_str(),motor))
      output.SetStringValue(section.c_str(),motor,fmt::format("P{}/{}",player,motor).c_str());
  // Legacy macro chords cannot safely cross into a single Joy-Con layout.
  if(layout!=Layout::Full) for(u32 i=1;i<=InputManager::NUM_MACRO_BUTTONS_PER_CONTROLLER;i++)
    output.DeleteValue(section.c_str(),fmt::format("Macro{}",i).c_str());
}

std::vector<std::pair<std::string, std::string>> SwitchInputSource::EnumerateDevices()
{
  std::vector<std::pair<std::string, std::string>> result;
  for (u32 i = 0; i < NUM_CONTROLLERS; i++)
  {
    if (m_controllers[i].connected)
    {
      std::string ident(StringUtil::StdStringFromFormat("P%u", i));
      result.emplace_back(ident, ident);
    }
  }
  return result;
}

std::vector<InputBindingKey> SwitchInputSource::EnumerateMotors()
{
  std::vector<InputBindingKey> ret;

  InputBindingKey key = {};
  key.source_type = InputSourceType::Switch;

  for (u32 i = 0; i < NUM_CONTROLLERS; i++)
  {
    key.source_index = i;
    key.source_subtype = InputSubclass::ControllerMotor;
    key.data = 0;
    ret.push_back(key);
    key.data = 1;
    ret.push_back(key);
  }

  return ret;
}

bool SwitchInputSource::GetGenericBindingMapping(const std::string_view& device, GenericInputBindingMapping* mapping)
{
  if(device.size()!=2||device[0]!='P'||device[1]<'0'||device[1]>='0'+NUM_CONTROLLERS) return false;
  for (u32 i = 0; i < NUM_AXIS; i++)
  {
    mapping->emplace_back(s_switch_generic_axis[i][0],
                          StringUtil::StdStringFromFormat("P%c/-%s", device[1], s_switch_axis_names[i]));
    mapping->emplace_back(s_switch_generic_axis[i][1],
                          StringUtil::StdStringFromFormat("P%c/+%s", device[1], s_switch_axis_names[i]));
  }
  for (u32 i = 0; i < NUM_BUTTONS; i++)
  {
    if (s_switch_generic_binding_button_mapping[i] != GenericInputBinding::Unknown)
      mapping->emplace_back(s_switch_generic_binding_button_mapping[i],
                            StringUtil::StdStringFromFormat("P%c/%s", device[1], s_switch_button_names[i]));
  }

  mapping->emplace_back(GenericInputBinding::SmallMotor, StringUtil::StdStringFromFormat("P%c/SmallMotor", device[1]));
  mapping->emplace_back(GenericInputBinding::LargeMotor, StringUtil::StdStringFromFormat("P%c/LargeMotor", device[1]));
  return true;
}

void SwitchInputSource::UpdateMotorState(InputBindingKey key, float intensity)
{
  UpdateMotorState(key,key,intensity,intensity);
}
void SwitchInputSource::UpdateMotorState(InputBindingKey large_key, InputBindingKey small_key, float large_intensity,
                                         float small_intensity)
{
  if (large_key.source_index >= NUM_CONTROLLERS || large_key.source_index != small_key.source_index)
    return;

  ControllerData& data = m_controllers[large_key.source_index];

  if (data.connected)
  {
    for (u32 i = 0; i < data.vibration_count; i++)
    {
      HidVibrationValue value = {0};
      float intensity = data.vibration_count==1?std::max(small_intensity,large_intensity):
                                               (i == 0 ? small_intensity : large_intensity);
      if (intensity != 0.f)
      {
        if (i == 0)
        {
          value.freq_low = 172.f;
          value.freq_high = 260.f;
          value.amp_low = value.amp_high = intensity * 0.9f;
        }
        else
        {
          value.freq_low = 195.f;
          value.freq_high = 195.f;
          value.amp_low = intensity * 0.8f;
          value.amp_high = intensity * 0.9f;
        }
      }
      else
      {
        value.freq_low = 160.0f;
        value.freq_high = 320.0f;
      }

      hidSendVibrationValue(data.vibration_handles[i], &value);

    }
  }
}

std::optional<InputBindingKey> SwitchInputSource::ParseKeyString(const std::string_view& device,
                                                                 const std::string_view& binding)
{
  if (device.size() != 2 || device[0] != 'P' || (device[1] < '0' || device[1] >= '0' + NUM_CONTROLLERS))
    return std::nullopt;
  if (binding.empty())
    return std::nullopt;

  InputBindingKey key = {};
  key.source_type = InputSourceType::Switch;
  key.source_index = static_cast<u32>(device[1] - '0');

  if (binding[0] == '+' || binding[0] == '-')
  {
    for (u32 i = 0; i < NUM_AXIS; i++)
    {
      if (binding.substr(1) == s_switch_axis_names[i])
      {
        key.source_subtype = InputSubclass::ControllerAxis;
        key.modifier = binding[0] == '-' ? InputModifier::Negate : InputModifier::None;
        key.data = i;
        return key;
      }
    }
  }
  else if (binding.ends_with("Motor"))
  {
    key.source_subtype = InputSubclass::ControllerMotor;
    if (binding == "LargeMotor")
    {
      key.data = 0;
      return key;
    }
    else if (binding == "SmallMotor")
    {
      key.data = 1;
      return key;
    }
    return std::nullopt;
  }
  else
  {
    for (u32 i = 0; i < NUM_BUTTONS; i++)
    {
      if (s_switch_button_names[i] && binding == s_switch_button_names[i])
      {
        key.source_subtype = InputSubclass::ControllerButton;
        key.data = i;
        return key;
      }
    }
  }

  std::string device2(device);
  std::string binding2(binding);
  return std::nullopt;
}

TinyString SwitchInputSource::ConvertKeyToString(InputBindingKey key)
{
  TinyString ret;

  if (key.source_type == InputSourceType::Switch && key.source_index < NUM_CONTROLLERS)
  {
    if (key.source_subtype == InputSubclass::ControllerAxis && key.data < NUM_AXIS)
    {
      ret.format("P{}/{}{}", static_cast<u32>(key.source_index), key.modifier == InputModifier::Negate ? '-' : '+',
        s_switch_axis_names[key.data]);
    }
    else if (key.source_subtype == InputSubclass::ControllerButton && key.data < NUM_BUTTONS && s_switch_button_names[key.data])
    {
      ret.format("P{}/{}", static_cast<u32>(key.source_index),
        s_switch_button_names[key.data]);
    }
    else if (key.source_subtype == InputSubclass::ControllerMotor)
    {
      ret.format("P{}/{}Motor", static_cast<u32>(key.source_index), key.data ? "Small" : "Large");
    }
  }

  return ret;
}

TinyString SwitchInputSource::ConvertKeyToIcon(InputBindingKey key)
{
  return {};
}

std::unique_ptr<InputSource> InputSource::CreateSwitchSource()
{
  return std::make_unique<SwitchInputSource>();
}
