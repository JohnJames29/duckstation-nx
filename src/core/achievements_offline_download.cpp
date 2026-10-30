// SPDX-License-Identifier: GPL-3.0-or-later
#include "achievements.h"
#include "offline_achievements.h"
#include "game_list.h"
#include "host.h"
#include "settings.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/path.h"
#include "common/progress_callback.h"
#include "common/scoped_guard.h"
#include "util/cd_image.h"
#include "util/http_downloader.h"
#include "rc_api_runtime.h"
#include "rc_error.h"
#include <set>

std::string Achievements::DownloadLibrary(ProgressCallback* progress)
{
  progress->SetCancellable(true);
  const std::string username=Host::GetBaseStringSettingValue("Cheevos","Username");
  const std::string token=Host::GetBaseStringSettingValue("Cheevos","Token");
  if (username.empty() || token.empty()) return "Sign in under Settings > Achievements first. Downloading requires internet; local offline gameplay does not.";
  std::vector<std::string> paths;
  { auto lock=GameList::GetLock();
    for (u32 i=0;i<GameList::GetEntryCount();i++) {
      const auto* e=GameList::GetEntryByIndex(i);
      if (e->type==GameList::EntryType::Disc || e->type==GameList::EntryType::Playlist) paths.push_back(e->path);
    }
  }
  if (paths.empty()) return "No disc games are in the library. Scan or import your games first.";
  auto http=HTTPDownloader::Create(Host::GetHTTPUserAgent());
  if (!http) return "Could not initialize the achievement downloader.";
  http->SetTimeout(15); http->SetMaxActiveRequests(4); http->SetMaxResponseSize(8*1024*1024);
  OfflineAchievements::Store store(Path::Combine(EmuFolders::DataRoot,"offline-achievements"));
  const std::string images=Path::Combine(EmuFolders::Cache,"achievement_images");
  if (!FileSystem::EnsureDirectoryExists(images.c_str(),true)) return "Cannot create the badge cache. Check SD space and permissions.";
  auto fetch=[&](rc_api_request_t* request) -> std::optional<std::string> {
    std::optional<std::string> result;
    http->CreatePostRequest(request->url,request->post_data,
      [&](s32 status,const std::string&,HTTPDownloader::Request::Data data) {
        if (status==200 && !data.empty()) result=std::string(data.begin(),data.end());
      },progress);
    http->WaitForAllRequests();
    return result;
  };
  u32 ready=0,unsupported=0,failed=0,badges_failed=0;
  std::set<u32> seen;
  std::string failure;
  progress->SetProgressRange(static_cast<u32>(paths.size()));
  for (u32 index=0;index<paths.size() && !progress->IsCancelled();index++) {
    progress->SetProgressValue(index);
    const std::string status="Preparing achievements: "+std::string(Path::GetFileName(paths[index]));
    progress->SetStatusText(status.c_str());
    Error error;
    auto image=CDImage::Open(paths[index].c_str(),false,&error);
    const std::string hash=image ? GetGameHash(image.get()) : std::string();
    image.reset();
    if (hash.empty()) { failed++; continue; }
    u32 id=store.FindGame(hash);
    if (!id) {
      rc_api_resolve_hash_request_t params{}; params.game_hash=hash.c_str();
      rc_api_request_t request{};
      if (rc_api_init_resolve_hash_request(&request,&params)!=RC_OK) { failed++; continue; }
      auto body=fetch(&request); rc_api_destroy_request(&request);
      if (!body) { failure="Network request failed or was cancelled; completed downloads were kept."; break; }
      rc_api_resolve_hash_response_t response{};
      const int rc=rc_api_process_resolve_hash_response(&response,body->c_str());
      id=response.game_id;
      const bool valid=rc==RC_OK && response.response.succeeded;
      rc_api_destroy_resolve_hash_response(&response);
      if (!valid) { failed++; continue; }
      if (!id) { unsupported++; continue; }
      auto definition=store.ReadGame(id);
      if (!definition) {
        rc_api_fetch_game_data_request_t params{username.c_str(),token.c_str(),id};
        rc_api_request_t request{};
        if (rc_api_init_fetch_game_data_request(&request,&params)!=RC_OK) { failed++; continue; }
        definition=fetch(&request); rc_api_destroy_request(&request);
      }
      if (!definition || OfflineAchievements::Store::ValidateGame(*definition)!=id || !store.CacheGame(hash,*definition,&error)) {
        failure="Could not download or save a valid PS1 achievement set. Check your login, connection and SD free space; existing sets were kept.";
        failed++; break;
      }
    }
    if (!seen.insert(id).second) { ready++; continue; }
    auto definition=store.ReadGame(id);
    if (!definition) { failed++; continue; }
    rc_api_fetch_game_data_response_t data{};
    rc_api_process_fetch_game_data_response(&data,definition->c_str());
    ScopedGuard cleanup=[&data]() { rc_api_destroy_fetch_game_data_response(&data); };
    auto queue_image=[&](const char* name,u32 type,const std::string& filename) {
      if (!name || !*name || FileSystem::FileExists(filename.c_str()) || progress->IsCancelled()) return;
      rc_api_fetch_image_request_t params{name,type}; rc_api_request_t request{};
      if (rc_api_init_fetch_image_request(&request,&params)!=RC_OK) { badges_failed++; return; }
      http->CreateRequest(request.url,[filename,&badges_failed](s32 status,const std::string&,HTTPDownloader::Request::Data bytes) {
        // Never retain an error page as a badge. Image cache is disposable;
        // definitions and unlock records use separate atomic durable storage.
        const bool image=bytes.size()>8 && ((bytes[0]==137 && bytes[1]=='P' && bytes[2]=='N' && bytes[3]=='G') ||
          (bytes[0]==255 && bytes[1]==216));
        if (status!=200 || !image || !FileSystem::WriteBinaryFile(filename.c_str(),bytes.data(),bytes.size())) badges_failed++;
      },progress);
      rc_api_destroy_request(&request);
    };
    queue_image(data.image_name,RC_IMAGE_TYPE_GAME,Path::Combine(images,"game_"+std::to_string(id)+".png"));
    for (u32 a=0;a<data.num_achievements && !progress->IsCancelled();a++) {
      const auto& achievement=data.achievements[a];
      const std::string prefix=Path::Combine(images,"achievement_"+std::to_string(id)+"_"+std::to_string(achievement.id));
      queue_image(achievement.badge_name,RC_IMAGE_TYPE_ACHIEVEMENT_LOCKED,prefix+"_active.png");
      queue_image(achievement.badge_name,RC_IMAGE_TYPE_ACHIEVEMENT,prefix+"_unlocked.png");
      if (a%2==1) http->WaitForAllRequests(); // Bound queued requests and response memory.
    }
    http->WaitForAllRequests();
    ready++;
  }
  progress->SetProgressValue(static_cast<u32>(paths.size()));
  return std::string(progress->IsCancelled()?"Cancelled. ":"Finished. ")+std::to_string(ready)+" library entries ready, "+
    std::to_string(unsupported)+" not recognized by RetroAchievements, "+std::to_string(failed)+" failed, "+
    std::to_string(badges_failed)+" badges unavailable.\n"+failure+
    "\nEnable Achievements and Local Offline Achievements to play. Local unlocks persist across restarts and are never uploaded to your account.";
}
