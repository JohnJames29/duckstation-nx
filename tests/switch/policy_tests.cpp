// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side tests of production policy and the production INI parser.
#include "util/switch_input_policy.h"
#include "util/switch_shortcuts.h"
#include "../../dep/switch-forwarder/fwd/launch_config.h"
#define SI_NO_CONVERSION
#include "SimpleIni.h"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace SwitchInputPolicy;
static unsigned checks=0;
#define CHECK(x) do { ++checks; if(!(x)) throw std::runtime_error("line "+std::to_string(__LINE__)+": " #x); } while(0)

void orientation()
{
  // Physical bottom, right, left, top; rail shoulders; corner shoulders; select/start.
  const std::array<uint64_t,10> outputs={B,A,Y,X,L,R,ZL,ZR,Minus,Plus};
  // Independent reference: devkitPro/SDL 0738d3c9, SDL_sysjoystick.c,
  // switch_buttons_joystick_{left,right}; normalized B is physical bottom.
  const std::array<uint64_t,10> left={Left,Down,Up,Right,LSL,LSR,L,ZL,LS,Minus};
  const std::array<uint64_t,10> right={A,X,B,Y,RSL,RSR,R,ZR,RS,Plus};
  for(auto layout:{Layout::Left,Layout::Right}) {
    const auto& physical=layout==Layout::Left?left:right;
    // All simultaneous combinations must preserve independent game actions.
    for(unsigned mask=0;mask<(1u<<outputs.size());mask++) {
      uint64_t raw=0,expected=0;
      for(unsigned i=0;i<outputs.size();i++) if(mask&(1u<<i)) {raw|=physical[i];expected|=outputs[i];}
      CHECK(Normalize(layout,raw,{}).buttons==expected);
    }
  }
  for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++) {
    // Native sticks are up-positive. Left rotates CCW, right rotates CW.
    const auto l=Normalize(Layout::Left,0,{float(-y),float(-x),0,0});
    const auto r=Normalize(Layout::Right,0,{0,0,float(y),float(x)});
    CHECK(l.axes==r.axes);
    CHECK(l.axes[0]==x&&l.axes[1]==y);
    CHECK(bool(l.buttons&Left)==(x<0)); CHECK(bool(l.buttons&Right)==(x>0));
    CHECK(bool(l.buttons&Up)==(y<0)); CHECK(bool(l.buttons&Down)==(y>0));
    CHECK(l.buttons==r.buttons);
    CHECK(l.axes[2]==0&&l.axes[3]==0);
  }
  // SDL's independent cardinal table: sideways left/up/right/down correspond
  // to native left-stick up/right/down/left, or right-stick down/left/up/right.
  const std::array<std::array<float,4>,4> native_left={{{0,1,0,0},{1,0,0,0},{0,-1,0,0},{-1,0,0,0}}};
  const std::array<std::array<float,4>,4> native_right={{{0,0,0,-1},{0,0,-1,0},{0,0,0,1},{0,0,1,0}}};
  const std::array<uint64_t,4> cardinal={Left,Up,Right,Down};
  for(unsigned i=0;i<4;i++) {
    CHECK(Normalize(Layout::Left,0,native_left[i]).buttons==cardinal[i]);
    CHECK(Normalize(Layout::Right,0,native_right[i]).buttons==cardinal[i]);
  }
  const auto f=Normalize(Layout::Full,A|B|X|Y|LS|RS|L|R|ZL|ZR|Plus|Minus,{.2f,.4f,-.6f,-.8f});
  CHECK(f.buttons==(A|B|X|Y|LS|RS|L|R|ZL|ZR|Plus|Minus));
  CHECK((f.axes==std::array<float,4>{.2f,-.4f,-.6f,.8f}));
  for(auto layout:{Layout::Left,Layout::Right,Layout::Full})
    CHECK(Normalize(layout,(1ULL<<18)|(1ULL<<19),{}).buttons==0); // HOME/Capture are never remapped.
}
void transitions()
{
  for (bool handheld : {false, true}) {
    for (unsigned count = 1; count <= 4; ++count) {
      std::array<PhysicalConnection, 8> presence{};
      for (unsigned i=0; i<8; ++i) {
        CHECK(NativeIdForPlayer(i, handheld) == (handheld ? (i ? i-1 : 0x20) : i));
        CHECK(presence[i].Observe(i<count, true) == ConnectionChange::None);
        for (int frame=0; frame<12; ++frame)
          CHECK(presence[i].Observe(i<count, false) == ConnectionChange::None);
      }
      auto& pad=presence[count-1];
      CHECK(pad.Observe(false,false)==ConnectionChange::None);
      CHECK(pad.Observe(true,false)==ConnectionChange::None); // single missing sample
      CHECK(pad.Observe(false,false)==ConnectionChange::None);
      CHECK(pad.Observe(false,false)==ConnectionChange::None);
      CHECK(pad.Observe(false,false)==ConnectionChange::Disconnected);
      CHECK(pad.Observe(false,false)==ConnectionChange::None);
      CHECK(pad.Observe(true,false)==ConnectionChange::None);
      CHECK(pad.Observe(true,false)==ConnectionChange::None);
      CHECK(pad.Observe(true,false)==ConnectionChange::Connected);
      CHECK(pad.Observe(true,false)==ConnectionChange::None);
      CHECK(pad.Observe(false,true)==ConnectionChange::None); // applet/dock reassign
      CHECK(pad.Observe(true,true)==ConnectionChange::None);
    }
  }
  ReleaseBarrier gate;
  CHECK(!gate.Accept({A,{}})); CHECK(!gate.Accept({0,{.7f,0,0,0}}));
  CHECK(!gate.Accept({})); CHECK(!gate.Accept({B,{}}));
  CHECK(!gate.Accept({})); CHECK(!gate.Accept({})); CHECK(gate.Accept({A,{}}));
  gate.Reset(); CHECK(!gate.Accept({A,{}})); // held confirmation after resume cannot leak
  // Quick Menu shortcut classification per physical controller style.
  CHECK(QuickMenuShortcutForStyle(0)==QuickMenuShortcutKind::FullL3R3);
  CHECK(QuickMenuShortcutForStyle(StyleFullKey)==QuickMenuShortcutKind::FullL3R3);
  CHECK(QuickMenuShortcutForStyle(StyleHandheld)==QuickMenuShortcutKind::FullL3R3);
  CHECK(QuickMenuShortcutForStyle(StyleJoyDual)==QuickMenuShortcutKind::FullL3R3);
  CHECK(QuickMenuShortcutForStyle(StyleGc)==QuickMenuShortcutKind::FullL3R3);
  CHECK(QuickMenuShortcutForStyle(StyleJoyLeft)==QuickMenuShortcutKind::SingleLeftMinusL3);
  CHECK(QuickMenuShortcutForStyle(StyleJoyRight)==QuickMenuShortcutKind::SingleRightPlusR3);
  CHECK(QuickMenuShortcutForStyle(StyleJoyDual|StyleJoyLeft)==QuickMenuShortcutKind::FullL3R3);

  // Left (Minus + L3 -> normalized Plus | Minus) and Right (Plus + R3 -> normalized Plus | Minus)
  // trigger immediately with zero hold delay and strip the chord bits so gameplay Start/Select never fire.
  for(auto layout:{Layout::Left,Layout::Right}) {
    MenuGesture menu;
    Sample start_only{Plus|B,{}};
    CHECK(!menu.Update(layout,start_only,1.0,true)); CHECK(start_only.buttons==(Plus|B));
    Sample select_only{Minus|A,{}};
    CHECK(!menu.Update(layout,select_only,2.0,true)); CHECK(select_only.buttons==(Minus|A));
    Sample held_start{Plus,{}};
    CHECK(!menu.Update(layout,held_start,10.0,true)); CHECK(held_start.buttons==Plus);
    Sample chord{Plus|Minus|X,{}};
    CHECK(menu.Update(layout,chord,10.01,true)); CHECK(chord.buttons==X);
    Sample chord_hold{Plus|Minus,{}};
    CHECK(!menu.Update(layout,chord_hold,10.1,true)); CHECK(chord_hold.buttons==0);
    Sample release{};
    CHECK(!menu.Update(layout,release,10.2,true)); CHECK(release.buttons==0);
    // Physical raw button test through Normalize():
    const uint64_t raw_chord = (layout==Layout::Left) ? (Minus|LS) : (Plus|RS);
    Sample norm_chord = Normalize(layout, raw_chord|((layout==Layout::Left)?Left:A), {});
    CHECK(menu.Update(layout, norm_chord, 11.0, true));
    CHECK(norm_chord.buttons==B);
    menu.Reset();
  }
  // Single-half NpadJoyDual (Layout::Full, single_joycon=true): Minus+LS or Plus+RS.
  {
    MenuGesture menu;
    Sample l_chord{Minus|LS|A,{}};
    CHECK(menu.Update(Layout::Full,l_chord,0.0,true)); CHECK(l_chord.buttons==A);
    Sample release{}; CHECK(!menu.Update(Layout::Full,release,0.1,true));
    Sample r_chord{Plus|RS|B,{}};
    CHECK(menu.Update(Layout::Full,r_chord,0.2,true)); CHECK(r_chord.buttons==B);
    Sample both_sticks{LS|RS,{}};
    CHECK(!menu.Update(Layout::Full,both_sticks,0.3,true)); CHECK(both_sticks.buttons==(LS|RS));
  }
  MenuGesture full;
  Sample single{LS|Plus,{}}; CHECK(!full.Update(Layout::Full,single,0,false)); CHECK(single.buttons==(LS|Plus));
  Sample chord{LS|RS|B,{}}; CHECK(full.Update(Layout::Full,chord,0,false)); CHECK(chord.buttons==B);
  chord={LS|RS,{}}; CHECK(!full.Update(Layout::Full,chord,1,false));
}
void presets_and_ports()
{
  for(bool handheld:{false,true}) {
    std::array<bool,33> seen{};
    for(unsigned p=0;p<8;p++) {
      const unsigned id=NativeIdForPlayer(p,handheld);
      CHECK(id<seen.size()); CHECK(!seen[id]); seen[id]=true;
    }
  }
  CHECK(NativeIdForPlayer(0,true)==0x20); CHECK(NativeIdForPlayer(1,true)==0);
  CHECK(NativeIdForPlayer(0,false,5)==5); // native single-player selection
  CHECK(NativeIdForPlayer(1,false,5)==0); // Existing No1 must remain player two, not be pushed past a game's limit.
  CHECK(NativeIdForPlayer(2,false,5)==1);
  for(unsigned primary=0;primary<8;primary++) {
    std::array<bool,8> seen{};
    for(unsigned player=0;player<8;player++) {
      const auto id=NativeIdForPlayer(player,false,primary);
      CHECK(id<8); CHECK(!seen[id]); seen[id]=true;
    }
  }
  const std::vector<std::pair<const char*,Preset>> titles={
    {"SCES-02834",Preset::CrashBash},{"SCUS-94570",Preset::CrashBash},{"SCPS-45511",Preset::CrashBash},
    {"SCPS-10140",Preset::CrashBash},{"SCPS-91319",Preset::CrashBash},
    {"SLES-03181",Preset::HouseTrap},{"SLUS-01191",Preset::HouseTrap},{"SLPM-87034",Preset::HouseTrap},
    {"SLES-02896",Preset::TimeBusters},{"SLUS-01144",Preset::TimeBusters},
    {"SLES-03932",Preset::PinkPanther},{"SLUS-01451",Preset::PinkPanther},{"SLPM-87215",Preset::PinkPanther}};
  for(auto [serial,preset]:titles) CHECK(GamePreset(serial)==preset);
  CHECK(GamePreset("SCUS-94616")==Preset::Standard); // demo, not the retail preset
  CHECK(GamePreset("Crash Bash")==Preset::Standard); CHECK(GamePreset("")==Preset::Standard);
  for(auto layout:{Layout::Left,Layout::Right}) {
    CHECK(PresetShoulder(Preset::TimeBusters,layout,ZL)==L);
    CHECK(PresetShoulder(Preset::TimeBusters,layout,ZR)==R);
    CHECK(PresetShoulder(Preset::TimeBusters,layout,L)==ZL);
    CHECK(PresetShoulder(Preset::TimeBusters,layout,R)==ZR);
    for(auto preset:{Preset::Standard,Preset::CrashBash,Preset::HouseTrap,Preset::PinkPanther})
      for(uint64_t b:{uint64_t(L),uint64_t(R),uint64_t(ZL),uint64_t(ZR)}) CHECK(PresetShoulder(preset,layout,b)==b);
    // Time Busters aim + shoot + movement: no call/switch leakage.
    const uint64_t raw=layout==Layout::Left?(LSL|LSR|Left):(RSL|RSR|A);
    const auto sample=Normalize(layout,raw,layout==Layout::Left?std::array<float,4>{0,-1,0,0}:std::array<float,4>{0,0,0,1});
    CHECK((sample.buttons&(L|R|B|Right))==(L|R|B|Right)); CHECK(!(sample.buttons&(ZL|ZR)));
  }
  CHECK(PresetShoulder(Preset::TimeBusters,Layout::Full,L)==L);
  // Check real PS1 slot order rather than using temporary connection indices.
  CHECK(PlayerForSlot(0,false,false,2)==0); CHECK(PlayerForSlot(1,false,false,2)==1);
  CHECK(PlayerForSlot(2,false,false,8)==-1);
  const std::array<unsigned,8> both={0,2,3,4,1,5,6,7};
  for(unsigned i=0;i<8;i++) CHECK(PlayerForSlot(both[i],true,true,8)==int(i));
  for(unsigned limit=1;limit<=8;limit++) for(bool p1:{false,true}) for(bool p2:{false,true}) {
    std::array<bool,8> seen{}; unsigned active=0;
    for(unsigned slot=0;slot<8;slot++) if(int p=PlayerForSlot(slot,p1,p2,limit);p>=0) {
      CHECK(unsigned(p)<limit); CHECK(!seen[p]); seen[p]=true; active++;
    }
    CHECK(active<=limit);
  }
  CHECK(PlayerForSlot(1,true,false,4)==-1); // Crash Bash uses only 1A..1D
}
void single_joycon_ui_shoulders()
{
  // Style classification: strictly single Joy-Con Left or Right (no full/dual/handheld/gc overlap).
  CHECK(!IsSingleHorizontalJoyConStyle(0));
  CHECK(!IsSingleHorizontalJoyConStyle(StyleFullKey));
  CHECK(!IsSingleHorizontalJoyConStyle(StyleHandheld));
  CHECK(!IsSingleHorizontalJoyConStyle(StyleJoyDual));
  CHECK(!IsSingleHorizontalJoyConStyle(StyleGc));
  CHECK(IsSingleHorizontalJoyConStyle(StyleJoyLeft));
  CHECK(IsSingleHorizontalJoyConStyle(StyleJoyRight));
  CHECK(!IsSingleHorizontalJoyConStyle(StyleJoyDual | StyleJoyLeft));
  CHECK(!IsSingleHorizontalJoyConStyle(StyleFullKey | StyleJoyRight));

  // Left single horizontal Joy-Con: rail LSL -> L, LSR -> R; corner L/ZL and right rails ignored.
  CHECK(UiShoulders(Layout::Left, true, LSL, L) == L);
  CHECK(UiShoulders(Layout::Left, true, LSR, R) == R);
  CHECK(UiShoulders(Layout::Left, true, LSL | LSR, L | R) == (L | R));
  CHECK(UiShoulders(Layout::Left, true, L | ZL, ZL | ZR) == 0);
  CHECK(UiShoulders(Layout::Left, true, RSL | RSR, 0) == 0);
  CHECK(UiShoulders(Layout::Left, true, LSL | L | ZL, L | ZL | ZR) == L);

  // Right single horizontal Joy-Con: rail RSL -> L, RSR -> R; corner R/ZR and left rails ignored.
  CHECK(UiShoulders(Layout::Right, true, RSL, L) == L);
  CHECK(UiShoulders(Layout::Right, true, RSR, R) == R);
  CHECK(UiShoulders(Layout::Right, true, RSL | RSR, L | R) == (L | R));
  CHECK(UiShoulders(Layout::Right, true, R | ZR, ZL | ZR) == 0);
  CHECK(UiShoulders(Layout::Right, true, LSL | LSR, 0) == 0);
  CHECK(UiShoulders(Layout::Right, true, RSR | R | ZR, R | ZL | ZR) == R);

  // Single-half NpadJoyDual (layout stays Full, is_single_joycon == true): either half's SL/SR -> L/R; corner L/R ignored.
  CHECK(UiShoulders(Layout::Full, true, LSL, LSL) == L);
  CHECK(UiShoulders(Layout::Full, true, LSR, LSR) == R);
  CHECK(UiShoulders(Layout::Full, true, RSL, RSL) == L);
  CHECK(UiShoulders(Layout::Full, true, RSR, RSR) == R);
  CHECK(UiShoulders(Layout::Full, true, LSL | RSR, LSL | RSR) == (L | R));
  CHECK(UiShoulders(Layout::Full, true, L | R, L | R) == 0);

  // Full controllers (Pro, Handheld, paired Joy-Con): L/R unchanged; SL/SR ignored.
  CHECK(UiShoulders(Layout::Full, false, L, L) == L);
  CHECK(UiShoulders(Layout::Full, false, R, R) == R);
  CHECK(UiShoulders(Layout::Full, false, L | R, L | R) == (L | R));
  CHECK(UiShoulders(Layout::Full, false, LSL | LSR | RSL | RSR, LSL | LSR | RSL | RSR) == 0);
  CHECK(UiShoulders(Layout::Full, false, L | LSR, L | LSR) == L);
}
void preferences_and_records()
{
  for(auto layout:{Layout::Full,Layout::Left,Layout::Right}) for(unsigned mask=0;mask<16;mask++) {
    const bool g=mask&1,gl=mask&2,b=mask&4,bl=mask&8;
    const auto result=SelectPreference(layout,g,gl,b,bl);
    if(g) CHECK(result==Preference::Game);
    else if(layout==Layout::Full&&gl) CHECK(result==Preference::GameLegacy);
    else if(b) CHECK(result==Preference::Global);
    else if(layout==Layout::Full&&bl) CHECK(result==Preference::GlobalLegacy);
    else CHECK(result==Preference::Automatic);
  }
  CSimpleIniA ini(true,true);
  ini.SetValue("SwitchPlayer2Left","Cross","P1/X");
  ini.SetValue("SwitchPlayer2Right","Cross",""); // explicit unbound is not inheritance
  ini.SetValue("Shortcut","Version","1");
  const std::string path="sdmc:/switch/ROMs/日本語/Final Fantasy IX (Disc Set).m3u";
  ini.SetValue("Shortcut","Path",path.c_str());
  std::string bytes; CHECK(ini.Save(bytes)==SI_OK);
  CSimpleIniA restarted(true,true); CHECK(restarted.LoadData(bytes)==SI_OK);
  CHECK(std::string(restarted.GetValue("SwitchPlayer2Left","Cross"))=="P1/X");
  CHECK(std::string(restarted.GetValue("SwitchPlayer2Right","Cross"))=="");
  CHECK(restarted.GetValue("SwitchPlayer2Full","Cross")==nullptr);
  CHECK(std::string(restarted.GetValue("Shortcut","Path"))==path);
  CHECK(SwitchShortcuts::ValidPathText(path,768));
  CHECK(!SwitchShortcuts::ValidPathText("game\nnext",768));
  CHECK(!SwitchShortcuts::ValidPathText(std::string_view("game\0next",9),768));
  CHECK(!SwitchShortcuts::ValidPathText(std::string(768,'x'),768));
  CHECK(SwitchShortcuts::ValidKey(std::string(64,'a')));
  CHECK(!SwitchShortcuts::ValidKey(std::string(64,'A')));
  CHECK(!SwitchShortcuts::ValidKey("../../settings.ini"));
  CHECK(SwitchShortcuts::Identity(path,"SLUS-01234")==SwitchShortcuts::Identity("moved.m3u","SLUS-01234"));
  CHECK(SwitchShortcuts::Identity(path,"")!=SwitchShortcuts::Identity("moved.m3u",""));
  CHECK(SwitchShortcuts::ValidTitle("Pink Panther"));
  CHECK(SwitchShortcuts::ValidTitle("日本語"));
  CHECK(SwitchShortcuts::ValidTitle(std::string(511,'x')));
  CHECK(!SwitchShortcuts::ValidTitle(std::string(512,'x')));
  CHECK(!SwitchShortcuts::ValidTitle(""));
  CHECK(!SwitchShortcuts::ValidTitle("   "));
  CHECK(!SwitchShortcuts::ValidTitle("game\nnext"));
  CHECK(!SwitchShortcuts::ValidTitle(std::string_view("game\0next",9)));
  const std::string launch_args=std::string(SwitchShortcuts::InstallationPath)+" --game-key \""+std::string(64,'a')+"\"";
  const std::string record=std::string(SwitchShortcuts::InstallationPath)+std::string(1,'\0')+launch_args+std::string(1,'\0');
  char nro[768]{},args[2048]{};
  CHECK(fwdParseLaunchConfig(record.data(),record.size(),nro,sizeof(nro),args,sizeof(args)));
  CHECK(std::string(nro)==SwitchShortcuts::InstallationPath); CHECK(args==launch_args);
  CHECK(!fwdParseLaunchConfig(record.data(),record.size(),nro,4,args,sizeof(args)));
  CHECK(!fwdParseLaunchConfig(record.data(),record.size(),nro,sizeof(nro),args,4));
  // No truncated record may be accepted, including one with an intact path.
  for(size_t n=0;n<record.size();n++) CHECK(!fwdParseLaunchConfig(record.data(),n,nro,sizeof(nro),args,sizeof(args)));
  const std::string trailing=record+"extra";
  CHECK(!fwdParseLaunchConfig(trailing.data(),trailing.size(),nro,sizeof(nro),args,sizeof(args)));
  const char empty_args[]="x\0\0";
  CHECK(!fwdParseLaunchConfig(empty_args,3,nro,sizeof(nro),args,sizeof(args)));
}
int main()
{
  try {orientation();transitions();presets_and_ports();single_joycon_ui_shoulders();preferences_and_records();}
  catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
  std::cout<<"PASS "<<checks<<" checks: orientation, simultaneous controls, release barrier, menu, presets, ports, preferences, INI round-trip and shortcut paths.\n";
}
