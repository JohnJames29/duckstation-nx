// SPDX-License-Identifier: GPL-3.0-or-later
// Pure input policy: no Switch services, filesystem writes, or emulation state.
#pragma once
#include <array>
#include <cstdint>
#include <cmath>

namespace SwitchInputPolicy {
enum class Layout { Full, Left, Right };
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
struct Sample { uint64_t buttons=0; std::array<float,4> axes{}; };
inline Sample Normalize(Layout layout, uint64_t raw, std::array<float,4> axes)
{
  Sample out;
  if (layout == Layout::Full) {
    out.buttons = raw & 0x0f00ffffULL;
    out.axes = {axes[0], -axes[1], axes[2], -axes[3]};
    return out;
  }
  const auto map = [&](uint64_t from, uint64_t to) { if(raw & from) out.buttons |= to; };
  if (layout == Layout::Left) {
    map(Right,B); map(Up,A); map(Down,Y); map(Left,X);
    map(LSL,L); map(LSR,R); map(L,ZL); map(ZL,ZR); map(LS,Minus); map(Minus,Plus);
    out.axes[0]=axes[1]; out.axes[1]=axes[0];
  } else {
    map(Y,B); map(B,A); map(X,Y); map(A,X);
    map(RSL,L); map(RSR,R); map(R,ZL); map(ZR,ZR); map(RS,Minus); map(Plus,Plus);
    out.axes[0]=-axes[3]; out.axes[1]=-axes[2];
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
// On singles, short Start is emitted for one poll on release; a long hold is
// consumed exclusively by the menu. Full pads retain immediate Start.
struct MenuGesture {
  bool held=false, fired=false;
  double began=0;
  void Reset() { held=false; fired=false; began=0; }
  bool Update(Layout layout, Sample& sample, double now) {
    if (layout==Layout::Full) {
      const bool chord=(sample.buttons&(LS|RS))==(LS|RS);
      if (chord) sample.buttons &= ~(LS|RS);
      const bool open=chord&&!held;
      held=chord;
      return open;
    }
    const bool start=(sample.buttons&Plus)!=0;
    sample.buttons &= ~Plus;
    if (start&&!held) { began=now; fired=false; }
    bool open=false;
    if (start&&!fired&&now-began>=0.65) { fired=true; open=true; }
    if (!start&&held&&!fired) sample.buttons|=Plus;
    held=start;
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
