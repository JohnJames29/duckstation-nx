// SPDX-License-Identifier: GPL-3.0-or-later
// Switch dashboard, drawn inside the existing fullscreen ImGui frame.
namespace FullscreenUI {
namespace {
enum class DashboardPage { Home, Library, Recents, Settings, Achievements };
DashboardPage s_dashboard_page = DashboardPage::Home;
constexpr const char* page_names[] = {"Home", "Library", "Recents", "Settings", "Achievements"};
constexpr const char* page_icons[] = {ICON_FA_HOME, ICON_FA_GAMEPAD, ICON_FA_CLOCK, ICON_FA_COG, ICON_FA_TROPHY};
constexpr const char* filter_names[] = {"All Games", "Favorites", "Recently Played", "Single-player only",
  "2 players", "3 players", "4 players", "5 or more players", "Matches connected players"};
constexpr const char* sort_names[] = {"Type", "Serial", "Title", "File Title", "Time Played", "Last Played",
                                      "File Size", "Uncompressed Size"};
constexpr ImU32 stripe_colors[] = {IM_COL32(226, 0, 48, 255), IM_COL32(255, 187, 0, 255),
  IM_COL32(0, 157, 146, 255), IM_COL32(0, 100, 178, 255)};
std::string s_search, s_selected_path, s_collection;
std::vector<std::string> s_favorites, s_collection_paths;
std::vector<const GameList::Entry*> s_visible, s_recent, s_starred;
u64 s_index_revision = ~u64(0);
int s_filter = 0, s_previous_controller_count = -1;
bool s_index_dirty = true, s_dashboard_initialized = false;
bool s_focus_sidebar = true, s_enter_content = false;

extern bool s_trophy_refresh;
void DashboardPageTo(DashboardPage page)
{
  if (page == DashboardPage::Home)
    SwitchToLanding();
  else
    SwitchToGameList();
  if (page == DashboardPage::Achievements) s_trophy_refresh = true;
  s_dashboard_page = page;
  s_focus_sidebar = true;
  s_enter_content = false;
  s_index_dirty = true;
}

void OpenLibrarySetup()
{
  SwitchToGameList();
  s_current_main_window = MainWindowType::GameListSettings;
}

void OpenDashboardOptions()
{
  ImGuiFullscreen::ChoiceDialogOptions options = {{"Start Game / BIOS", false}, {"Library Settings", false},
    {"Connect Controllers", false}, {"Resume Last Session", false}, {"About DuckStation", false}, {"Exit", false}};
  OpenChoiceDialog("Options", false, std::move(options), [](s32 i, const std::string&, bool) {
    CloseChoiceDialog();
    switch (i) {
      case 0: s_current_main_window = MainWindowType::StartGame; QueueResetFocus(); break;
      case 1: OpenLibrarySetup(); break;
      case 2: Host::RunOnCPUThread([] { SwitchInputSource::ConnectControllers(true); }); break;
      case 3: DoResume(); break;
      case 4: OpenAboutWindow(); break;
      case 5: s_current_main_window = MainWindowType::Exit; QueueResetFocus(); break;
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

// Coordinates are in the reference layout's 1280 x 720 handheld space.
ImVec2 Point(float x, float y) { return LayoutScale(x, y); }
ImU32 Ink(const ImVec4& color) { return ImGui::GetColorU32(color); }
void Label(float x, float y, float width, float size, const char* text, ImVec4 color, bool wrap = false)
{
  auto* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = Point(x, y);
  dl->PushClipRect(p, Point(x + width, y + size * (wrap ? 2.55f : 1.4f)), true);
  dl->AddText(g_large_font, LayoutScale(size), p, Ink(color), text, nullptr, wrap ? LayoutScale(width) : 0.0f);
  dl->PopClipRect();
}

void Panel(float x, float y, float w, float h)
{
  auto* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(Point(x,y), Point(x+w,y+h), Ink(UIPrimaryColor), LayoutScale(7));
  dl->AddRect(Point(x,y), Point(x+w,y+h), Ink(UIBackgroundLineColor), LayoutScale(7));
}

void FocusDashboardItem()
{
  ImGui::FocusWindow(ImGui::GetCurrentWindow());
  ImGui::SetFocusID(ImGui::GetItemID(),ImGui::GetCurrentWindow());
  ImGui::NavMoveRequestCancel();
}

bool Control(const char* id, const char* text, float x, float y, float w, float h, bool primary = false,
             bool enabled = true)
{
  ImGui::SetCursorScreenPos(Point(x,y));
  ImGui::PushID(id);
  ImGui::BeginDisabled(!enabled);
  ImGui::PushStyleColor(ImGuiCol_Button, primary ? UISecondaryStrongColor : UISecondaryColor);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, UIPrimaryLightColor);
  const bool clicked = ImGui::Button("##action", Point(w,h));
  if(s_enter_content && enabled && (s_dashboard_page!=DashboardPage::Library && s_dashboard_page!=DashboardPage::Recents)) {
    FocusDashboardItem();
    s_enter_content=false;
  }
  const bool focused = ImGui::IsItemFocused();
  ImGui::PopStyleColor(2);
  ImGui::EndDisabled();
  ImGui::PopID();
  if (focused)
    ImGui::GetWindowDrawList()->AddRect(Point(x,y),Point(x+w,y+h),Ink(UITextHighlightColor),LayoutScale(5),0,LayoutScale(2));
  Label(x+12,y+(h-19)*0.5f,w-18,19,text,enabled ? (primary ? ImVec4(1,1,1,1) : UIPrimaryTextColor) : UIDisabledColor);
  return clicked;
}

void Symbol(ImDrawList* dl, int shape, float x, float y, float r, ImU32 col, float stroke)
{
  const float t = LayoutScale(stroke);
  switch (shape) {
    case 0: dl->AddTriangle(Point(x,y-r),Point(x+r,y+r*0.75f),Point(x-r,y+r*0.75f),col,t); break;
    case 1: dl->AddCircle(Point(x,y),LayoutScale(r),col,32,t); break;
    case 2: dl->AddLine(Point(x-r,y-r),Point(x+r,y+r),col,t); dl->AddLine(Point(x-r,y+r),Point(x+r,y-r),col,t); break;
    case 3: dl->AddRect(Point(x-r,y-r),Point(x+r,y+r),col,0,0,t); break;
  }
}

void Stripes(ImDrawList* dl, float x, float top, float h)
{
  for (int i=0; i<4; i++, x+=16)
    dl->AddQuadFilled(Point(x+0.6f*h,top),Point(x+16+0.6f*h,top),Point(x+16,top+h),Point(x,top+h),stripe_colors[i]);
}

void DrawChrome()
{
  auto* dl = ImGui::GetWindowDrawList();
  const bool anniversary = s_theme == NXTheme::Anniversary;
  dl->AddImage(s_app_icon_texture.get(), Point(20,9), Point(65,55));
  Label(73,8,155,25,"DuckStation",UIBackgroundTextColor);
  Label(74,36,160,15,"PlayStation Emulator",UIDisabledColor);
  for (int i=0;i<4;i++)
    Symbol(dl,i,(anniversary?990.f:1097.f)+47*i,28,12,Ink(UIDisabledColor),2.4f);
  if (anniversary) Stripes(dl,1174,0,60);
  constexpr float coords[][2]={{55,485},{124,540},{55,598},{131,619}};
  for (int i=0;i<4;i++) {
    ImVec4 color=UIBackgroundTextColor;
    color.w=s_animate_symbols ? 0.085f+0.040f*std::sin(static_cast<float>(ImGui::GetTime())*(0.79f+i*0.04f)+i*1.7f) : 0.09f;
    Symbol(dl,i,coords[i][0],coords[i][1],i==2?18:24,Ink(color),5);
  }
  if (anniversary) {
    Label(37,510,118,34,"30th",UIDisabledColor);
    Label(37,545,122,18,"Anniversary",UIDisabledColor);
  }
  for (int i=0;i<5;i++) {
    const float y=91+i*51;
    const bool active = i==static_cast<int>(s_dashboard_page);
    ImGui::SetCursorScreenPos(Point(11,y));
    ImGui::PushStyleColor(ImGuiCol_Button, active ? (anniversary ? UIPrimaryColor : UIBackgroundHighlightColor) : UIBackgroundColor);
    bool clicked=ImGui::Button(page_names[i],Point(180,42)); // labels drawn below for consistent icon alignment
    ImGui::PopStyleColor();
    if(active && s_focus_sidebar) {
      FocusDashboardItem();s_focus_sidebar=false;
    }
    if(ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight,false) ||
       ImGui::IsKeyPressed(ImGuiKey_RightArrow,false))) {
      if(!active) DashboardPageTo(static_cast<DashboardPage>(i));
      s_focus_sidebar=false;s_enter_content=true;
    }
    const bool focus=ImGui::IsItemFocused() || (!IsGamepadInputSource() && ImGui::IsItemHovered());
    dl->AddRectFilled(Point(11,y),Point(191,y+42),Ink(active ? (anniversary ? UIPrimaryColor : UIBackgroundHighlightColor) : UIBackgroundColor),LayoutScale(6));
    if (focus) dl->AddRect(Point(11,y),Point(191,y+42),Ink(UITextHighlightColor),LayoutScale(6),0,LayoutScale(2));
    if (active) {
      for (int j=0;j<4;j++)
        dl->AddRectFilled(Point(12,y+1+j*10),Point(17,y+11+j*10),anniversary ? stripe_colors[j] : Ink(UISecondaryStrongColor));
    }
    Label(29,y+8,33,23,page_icons[i],UIBackgroundTextColor);
    Label(76,y+9,113,20,page_names[i],UIBackgroundTextColor);
    if (clicked) DashboardPageTo(static_cast<DashboardPage>(i));
  }
}

void DrawDashboardFooter(bool home)
{
  auto* dl=ImGui::GetWindowDrawList();
  dl->AddLine(Point(0,661),Point(1280,661),Ink(UIBackgroundLineColor));
  float x=24;
  for (u32 p=0;p<SwitchInputSource::NUM_CONTROLLERS;p++) {
    const u32 style=SwitchInputSource::PhysicalStyle(p);
    if (!style) continue;
    const ImU32 color=Ink(UIBackgroundTextColor);
    if (style & HidNpadStyleTag_NpadHandheld)
      Label(x,671,44,30,ICON_PF_NINTENDO_SWITCH,UIBackgroundTextColor);
    else if (style & (HidNpadStyleTag_NpadJoyDual|HidNpadStyleTag_NpadJoyLeft|HidNpadStyleTag_NpadJoyRight)) {
      const bool dual=style & HidNpadStyleTag_NpadJoyDual;
      const bool left=style & HidNpadStyleTag_NpadJoyLeft;
      const int n=dual?2:1;
      for (int j=0;j<n;j++) {
        const float a=x+j*14;
        dl->AddRect(Point(a,676),Point(a+10,698),color,LayoutScale(4),0,LayoutScale(1.5f));
        dl->AddCircle(Point(a+5,(left||(dual&&j==0))?682:691),LayoutScale(2),color,8);
        dl->AddCircleFilled(Point(a+5,(left||(dual&&j==0))?691:682),LayoutScale(1.4f),color,8);
      }
    } else Label(x,671,40,31,ICON_FA_GAMEPAD,UIBackgroundTextColor);
    dl->AddCircleFilled(Point(x+31,697),LayoutScale(7),color);
    char num[2]={static_cast<char>('1'+p),0};
    Label(x+28,691,9,11,num,UIBackgroundColor);
    x+=54;
  }
  if (s_theme==NXTheme::Anniversary) Stripes(dl,1174,662,58);
  const float start=s_theme==NXTheme::Anniversary?686:762;
  Label(start,677,190,18,home ? ICON_PF_BUTTON_Y "  Search" : ICON_PF_BUTTON_Y "  Sort / Filter",UIBackgroundTextColor);
  Label(start+159,677,120,18,home ? ICON_PF_BUTTON_X "  Options" : ICON_PF_BUTTON_X "  View",UIBackgroundTextColor);
  Label(start+279,677,100,18,SmallString::from_format("{}  Back",CancelKeyIcon()).c_str(),UIBackgroundTextColor);
  Label(start+378,677,110,18,SmallString::from_format("{}  Confirm",ConfirmKeyIcon()).c_str(),UIBackgroundTextColor);
}

void OpenDashboardSearch()
{
  SwkbdConfig keyboard{};
  if (R_FAILED(swkbdCreate(&keyboard, 0))) { ShowToast("Search", "Keyboard unavailable."); return; }
  swkbdConfigMakePresetDefault(&keyboard);
  swkbdConfigSetHeaderText(&keyboard, "Search Library");
  swkbdConfigSetGuideText(&keyboard, "Enter a title or serial. Clear the field to show all games.");
  swkbdConfigSetInitialText(&keyboard, s_search.c_str());
  swkbdConfigSetStringLenMax(&keyboard, 95);
  char value[384]{};
  const Result result=swkbdShow(&keyboard,value,sizeof(value));
  swkbdClose(&keyboard);
  SwitchInputSource::RequestInputReset();
  if (R_SUCCEEDED(result)) {
    s_search=value;
    DashboardPageTo(DashboardPage::Library);
  }
}

void ManageCollections(const GameList::Entry* entry)
{
  auto names=Host::GetBaseStringListSetting("GameList","NXCollections");
  const std::string path=entry?entry->path:"";
  ImGuiFullscreen::ChoiceDialogOptions choices;
  choices.emplace_back(path.empty()?"All collections":"New collection",false);
  for (const auto& name:names) choices.emplace_back(name,false);
  OpenChoiceDialog("Collections",false,std::move(choices),[names=std::move(names),path](s32 i,const std::string&,bool) {
    CloseChoiceDialog();
    if(i<0) return;
    std::string name=i>0?names.at(i-1):"";
    if(path.empty()) {
      s_collection=name;
      s_collection_paths=Host::GetBaseStringListSetting("NXCollections",name.c_str());
    } else {
      if(name.empty()) {
        SwkbdConfig k{};
        if (R_FAILED(swkbdCreate(&k,0))) return;
        swkbdConfigMakePresetDefault(&k);
        swkbdConfigSetHeaderText(&k,"Collection name");
        swkbdConfigSetStringLenMax(&k,48);
        char value[196]{};
        auto result=swkbdShow(&k,value,sizeof(value));
        swkbdClose(&k);
        SwitchInputSource::RequestInputReset();
        if(R_FAILED(result)||!value[0]) return;
        name=value;
        if(name.find_first_of("[]=;#\r\n")!=std::string::npos) { ShowToast("Collection name","Choose a name without INI punctuation."); return; }
        Host::AddValueToBaseStringListSetting("GameList","NXCollections",name.c_str());
      }
      auto paths=Host::GetBaseStringListSetting("NXCollections",name.c_str());
      ToggleMembership("NXCollections",name.c_str(),path,paths);
      if(s_collection==name) s_collection_paths=paths;
      ShowToast(name,InList(paths,path)?"Game added":"Game removed");
    }
    s_index_dirty=true;
  });
}

void OpenDashboardFilter()
{
  ImGuiFullscreen::ChoiceDialogOptions choices;
  for (int i=0;i<static_cast<int>(std::size(filter_names));i++) choices.emplace_back(filter_names[i],s_filter==i);
  choices.emplace_back("Collections...",false);
  OpenChoiceDialog("Filter",false,std::move(choices),[](s32 i,const std::string&,bool){
    CloseChoiceDialog();
    if(i<0) return;
    if(i==static_cast<s32>(std::size(filter_names))) { ManageCollections(nullptr); return; }
    s_filter=i;
    s_collection.clear();
    s_index_dirty=true;
  });
}

void OpenDashboardSort()
{
  const int sort=Host::GetBaseIntSettingValue("Main","FullscreenUIGameSort",0);
  const bool reverse=Host::GetBaseBoolSettingValue("Main","FullscreenUIGameSortReverse",false);
  ImGuiFullscreen::ChoiceDialogOptions choices;
  for(int i=0;i<8;i++) choices.emplace_back(sort_names[i],sort==i);
  choices.emplace_back("Reverse order",reverse);
  OpenChoiceDialog("Sort",false,std::move(choices),[reverse](s32 i,const std::string&,bool){
    CloseChoiceDialog();
    if(i<0)return;
    if(i==8) Host::SetBaseBoolSettingValue("Main","FullscreenUIGameSortReverse",!reverse);
    else Host::SetBaseIntSettingValue("Main","FullscreenUIGameSort",i);
    SetSettingsChanged(nullptr);
    s_index_dirty=true;
  });
}

void DrawCover(const GameList::Entry* e, ImVec2 a, ImVec2 b)
{
  GPUTexture* tex=GetGameListCover(e);
  if(!tex) return;
  auto* dl=ImGui::GetWindowDrawList();
  // Keep every edge of the supplied artwork visible.
  const ImRect fit=CenterImage(ImRect(a,b), ImVec2(tex->GetWidth(),tex->GetHeight()));
  dl->AddRectFilled(a,b,Ink(UIPrimaryDarkColor),LayoutScale(5));
  dl->AddImageRounded(tex,fit.Min,fit.Max,{0,0},{1,1},IM_COL32_WHITE,LayoutScale(5));
}

std::string Metadata(const GameList::Entry& e)
{
  std::string result=e.genre;
  auto append=[&result](const std::string& value) {
    if(value.empty())return;
    if(!result.empty())result+="   |   ";
    result+=value;
  };
  if(e.release_date) append(fmt::format("{:%Y}",fmt::gmtime(static_cast<std::time_t>(e.release_date))));
  append(e.publisher.empty()?e.developer:e.publisher);
  return result;
}

void ResumeEntry(const GameList::Entry& e)
{
  if (Achievements::IsHardcoreModeActive()) { ShowToast("Resume","Hardcore mode is active."); return; }
  auto path=System::GetGameSaveStateFileName(e.serial,-1);
  if(e.serial.empty()||!FileSystem::FileExists(path.c_str())) { ShowToast("Resume","No resume state for this game."); return; }
  DoStartPath(e.path,std::move(path));
}

void DrawShelf(const char* id, const std::vector<const GameList::Entry*>& entries, float y, const char* empty)
{
  Label(246,y,900,21,id,UIBackgroundTextColor);
  ImGui::GetWindowDrawList()->AddRectFilled(Point(235,y+2),Point(241,y+21),Ink(UISecondaryStrongColor),LayoutScale(2));
  if(entries.empty()) { Label(246,y+53,940,17,empty,UIDisabledColor); return; }
  ImGui::SetCursorScreenPos(Point(239,y+29));
  ImGui::BeginChild(id,Point(1021,130),0,ImGuiWindowFlags_HorizontalScrollbar|ImGuiWindowFlags_NavFlattened);
  const float stride=LayoutScale(172);
  for (size_t i=0;i<entries.size();i++) {
    // Submit the visible covers and one navigation target on either side.
    float offset=i*stride;
    if(offset+2*stride<ImGui::GetScrollX()||offset>ImGui::GetScrollX()+ImGui::GetWindowWidth()+stride)continue;
    ImGui::SetCursorPos({offset,LayoutScale(3)});
    const auto* e=entries[i];
    ImGui::PushID(e->path.c_str());
    ImVec2 p=ImGui::GetCursorScreenPos(),size=Point(159,117);
    if(ImGui::Button("##game",size)) {
      s_selected_path=e->path;
      DashboardPageTo(DashboardPage::Library);
      s_search.clear(); s_filter=0; s_collection.clear();
    }
    DrawCover(e,p,p+size);
    if(ImGui::IsItemFocused() || ImGui::IsItemHovered())
      ImGui::GetWindowDrawList()->AddRect(p,p+size,Ink(UITextHighlightColor),LayoutScale(4),0,LayoutScale(3));
    ImGui::PopID();
  }
  ImGui::SetCursorPosX(std::max(0.f,entries.size()*stride-LayoutScale(10)));
  ImGui::Dummy({1,1});
  ImGui::EndChild();
}

void DrawDashboardHome()
{
  Panel(239,75,1020,243);
  if(!s_recent.empty()) {
    auto& e=*s_recent.front();
    DrawCover(&e,Point(259,94),Point(478,300));
    Label(508,112,730,33,e.title.c_str(),UIPrimaryTextColor);
    Label(508,159,720,17,Metadata(e).c_str(),UIDisabledColor);
    const bool can_resume=!e.serial.empty();
    if(Control("resume","  " ICON_FA_PLAY "   Resume",508,201,164,42,true,can_resume)) ResumeEntry(e);
    if(Control("play",ICON_FA_PLAY "   Play",692,201,160,42)) DoStartPath(e.path);
    Label(508,270,720,17,SmallString::from_format("PS1     {}      {}",
      Settings::GetDiscRegionDisplayName(e.region),GameList::FormatTimespan(e.total_played_time)).c_str(),UIDisabledColor);
  } else {
    Label(269,109,940,31,"Welcome to DuckStation",UIPrimaryTextColor);
    Label(270,163,922,20,"Your most recently played game will appear here.",UIDisabledColor);
    if(Control("library","Open Library",270,225,186,44,true)) DashboardPageTo(DashboardPage::Library);
    if(Control("add","Library Settings",476,225,190,44)) OpenLibrarySetup();
  }
  DrawShelf("Recently Played",s_recent,335,"Play a game to start your history.");
  DrawShelf("Favorites",s_starred,506,"Choose Add to Favorites in the library.");
}

void DrawGameDetails(const GameList::Entry& e)
{
  DrawCover(&e,Point(1021,82),Point(1237,264));
  Label(1006,276,250,e.title.size()>38?19:23,e.title.c_str(),UIPrimaryTextColor,true);
  Label(1006,337,248,15,Metadata(e).c_str(),UIDisabledColor);
  Label(1006,363,248,15,SmallString::from_format("PS1   {}   {}",Settings::GetDiscRegionDisplayName(e.region),
    GameList::FormatTimespan(e.total_played_time)).c_str(),UIDisabledColor);
  if(Control("play",ICON_FA_PLAY "    Play",1005,395,246,34,true)) DoStartPath(e.path);
  if(Control("resume",ICON_FA_PLAY "    Resume",1005,437,246,34)) ResumeEntry(e);
  if(Control("settings",ICON_FA_COG "    Game Settings",1005,479,246,34,false,!e.serial.empty())) SwitchToGameSettings(&e);
  if(Control("favorite",InList(s_favorites,e.path)?ICON_FA_STAR "    Remove Favorite":ICON_FA_STAR "    Add to Favorites",
    1005,521,246,34)) ToggleMembership("GameList","NXFavorites",e.path,s_favorites);
  if(Control("shortcut",ICON_FA_HOME "    Create HOME Shortcut",1005,563,246,34))
    OpenSwitchShortcut(e.path,e.serial,e.title,GameList::GetCoverImagePathForEntry(&e));
  if(Control("more","More options",1005,605,143,29)) HandleGameListOptions(&e);
  if(Control("collect",ICON_FA_FOLDER_PLUS,1160,605,90,29))ManageCollections(&e);
}

void DrawDashboardLibrary(bool recents)
{
  Panel(201,62,776,587);
  Panel(984,62,281,587);
  Label(218,78,730,27,recents?"Recents":"Library",UIPrimaryTextColor);
  const bool grid=s_game_list_view==GameListView::Grid;
  if(Control("grid",ICON_FA_BORDER_ALL,219,120,43,34,grid))s_game_list_view=GameListView::Grid;
  if(Control("list",ICON_FA_LIST,264,120,43,34,!grid))s_game_list_view=GameListView::List;
  if(!recents) {
    const int sort=std::clamp(Host::GetBaseIntSettingValue("Main","FullscreenUIGameSort",0),0,7);
    if(Control("sort",SmallString::from_format("Sort: {}",sort_names[sort]).c_str(),327,120,183,34))OpenDashboardSort();
    if(Control("filter",s_collection.empty()?filter_names[s_filter]:s_collection.c_str(),525,120,199,34))OpenDashboardFilter();
    if(Control("search",s_search.empty()?ICON_FA_SEARCH " Search Library":s_search.c_str(),739,120,226,34))OpenDashboardSearch();
  }
  const auto& entries=recents?s_recent:s_visible;
  if(entries.empty()) {
    Label(225,215,730,23,recents?"No recently played games":"No games to display",UIPrimaryTextColor);
    if(Control("manage","Library Settings",225,271,195,40,true))OpenLibrarySetup();
    if(!recents && Control("reset","Clear search and filters",435,271,247,40)) {s_search.clear();s_filter=0;s_collection.clear();s_index_dirty=true;}
    return;
  }
  ImGui::SetCursorScreenPos(Point(216,177));
  ImGui::BeginChild(recents?"recent-games":"library-games",Point(750,462),0,ImGuiWindowFlags_NavFlattened);
  const int cols=grid?5:1;
  const float width=grid?(ImGui::GetContentRegionAvail().x-LayoutScale(10)*(cols-1))/cols:ImGui::GetContentRegionAvail().x;
  const float h=LayoutScale(grid?151:53);
  const float row_height=h+ImGui::GetStyle().ItemSpacing.y;
  ImGuiListClipper clip;
  clip.Begin(static_cast<int>((entries.size()+cols-1)/cols),row_height);
  while(clip.Step()) {
    for(int row=clip.DisplayStart; row<clip.DisplayEnd;row++) {
      for(int c=0;c<cols;c++) {
        size_t index=static_cast<size_t>(row)*cols+c;
        if(index>=entries.size())break;
        if(c) ImGui::SameLine(0,LayoutScale(10));
        const auto* e=entries[index];
        ImGui::PushID(e->path.c_str());
        const ImVec2 p=ImGui::GetCursorScreenPos();
        const bool clicked=ImGui::Button("##game",{width,h});
        if(s_enter_content) {FocusDashboardItem();s_enter_content=false;}
        if(ImGui::IsItemFocused()||(!IsGamepadInputSource() && ImGui::IsItemHovered())||clicked) s_selected_path=e->path;
        auto* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p,p+ImVec2(width,h),Ink(UIPrimaryColor));
        const ImVec2 art=grid?ImVec2(width,LayoutScale(114)):Point(53,51);
        DrawCover(e,p,p+art);
        const ImVec2 title_pos=grid?p+Point(1,117):p+Point(65,14);
        dl->PushClipRect(p,p+ImVec2(width,h),true);
        dl->AddText(g_medium_font,LayoutScale(grid?15:20), title_pos,Ink(UIPrimaryTextColor),e->title.c_str(),nullptr,grid?width:0);
        dl->PopClipRect();
        if(e->path==s_selected_path)dl->AddRect(p,p+art,Ink(UITextHighlightColor),LayoutScale(4),0,LayoutScale(3));
        if(clicked) HandleGameListActivate(e);
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
  const auto* selected=GameList::GetEntryForPath(s_selected_path.c_str());
  if(selected)DrawGameDetails(*selected);
}

#include "fullscreen_ui_trophies.inl"

void DrawDashboardSettings(bool achievements)
{
  Panel(201,62,1064,587);
  Label(226,83,1000,29,achievements?"Achievements":"Settings",UIPrimaryTextColor);
  if(achievements) {
    DrawTrophyCollection();
    return;
  }
  static constexpr std::pair<const char*,SettingsPage> pages[]={
    {"Graphics & Display",SettingsPage::Display},{"Controllers",SettingsPage::Controller},{"Audio",SettingsPage::Audio},
    {"Appearance",SettingsPage::Interface},{"Save Data",SettingsPage::MemoryCards},{"Emulation",SettingsPage::Emulation},
    {"Achievements",SettingsPage::Achievements},{"Advanced",SettingsPage::Advanced},{"BIOS",SettingsPage::BIOS},
    {"Hotkeys",SettingsPage::Hotkey},{"Post-Processing",SettingsPage::PostProcessing},{"Console",SettingsPage::Console}};
  for(size_t i=0;i<std::size(pages);i++) {
    const auto& [title,page]=pages[i];
    if(Control(title,title,229+(i%2)*500,144+(i/2)*65,479,48)) {SwitchToSettings(); s_settings_page=page; QueueResetFocus();}
  }
  if(Control("library-settings","Game Library",229,534,479,48))OpenLibrarySetup();
  if(Control("options","System Options",729,534,479,48))OpenDashboardOptions();
}
} // namespace

void DrawSwitchShell(bool home)
{
  if(!s_dashboard_initialized) {
    s_favorites=Host::GetBaseStringListSetting("GameList","NXFavorites");
    s_dashboard_initialized=true;
  }
  if(home)s_dashboard_page=DashboardPage::Home;
  else if(s_dashboard_page==DashboardPage::Home)s_dashboard_page=DashboardPage::Library;
  const bool is_home=s_dashboard_page==DashboardPage::Home;
  if(BeginFullscreenWindow(ImVec2(0,0),ImGui::GetIO().DisplaySize,"nx-dashboard",UIBackgroundColor,0,0,
     ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
    ResetFocusHere();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,LayoutScale(5));
    ImGui::PushStyleColor(ImGuiCol_ChildBg,UIPrimaryColor);
    DrawChrome();
    if (s_dashboard_page == DashboardPage::Settings || s_dashboard_page == DashboardPage::Achievements) {
      DrawDashboardSettings(s_dashboard_page == DashboardPage::Achievements);
    } else {
      auto lock=GameList::GetLock();
      UpdateDashboardIndex();
      if (s_dashboard_page == DashboardPage::Home) DrawDashboardHome();
      else DrawDashboardLibrary(s_dashboard_page == DashboardPage::Recents);
    }
    ImGui::PopStyleColor();
    DrawDashboardFooter(is_home);
    ImGui::PopStyleVar();
    if(!AreAnyDialogsOpen() && !ImGui::IsPopupOpen(0u,ImGuiPopupFlags_AnyPopup) && !s_save_state_selector_open && s_current_main_window==(home?MainWindowType::Landing:MainWindowType::GameList)) {
      if(WantsToCloseMenu()) {
        if (s_dashboard_page==DashboardPage::Achievements && s_trophy_game) s_trophy_game=0;
        else if(s_dashboard_page==DashboardPage::Achievements && s_trophy_game) s_trophy_game=0;
        else if(is_home) {s_current_main_window=MainWindowType::Exit;QueueResetFocus();}
        else DashboardPageTo(DashboardPage::Home);
      }
      else if(ImGui::IsKeyPressed(ImGuiKey_GamepadStart,false)||ImGui::IsKeyPressed(ImGuiKey_F1,false)) OpenDashboardOptions();
      else if(ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput,false)) {
        if(is_home)OpenDashboardSearch();else if(s_dashboard_page==DashboardPage::Library)OpenDashboardFilter();
      } else if(ImGui::IsKeyPressed(ImGuiKey_NavGamepadMenu,false)) {
        if(s_dashboard_page==DashboardPage::Library||s_dashboard_page==DashboardPage::Recents)
          s_game_list_view=s_game_list_view==GameListView::Grid?GameListView::List:GameListView::Grid;
        else OpenDashboardOptions();
      } else if(ImGui::IsKeyPressed(ImGuiKey_F3,false))DoResume();
    }
  }
  EndFullscreenWindow();
}
} // namespace FullscreenUI
