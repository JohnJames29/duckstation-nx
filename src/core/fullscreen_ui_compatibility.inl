// SPDX-License-Identifier: GPL-3.0-or-later
static void OpenNXCompatibility()
{
  ImGuiFullscreen::ChoiceDialogOptions options = {{"Scan All Games",false},{"Analyze individual game",false},
    {"Download verified compatibility profiles",false},{"Advanced executable comparison",false},
    {"Compatibility status and coverage",false},{"Configure trusted manifest",false}};
  ImGuiFullscreen::OpenChoiceDialog("Compatibility",false,std::move(options),[](s32 index,const std::string&,bool) {
    ImGuiFullscreen::CloseChoiceDialog();
    if(index<0) return;
    if(index==4) { FullscreenUI::OpenAchievementSupportReport(); return; }
    if(System::IsValidOrInitializing()) {
      ImGuiFullscreen::OpenInfoMessageDialog("Compatibility","Close the game before starting analysis.");
      return;
    }
    if(index==1) {
      std::vector<std::string> paths;
      ImGuiFullscreen::ChoiceDialogOptions games;
      {
        auto lock=GameList::GetLock();
        for(u32 i=0;i<GameList::GetEntryCount();++i) {
          const auto* e=GameList::GetEntryByIndex(i);
          if(!e->IsDisc() && e->type!=GameList::EntryType::Playlist)continue;
          paths.push_back(e->path);
          games.emplace_back(e->title+"  ["+e->serial+"]   "+std::string(Path::GetFileName(e->path)),false);
        }
      }
      if(paths.empty()) { ImGuiFullscreen::OpenInfoMessageDialog("Compatibility","Add games to the library first."); return; }
      ImGuiFullscreen::OpenChoiceDialog("Analyze individual game",false,std::move(games),
        [paths=std::move(paths)](s32 i,const std::string&,bool) {
          ImGuiFullscreen::CloseChoiceDialog();
          if(i>=0 && static_cast<size_t>(i)<paths.size())
            Host::RunOnCPUThread([path=paths[i]] {Host::RefreshAchievementSupportAsync(path,true);});
        });
    } else if(index==5) {
      SwkbdConfig keyboard{};
      if(R_FAILED(swkbdCreate(&keyboard,0)))return;
      swkbdConfigMakePresetDefault(&keyboard);
      swkbdConfigSetHeaderText(&keyboard,"Trusted compatibility manifest");
      swkbdConfigSetGuideText(&keyboard,"HTTPS URL followed by #sha256= and the publisher's digest. Clear to disable.");
      const auto old=Host::GetBaseStringSettingValue("Cheevos","CompatibilitySource");
      swkbdConfigSetInitialText(&keyboard,old.c_str());
      swkbdConfigSetStringLenMin(&keyboard,0);
      swkbdConfigSetStringLenMax(&keyboard,512);
      char value[2049]{};
      const Result result=swkbdShow(&keyboard,value,sizeof(value));
      swkbdClose(&keyboard);
      SwitchInputSource::RequestInputReset();
      if(R_FAILED(result))return;
      if(value[0] && !NXCompatibility::ParseSource(value)) {
        ImGuiFullscreen::OpenInfoMessageDialog("Compatibility","Use an HTTPS URL followed by #sha256= and 64 lowercase hexadecimal digits.");
        return;
      }
      Host::SetBaseStringSettingValue("Cheevos","CompatibilitySource",value);
      Host::CommitBaseSettingChanges();
    } else {
      Host::RunOnCPUThread([index] {Host::RefreshAchievementSupportAsync({},index==3,index==2);});
    }
  });
}
