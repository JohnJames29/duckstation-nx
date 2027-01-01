// SPDX-License-Identifier: GPL-3.0-or-later
// Pure input policy: no Switch services, filesystem writes, or emulation state.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <string_view>

namespace SwitchInputPolicy {
enum class Layout { Full, Left, Right };
// A style event asks libnx clients to sample again. Only presence edges in
// successive stable samples are user-visible. Port limits never enter this state.
enum class ConnectionChange { None, Connected, Disconnected };
struct PhysicalConnection
{
  bool present = false;
  unsigned opposite_samples = 0;

  ConnectionChange Observe(bool connected, bool baseline)
  {
    if (baseline || connected == present) {
      present = connected;
      opposite_samples = 0;
      return ConnectionChange::None;
    }
    if (++opposite_samples < 3) return ConnectionChange::None;
    present = connected;
    opposite_samples = 0;
    return present ? ConnectionChange::Connected : ConnectionChange::Disconnected;
  }
};
enum class Preset { Standard, CrashBash, HouseTrap, TimeBusters, PinkPanther };
constexpr Preset GamePreset(std::string_view serial)
{
  if(serial=="SCES-02834"||serial=="SCUS-94570"||serial=="SCPS-45511"||serial=="SCPS-10140"||serial=="SCPS-91319") return Preset::CrashBash;
  if(serial=="SLES-03181"||serial=="SLUS-01191"||serial=="SLPM-87034") return Preset::HouseTrap;
  if(serial=="SLES-02896"||serial=="SLUS-01144") return Preset::TimeBusters;
  if(serial=="SLES-03932"||serial=="SLUS-01451"||serial=="SLPM-87215") return Preset::PinkPanther;
  return Preset::Standard;
}
constexpr const char* PresetName(Preset preset)
{
  switch(preset) {
    case Preset::CrashBash: return "Crash Bash: consistent controls across minigames";
    case Preset::HouseTrap: return "House Trap: direct inventory, drop and tiptoe";
    case Preset::TimeBusters: return "Time Busters: SL/SR camera and aiming";
    case Preset::PinkPanther: return "Pinkadelic Pursuit: direct actions and shoulders";
    default: return "Standard physical-position layout";
  }
}
constexpr const char* LayoutName(Layout layout)
{
  return layout == Layout::Left ? "Left" : layout == Layout::Right ? "Right" : "Full";
}
// Values intentionally match libnx HidNpadButton; checked by the native adapter.
enum Button : uint64_t {
  A=1ULL<<0, B=1ULL<<1, X=1ULL<<2, Y=1ULL<<3,
  LS=1ULL<<4, RS=1ULL<<5, L=1ULL<<6, R=1ULL<<7, ZL=1ULL<<8, ZR=1ULL<<9,
  Plus=1ULL<<10, Minus=1ULL<<11, Left=1ULL<<12, Up=1ULL<<13, Right=1ULL<<14, Down=1ULL<<15,
  LSL=1ULL<<24, LSR=1ULL<<25, RSL=1ULL<<26, RSR=1ULL<<27
};
// Values intentionally match libnx HidNpadStyleTag; checked by the native adapter.
enum StyleTag : uint32_t {
  StyleFullKey  = 1u << 0,
  StyleHandheld = 1u << 1,
  StyleJoyDual  = 1u << 2,
  StyleJoyLeft  = 1u << 3,
  StyleJoyRight = 1u << 4,
  StyleGc       = 1u << 5,
};
constexpr bool IsSingleHorizontalJoyConStyle(uint32_t style)
{
  const bool single = (style & (StyleJoyLeft | StyleJoyRight)) != 0;
  const bool full = (style & (StyleFullKey | StyleHandheld | StyleJoyDual | StyleGc)) != 0;
  return single && !full;
}
// UI-only shoulder routing (ImGuiKey_GamepadL1/R1). Leaves gameplay mappings untouched.
// Single horizontal Joy-Cons (Left, Right, or single-half JoyDual) map rail SL/SR -> L/R.
constexpr uint64_t UiShoulders(Layout layout, bool single_joycon, uint64_t raw_buttons, uint64_t normalized_buttons)
{
  if (layout == Layout::Left)
    return ((raw_buttons & LSL) ? uint64_t{L} : 0ULL) | ((raw_buttons & LSR) ? uint64_t{R} : 0ULL);
  if (layout == Layout::Right)
    return ((raw_buttons & RSL) ? uint64_t{L} : 0ULL) | ((raw_buttons & RSR) ? uint64_t{R} : 0ULL);
  if (single_joycon)
    return ((raw_buttons & (LSL | RSL)) ? uint64_t{L} : 0ULL) | ((raw_buttons & (LSR | RSR)) ? uint64_t{R} : 0ULL);
  return normalized_buttons & (uint64_t{L} | uint64_t{R});
}
struct Sample { uint64_t buttons=0; std::array<float,4> axes{}; };
// Time Busters requires L2+R2 with movement and jump. Put these on opposite
// rail shoulders, keeping L1/R1 available on the two corner shoulders.
constexpr uint64_t PresetShoulder(Preset preset, Layout layout, uint64_t ps_button)
{
  if(preset!=Preset::TimeBusters||layout==Layout::Full) return ps_button;
  return ps_button==L?ZL:ps_button==R?ZR:ps_button==ZL?L:ps_button==ZR?R:ps_button;
}
enum class Preference { Game, GameLegacy, Global, GlobalLegacy, Automatic };
// Handheld is a separate native ID, not a second sample of player No1.
// When used as player one, external No1 becomes player two without being lost.
constexpr unsigned NativeIdForPlayer(unsigned player, bool handheld, unsigned primary=0)
{
  if (handheld) return player==0?0x20:player-1;
  // A handheld-capable applet can select an external ID other than No1 even
  // for a multiplayer game. Put it first and keep the others in native order,
  // so No1 stays usable even when the game only permits two players.
  return player==0?primary:player<=primary?player-1:player;
}
constexpr Preference SelectPreference(Layout layout, bool game, bool game_legacy, bool global, bool global_legacy)
{
  return game?Preference::Game:layout==Layout::Full&&game_legacy?Preference::GameLegacy:
    global?Preference::Global:layout==Layout::Full&&global_legacy?Preference::GlobalLegacy:Preference::Automatic;
}
inline Sample Normalize(Layout layout, uint64_t raw, std::array<float,4> axes)
{
  Sample out;
  if (layout == Layout::Full) {
    out.buttons = raw & 0x0f00ffffULL;
    out.axes = {axes[0], -axes[1], axes[2], -axes[3]};
    return out;
  }
  const auto map = [&](uint64_t from, uint64_t to) { if(raw & from) out.buttons |= to; };
  // Rail shoulders up, stick on the left: left Joy-Con rotates CCW, right CW.
  // Native axes are up-positive; normalized axes are down-positive.
  // Cross-checked against devkitPro SDL Switch's horizontal Joy-Con mapping.
  if (layout == Layout::Left) {
    map(Left,B); map(Down,A); map(Up,Y); map(Right,X);
    map(LSL,L); map(LSR,R); map(L,ZL); map(ZL,ZR); map(LS,Minus); map(Minus,Plus);
    out.axes[0]=-axes[1]; out.axes[1]=-axes[0];
  } else {
    map(A,B); map(X,A); map(B,Y); map(Y,X);
    map(RSL,L); map(RSR,R); map(R,ZL); map(ZR,ZR); map(RS,Minus); map(Plus,Plus);
    out.axes[0]=axes[3]; out.axes[1]=axes[2];
  }
  // One stick is directional movement by default, including digital-only games.
  if(out.axes[0]<-0.5f) out.buttons|=Left;
  if(out.axes[0]> 0.5f) out.buttons|=Right;
  if(out.axes[1]<-0.5f) out.buttons|=Up;
  if(out.axes[1]> 0.5f) out.buttons|=Down;
  return out;
}
inline bool Neutral(const Sample& sample)
{
  if (sample.buttons) return false;
  for (float v : sample.axes) if (std::abs(v)>0.25f) return false;
  return true;
}
// A release barrier absorbs applet confirmation and reconnection-held buttons.
struct ReleaseBarrier {
  bool blocked=true;
  unsigned neutral_frames=0;
  void Reset() { blocked=true; neutral_frames=0; }
  bool Accept(const Sample& sample) {
    if (!blocked) return true;
    neutral_frames=Neutral(sample) ? neutral_frames+1 : 0;
    if (neutral_frames>=2) blocked=false;
    return false;
  }
};
// Converts analog left-stick axes (down-positive) into a single cardinal UI
// direction with engage/release hysteresis and diagonal dominance so ImGui
// menus never drift, double-step, or lose focus while tilting diagonally.
struct StickNav {
  static constexpr float kEngage = 0.52f;
  static constexpr float kRelease = 0.32f;
  static constexpr float kDominance = 1.35f;
  uint64_t active = 0;

