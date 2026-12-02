// SPDX-License-Identifier: GPL-3.0-or-later
#include "offline_achievements.h"
#include "common/byte_stream.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/path.h"
#include "common/string_util.h"
#include "rc_api_runtime.h"
#include "rc_error.h"
#include <map>
#include <utility>

namespace OfflineAchievements {
namespace {
constexpr size_t MaxDefinitionBytes = 8 * 1024 * 1024;
std::optional<std::string> ReadBounded(const std::string& path, size_t limit)
{
  FILESYSTEM_STAT_DATA stat{};
  if (!FileSystem::StatFile(path.c_str(), &stat) || stat.Size > limit) return std::nullopt;
  return FileSystem::ReadFileToString(path.c_str());
}
bool WriteAtomic(const std::string& path, std::string_view text, Error* error)
{
  if (!FileSystem::EnsureDirectoryExists(std::string(Path::GetDirectory(path)).c_str(), true, error)) return false;
  auto file = ByteStream::OpenFile(path.c_str(), BYTESTREAM_OPEN_CREATE | BYTESTREAM_OPEN_WRITE |
    BYTESTREAM_OPEN_TRUNCATE | BYTESTREAM_OPEN_ATOMIC_UPDATE, error);
  if (!file) return false;
  if (!file->Write2(text.data(), static_cast<u32>(text.size())) || !file->Commit()) {
    file->Discard(); Error::SetString(error, "Could not save local achievements. Check SD space and permissions."); return false;
  }
  return true;
}
using Unlocks = std::map<uint32_t,uint32_t>;
Unlocks ReadUnlocks(const std::string& path)
{
  Unlocks result;
  const auto text = ReadBounded(path, 1024 * 1024);
  if (!text) return result;
  for (std::string_view rest = *text; !rest.empty();) {
    const auto end = rest.find('\n'); const auto line = rest.substr(0,end);
    const auto space = line.find(' ');
    if (space != std::string_view::npos) {
      auto id = StringUtil::FromChars<uint32_t>(line.substr(0,space));
      auto when = StringUtil::FromChars<uint32_t>(line.substr(space+1));
      if (id && *id && when) result.emplace(*id,*when);
    }
    if (end == std::string_view::npos) break;
    rest.remove_prefix(end+1);
  }
  return result;
}
}
Store::Store(std::string directory) : m_directory(std::move(directory)) {}
std::string Store::GamePath(uint32_t id) const { return Path::Combine(m_directory,"games/"+std::to_string(id)+".json"); }
std::string Store::UnlockPath(uint32_t id) const { return Path::Combine(m_directory,"progress/"+std::to_string(id)+".txt"); }
bool Store::ValidHash(std::string_view hash)
{
  if (hash.size()!=32) return false;
  for (char c:hash) if (!((c>='0'&&c<='9') || (c>='a'&&c<='f'))) return false;
  return true;
}
uint32_t Store::ValidateGame(std::string_view json)
{
  if (json.empty() || json.size()>MaxDefinitionBytes || json.find('\0')!=std::string_view::npos) return 0;
  rc_api_fetch_game_data_response_t data{};
  rc_api_server_response_t response{json.data(),json.size(),200};
  const int rc=rc_api_process_fetch_game_data_server_response(&data,&response);
  const uint32_t id=(rc==RC_OK && data.response.succeeded && data.console_id==12) ? data.id : 0;
  rc_api_destroy_fetch_game_data_response(&data);
  return id;
}
bool Store::CacheGame(std::string_view hash, std::string_view json, Error* error)
{
  const uint32_t id=ValidateGame(json);
  if (!ValidHash(hash) || !id) { Error::SetString(error,"Invalid PS1 achievement definition or game hash."); return false; }
  // Commit definitions first. An interrupted hash-link update never exposes a partial definition.
  return WriteAtomic(GamePath(id),json,error) &&
    WriteAtomic(Path::Combine(m_directory,"hashes/"+std::string(hash)+".txt"),std::to_string(id),error);
}
std::optional<std::string> Store::ReadGame(uint32_t id) const
{
  auto data=ReadBounded(GamePath(id),MaxDefinitionBytes);
  if (!id || !data || ValidateGame(*data)!=id) return std::nullopt;
  return data;
}
uint32_t Store::FindGame(std::string_view hash) const
{
  if (!ValidHash(hash)) return 0;
  auto data=ReadBounded(Path::Combine(m_directory,"hashes/"+std::string(hash)+".txt"),16);
  const uint32_t id=data ? StringUtil::FromChars<uint32_t>(*data).value_or(0) : 0;
  return ReadGame(id) ? id : 0;
}
std::map<uint32_t, uint32_t> Store::GetUnlockTimes(uint32_t game) const
{
  return ReadUnlocks(UnlockPath(game));
}
bool Store::Unlock(uint32_t game,uint32_t achievement,uint32_t when,Error* error)
{
  if (!game || !achievement) { Error::SetString(error,"Invalid local achievement ID."); return false; }
  auto unlocks=ReadUnlocks(UnlockPath(game));
  if (!unlocks.emplace(achievement,when).second) return true;
  std::string text;
  for (const auto& [id,time]:unlocks) text+=std::to_string(id)+" "+std::to_string(time)+"\n";
  return WriteAtomic(UnlockPath(game),text,error);
}
std::string Store::Parameter(std::string_view form,std::string_view name)
{
  // Only protocol names, decimal IDs and lowercase MD5 hashes are consumed.
  // Arbitrary user/account strings are never interpreted as filesystem paths.
  while (!form.empty()) {
    auto end=form.find('&');auto field=form.substr(0,end);auto equal=field.find('=');
    if (equal!=std::string_view::npos && field.substr(0,equal)==name) return std::string(field.substr(equal+1));
    if (end==std::string_view::npos) break;
    form.remove_prefix(end+1);
  }
  return {};
}
std::string Store::Serve(std::string_view request) const
{
  const std::string action=Parameter(request,"r");
  if (action=="login2") return R"({"Success":true,"User":"LocalOffline","Token":"local-only","DisplayName":"Local offline achievements"})";
  if (action=="gameid") return "{\"Success\":true,\"GameID\":"+std::to_string(FindGame(Parameter(request,"m")))+"}";
  const uint32_t game=StringUtil::FromChars<uint32_t>(Parameter(request,"g")).value_or(0);
  if (action=="patch") {
    if (auto data=ReadGame(game)) return *data;
    return R"({"Success":false,"Error":"Download this game's achievement data from the library first."})";
  }
  if (action=="startsession") {
    std::string result=R"({"Success":true,"HardcoreUnlocks":[],"Unlocks":[)";
    bool first=true;
    for (const auto& [id,time]:ReadUnlocks(UnlockPath(game))) {
      if (!first) result+=',';
      first=false;result+="{\"ID\":"+std::to_string(id)+",\"When\":"+std::to_string(time)+"}";
    }
    return result+"]}";
  }
  if (action=="ping" || action=="awardachievement") return R"({"Success":true,"Score":0,"SoftcoreScore":0})";
  return R"({"Success":false,"Error":"This operation is unavailable in local offline mode."})";
}
}
