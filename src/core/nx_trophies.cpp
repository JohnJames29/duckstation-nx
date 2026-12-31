// SPDX-License-Identifier: GPL-3.0-or-later
#include "nx_trophies.h"
#include "offline_achievements.h"
#include "settings.h"
#include "common/file_system.h"
#include "common/log.h"
#include "common/path.h"
#include "common/string_util.h"
#include "util/ini_settings_interface.h"
#include "rc_api_runtime.h"
#include "rc_client.h"
#include "rc_error.h"
#include <algorithm>
#include <map>
#include <mutex>

Log_SetChannel(NXTrophies);
namespace NXTrophies {
namespace {
std::mutex s_mutex;
Game s_session;
std::string s_account;

std::string AccountFolder(const std::string& root, const std::string& account)
{
  std::string canonical = account;
  for (char& c : canonical) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
  return Path::Combine(root, "trophies/" + StringUtil::EncodeHex(
    reinterpret_cast<const u8*>(canonical.data()), static_cast<int>(canonical.size())));
}

void SaveSession()
{
  if (s_account.empty() || !s_session.id) return;
  const auto dir = AccountFolder(EmuFolders::DataRoot,s_account);
  if (!FileSystem::EnsureDirectoryExists(dir.c_str(),true)) return;
  INISettingsInterface file(Path::Combine(dir,std::to_string(s_session.id)+".ini"));
  file.SetStringValue("Game","Title",s_session.title.c_str());
  file.SetUIntValue("Game","Required",s_session.required);
  std::vector<std::string> ids;
  for (const auto& t:s_session.trophies) {
    ids.push_back(std::to_string(t.id));
    const char* key=ids.back().c_str();
    file.SetStringValue(key,"Title",t.title.c_str());
    file.SetStringValue(key,"Description",t.description.c_str());
    file.SetUIntValue(key,"Points",t.points);
    file.SetBoolValue(key,"Verified",t.earned);
    file.SetBoolValue(key,"Hardcore",t.hardcore);
    file.SetStringValue(key,"When",std::to_string(t.when).c_str());
    file.SetFloatValue(key,"Rarity",t.rarity);
  }
  file.SetStringList("Game","ID",ids);
  if (!file.Save()) Log_WarningPrint("Could not save the trophy presentation cache.");
}

Game ReadAccountGame(u32 id, const std::string& path)
{
  INISettingsInterface file(path);
  Game game;
  if (!file.Load()) return game;
  game.id=id;
  game.title=file.GetStringValue("Game","Title");
  game.required=file.GetUIntValue("Game","Required",0u);
  for(const auto& key:file.GetStringList("Game","ID")) {
    auto aid=StringUtil::FromChars<u32>(key);
    if (!aid || !*aid) continue;
    Trophy t;
    t.id=*aid; t.title=file.GetStringValue(key.c_str(),"Title");
    t.description=file.GetStringValue(key.c_str(),"Description");
    t.points=file.GetUIntValue(key.c_str(),"Points",0u);
    t.earned=file.GetBoolValue(key.c_str(),"Verified",false);
    t.hardcore=t.earned && file.GetBoolValue(key.c_str(),"Hardcore",false);
    t.when=StringUtil::FromChars<s64>(file.GetStringValue(key.c_str(),"When")).value_or(0);
    t.rarity=file.GetFloatValue(key.c_str(),"Rarity",0.0f);
    game.trophies.push_back(std::move(t));
  }
  return game;
}

Game ReadOfflineGame(OfflineAchievements::Store& store,u32 id)
{
  Game game;
  const auto text=store.ReadGame(id);
  if(!text)return game;
  rc_api_fetch_game_data_response_t set{};
  rc_api_server_response_t response{text->data(),text->size(),200};
  if(rc_api_process_fetch_game_data_server_response(&set,&response)==RC_OK && set.response.succeeded && set.id==id) {
    game.id=id; game.title=set.title?set.title:"";
    const auto unlocks=store.GetUnlockTimes(id);
    for(u32 i=0;i<set.num_achievements;i++) {
      const auto& a=set.achievements[i];
      if(a.category!=RC_ACHIEVEMENT_CATEGORY_CORE) continue;
      Trophy t;
      t.id=a.id; t.title=a.title?a.title:""; t.description=a.description?a.description:"";
      t.points=a.points; t.rarity=a.rarity;
      const auto it=unlocks.find(a.id);
      if(it!=unlocks.end()) {t.earned=true;t.when=it->second;}
      game.trophies.push_back(std::move(t));
    }
    game.required=static_cast<u32>(game.trophies.size());
  }
  rc_api_destroy_fetch_game_data_response(&set);
  return game;
}
} // namespace

u32 Game::Earned(bool hardcore_only) const
{
  return static_cast<u32>(std::count_if(trophies.begin(),trophies.end(),[hardcore_only](const Trophy& t){
    return hardcore_only?t.hardcore:t.earned;
  }));
}

std::array<u32, 4> Game::TierCounts() const
{
  std::array<u32, 4> counts{};
  for (const auto& t : trophies) {
    if (!t.earned) continue;
    const Tier tier = Classify(t.points);
    if (tier != Tier::Unranked)
      counts[static_cast<u8>(tier)]++;
  }
  if (Complete())
    counts[static_cast<u8>(Tier::Platinum)]++;
  return counts;
}

Collection ReadCollection(std::string data_root,std::string account,bool unofficial)
{
  const bool local=account.empty();
  const auto offline=Path::Combine(data_root,"offline-achievements");
  const auto dir=local?Path::Combine(offline,"games"):AccountFolder(data_root,account);
  OfflineAchievements::Store store(offline);
  FileSystem::FindResultsArray files;
  FileSystem::FindFiles(dir.c_str(),local?"*.json":"*.ini",FILESYSTEM_FIND_FILES,&files);
  std::map<std::string,Game> games;
  if (!unofficial) for(const auto& f:files) {
    if(f.Size<=0 || f.Size>8*1024*1024)continue;
    const auto id=StringUtil::FromChars<u32>(Path::GetFileTitle(f.FileName));
    if(!id||!*id)continue;
    Game game=local?ReadOfflineGame(store,*id):ReadAccountGame(*id,f.FileName);
    if (game.id) {
      std::sort(game.trophies.begin(),game.trophies.end(),[](const Trophy& a,const Trophy& b){return a.id<b.id;});
      game.trophies.erase(std::unique(game.trophies.begin(),game.trophies.end(),
        [](const Trophy& a,const Trophy& b){return a.id==b.id;}),game.trophies.end());
      if (local) game.required=static_cast<u32>(game.trophies.size());
      games[std::to_string(game.id)]=std::move(game);
    }
  }
  if (unofficial && local) {
    const auto sets=Path::Combine(offline,"compatibility/sets");
    FileSystem::FindResultsArray dirs;
    FileSystem::FindFiles(sets.c_str(),"*",FILESYSTEM_FIND_FOLDERS,&dirs);
    for (const auto& d:dirs) {
      const std::string hash(Path::GetFileName(d.FileName));
      if (!OfflineAchievements::Store::ValidHash(hash)) continue;
      OfflineAchievements::Store variant(d.FileName);
      const u32 id=variant.FindGame(hash);
      if (!id) continue;
      auto game=ReadOfflineGame(variant,id);
      game.title+=" ["+hash.substr(0,8)+"]";
      games[hash]=std::move(game);
    }
  }
  {
    std::lock_guard lock(s_mutex);
    if(!local && s_session.id && StringUtil::EqualNoCase(account,s_account)) games[std::to_string(s_session.id)]=s_session;
  }
  Collection result;
  for(auto& [id,game]:games) {
    std::time_t last=0;
    for(auto& t:game.trophies) {
      auto badge=Path::Combine(EmuFolders::Cache,fmt::format("achievement_images/achievement_{}_{}_{}.png",
        game.id,t.id,t.earned?"unlocked":"locked"));
      if(!FileSystem::FileExists(badge.c_str()) && !t.earned)
        badge=Path::Combine(EmuFolders::Cache,fmt::format("achievement_images/achievement_{}_{}_unlocked.png",game.id,t.id));
      if(FileSystem::FileExists(badge.c_str())) t.badge_path=std::move(badge);
      if(!t.earned)continue;
      last=std::max(last,t.when);
      const Tier tier=Classify(t.points);
      if(tier==Tier::Unranked)continue;
      result.counts[static_cast<u8>(tier)]++;
      result.xp+=t.points;
      if(t.when>0)result.recent.push_back({t.when,tier,game.title,t.title});
    }
    if(game.Complete()) {
      result.counts[static_cast<u8>(Tier::Platinum)]++;
      result.xp+=100;
      if(last>0)result.recent.push_back({last,Tier::Platinum,game.title,"Core set complete"});
    }
    result.games.push_back(std::move(game));
  }
  std::sort(result.games.begin(),result.games.end(),[](const Game& a,const Game& b){return a.title<b.title;});
  std::stable_sort(result.recent.begin(),result.recent.end(),[](const Recent& a,const Recent& b){return a.when>b.when;});
  return result;
}

void BeginServerSession(rc_client_t* client,u32 required)
{
  const auto* user=rc_client_get_user_info(client);
  const auto* game=rc_client_get_game_info(client);
  if(!user||!game||!user->username||!required)return;
  auto* list=rc_client_create_achievement_list(client,RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE,RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
  if(!list)return;
  Game snapshot;
  snapshot.id=game->id;snapshot.title=game->title;snapshot.required=required;
  for(u32 i=0;i<list->num_buckets;i++) {
    const auto& bucket=list->buckets[i];
    for(u32 j=0;j<bucket.num_achievements;j++) {
      const auto& a=*bucket.achievements[j];
      if(a.category!=RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE)continue;
      Trophy t;
      t.id=a.id;t.points=a.points;t.title=a.title;t.description=a.description;
      t.earned=(a.unlocked & RC_CLIENT_ACHIEVEMENT_UNLOCKED_BOTH)!=0;
      t.hardcore=(a.unlocked & RC_CLIENT_ACHIEVEMENT_UNLOCKED_HARDCORE)!=0;
      t.when=a.unlock_time;t.rarity=a.rarity;
      snapshot.trophies.push_back(std::move(t));
    }
  }
  rc_client_destroy_achievement_list(list);
  std::lock_guard lock(s_mutex);
  s_account=user->username;s_session=std::move(snapshot);
}

void ConfirmAward(const std::string& account,u32 game,u32 achievement,bool hardcore)
{
  std::lock_guard lock(s_mutex);
  if(!StringUtil::EqualNoCase(account,s_account)||game!=s_session.id)return;
  for(auto& t:s_session.trophies) {
    if(t.id!=achievement)continue;
    if(!t.earned)t.when=std::time(nullptr);
    t.earned=true;t.hardcore|=hardcore;
    return;
  }
}

void EndServerSession()
{
  std::lock_guard lock(s_mutex);
  SaveSession();
  s_session={};s_account.clear();
}
} // namespace NXTrophies