  void Reset() { active = 0; }

  uint64_t Update(float x, float y) {
    const float ax = std::abs(x);
    const float ay = std::abs(y);
    if (active == Left || active == Right) {
      const float cur = (active == Left) ? -x : x;
      if (ay >= kEngage && ay >= std::max(cur, 0.0f) * kDominance)
        active = (y < 0.0f) ? Up : Down;
      else if (cur < kRelease)
        active = 0;
      return active;
    }
    if (active == Up || active == Down) {
      const float cur = (active == Up) ? -y : y;
      if (ax >= kEngage && ax >= std::max(cur, 0.0f) * kDominance)
        active = (x < 0.0f) ? Left : Right;
      else if (cur < kRelease)
        active = 0;
      return active;
    }
    if (std::max(ax, ay) >= kEngage)
      active = (ax >= ay) ? ((x < 0.0f) ? Left : Right) : ((y < 0.0f) ? Up : Down);
    return active;
  }
};
// Dedicated Quick Menu shortcut per physical controller style.
enum class QuickMenuShortcutKind : uint8_t {
  FullL3R3,
  SingleLeftMinusL3,
  SingleRightPlusR3,
};
constexpr QuickMenuShortcutKind QuickMenuShortcutForStyle(uint32_t style)
{
  if (!IsSingleHorizontalJoyConStyle(style))
    return QuickMenuShortcutKind::FullL3R3;
  return (style & StyleJoyLeft) ? QuickMenuShortcutKind::SingleLeftMinusL3
                                : QuickMenuShortcutKind::SingleRightPlusR3;
}
// Dedicated immediate Quick Menu chords (no long-press delay):
// - Left single Joy-Con: Minus + L3 (normalized Plus | Minus)
// - Right single Joy-Con: Plus + R3 (normalized Plus | Minus)
// - Single-half JoyDual (Layout::Full, single_joycon=true): Minus + LS or Plus + RS
// - Full controllers (Pro, paired Joy-Con, Handheld): L3 + R3 (LS | RS)
struct MenuGesture {
  bool held=false;
  void Reset() { held=false; }
  bool Update(Layout layout, Sample& sample, double /*now*/ = 0.0, bool single_joycon = false) {
    bool chord=false;
    uint64_t mask=0;
    if (layout!=Layout::Full) {
      mask=Plus|Minus;
      chord=(sample.buttons&mask)==mask;
    } else if (single_joycon) {
      const bool left_chord=(sample.buttons&(Minus|LS))==(Minus|LS);
      const bool right_chord=(sample.buttons&(Plus|RS))==(Plus|RS);
      if (left_chord) mask|=Minus|LS;
      if (right_chord) mask|=Plus|RS;
      chord=left_chord||right_chord;
    } else {
      mask=LS|RS;
      chord=(sample.buttons&mask)==mask;
    }
    if (chord) sample.buttons &= ~mask;
    const bool open=chord&&!held;
    held=chord;
    return open;
  }
};
// PS1 internal slot indices are not in physical multitap order.
constexpr std::array<unsigned,8> PortOrder(bool port1, bool port2)
{
  return port1 ? std::array<unsigned,8>{0,2,3,4,1,5,6,7} :
                 std::array<unsigned,8>{0,1,5,6,7,2,3,4};
}
constexpr int PlayerForSlot(unsigned slot, bool port1, bool port2, unsigned limit)
{
  unsigned player=0;
  for (unsigned s : PortOrder(port1,port2)) {
    if ((s>=2&&s<=4&&!port1)||(s>=5&&!port2)) continue;
    if (s==slot) return player<limit ? static_cast<int>(player) : -1;
    ++player;
  }
  return -1;
}
} // namespace SwitchInputPolicy
