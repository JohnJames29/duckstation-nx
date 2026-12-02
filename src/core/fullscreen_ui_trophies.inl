// SPDX-License-Identifier: GPL-3.0-or-later
// Included in the Switch dashboard namespace. Collection reads never touch the live RA client.
std::future<NXTrophies::Collection> s_trophy_read;
NXTrophies::Collection s_trophy_collection;
std::string s_trophy_account, s_requested_account;
bool s_trophy_local = true, s_trophy_unofficial = false, s_trophy_refresh = true;
u32 s_trophy_game = 0;

void DrawTrophyCollection()
{
  const auto account = Host::GetBaseStringSettingValue("Cheevos","Username");
  if (account.empty() && !s_trophy_local) {s_trophy_local=true;s_trophy_game=0;s_trophy_refresh=true;}
  const std::string requested = s_trophy_unofficial ? "variant" : s_trophy_local ? "local" : "account/"+account;
  if (s_trophy_read.valid() && s_trophy_read.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    auto collection = s_trophy_read.get();
    if (s_requested_account == requested) {
      s_trophy_collection = std::move(collection);
      s_trophy_account = requested;
    }
  }
  if (!s_trophy_read.valid() && (s_trophy_refresh || requested != s_trophy_account)) {
    s_trophy_refresh = false;
    s_requested_account = requested;
    s_trophy_read = std::async(std::launch::async, NXTrophies::ReadCollection, EmuFolders::DataRoot, s_trophy_local ? std::string() : account, s_trophy_unofficial);
  }
  if (Control("local","Local offline",228,122,170,37,s_trophy_local && !s_trophy_unofficial)) {
    s_trophy_local=true;s_trophy_unofficial=false;s_trophy_game=0;s_trophy_refresh=true;
  }
  if (Control("account","Verified account",410,122,200,37,!s_trophy_local,!account.empty())) {
    s_trophy_local=false;s_trophy_unofficial=false;s_trophy_game=0;s_trophy_refresh=true;
  }
  if(Control("variants","Unofficial local",625,122,195,37,s_trophy_unofficial)) {
    s_trophy_unofficial=true;s_trophy_local=true;s_trophy_game=0;s_trophy_refresh=true;
  }
  if(Control("ra-configuration","RetroAchievements",1005,122,226,37)) {
    SwitchToSettings();
    s_settings_page=SettingsPage::Achievements;QueueResetFocus();
    return;
  }
  if(s_trophy_read.valid()||requested!=s_trophy_account) {
    Label(229,185,900,20,"Loading trophy collections...",UIDisabledColor);return;
  }
  const auto& collection=s_trophy_collection;
  ImGui::SetCursorScreenPos(Point(228,180));
  ImGui::BeginChild("Trophy collections",Point(1007,448),0,ImGuiWindowFlags_NavFlattened);
  ImGui::PushFont(g_large_font);
  if(s_trophy_game) {
    const size_t selected=s_trophy_game-1;
    if(ImGui::Button("Back to collections"))s_trophy_game=0;
    if(selected<collection.games.size()) {
      const auto& g=collection.games[selected];
      ImGui::TextUnformatted(g.title.c_str());
      ImGui::Text("%u / %u core achievements   %s",g.Earned(),g.required,
        g.Complete(true)?"Hardcore mastery":g.Complete()?"Casual completion":"");
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(g.trophies.size()));
      while (clipper.Step()) for(int index=clipper.DisplayStart;index<clipper.DisplayEnd;index++) {
        const auto& t=g.trophies[index];
        const auto tier=NXTrophies::Classify(t.points);
        ImGui::PushID(static_cast<int>(t.id));
        const std::string row=t.earned?fmt::format(ICON_FA_TROPHY "  {}   {}   ({} pts)",NXTrophies::Names[static_cast<u8>(tier)],t.title,t.points):
          fmt::format(ICON_FA_LOCK "  Hidden trophy   ({} pts)",t.points);
        if(t.badge_path.empty()) ImGui::Dummy(Point(28,28));
        else ImGui::Image(GetCachedTextureAsync(t.badge_path.c_str()),Point(28,28));
        ImGui::SameLine();
        if(ImGui::Selectable(row.c_str(),false,0,Point(0,28))) {
          if(!t.earned)ImGuiFullscreen::OpenInfoMessageDialog("Hidden trophy","Earn this achievement to reveal its name, description and badge.");
          else {
            std::string description=t.description;
            description+=fmt::format("\n\n{} points   |   {}",t.points,s_trophy_unofficial?"Unofficial local profile":s_trophy_local?"Local offline":t.hardcore?"Verified Hardcore":"Verified Casual");
            // rcheevos supplies 100 when rarity is absent. Omit that ambiguous sentinel.
            if(t.rarity>0 && t.rarity<100) description+=fmt::format("\nRarity: {:.2f}%",t.rarity);
            ImGuiFullscreen::OpenInfoMessageDialog(t.title,std::move(description));
          }
        }
        ImGui::PopID();
      }
    }
  } else {
    for(int i=3;i>=0;--i) {
      if(i!=3)ImGui::SameLine(0,LayoutScale(40));
      const ImVec4 metals[]={ImVec4(.65f,.36f,.18f,1),ImVec4(.52f,.57f,.64f,1),ImVec4(.78f,.57f,.13f,1),ImVec4(.31f,.66f,.74f,1)};
      ImGui::TextColored(metals[i],ICON_FA_TROPHY);
      ImGui::SameLine();
      ImGui::Text("%s  %u",NXTrophies::Names[i],collection.counts[i]);
    }
    ImGui::Spacing();
    ImGui::Text("Level %llu     %llu / 100 XP",static_cast<unsigned long long>(1+collection.xp/100),
                static_cast<unsigned long long>(collection.xp%100));
    ImGui::ProgressBar(static_cast<float>(collection.xp%100)/100.f,Point(380,8),"");
    ImGui::Spacing();
    if(!collection.recent.empty()) {
      ImGui::TextUnformatted("Recently earned");
      for(size_t i=0;i<std::min<size_t>(5,collection.recent.size());++i) {
        const auto& t=collection.recent[i];
        ImGui::TextWrapped("%s   %s   |   %s",NXTrophies::Names[static_cast<u8>(t.tier)],t.title.c_str(),t.game.c_str());
      }
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Game collections");
    if(collection.games.empty())
      ImGui::TextWrapped("%s",s_trophy_unofficial?"Scan a version with a validated compatibility profile to see its trophies here.":s_trophy_local?"Download a game set in RetroAchievements to see its local trophies here.":
                                              "Load a supported game while signed in to read its verified unlock history.");
    for(const auto& g:collection.games) {
      const u32 earned=g.Earned();
      std::string row=fmt::format("{}   {} / {}  ({:.0f}%)   {}",g.title,earned,g.required,
        g.required?100.0*earned/g.required:0.0,g.Complete(true)?"Hardcore mastery":g.Complete()?"Casual completion":"");
      if (!g.required) row=g.title+"   No published core achievements";
      ImGui::PushID(static_cast<int>(&g-collection.games.data()));
      if(ImGui::Selectable(row.c_str()))s_trophy_game=static_cast<u32>(&g-collection.games.data())+1;
      ImGui::PopID();
    }
  }
  ImGui::PopFont();
  ImGui::EndChild();
}
