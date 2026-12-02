// SPDX-License-Identifier: GPL-3.0-or-later
#include "achievement_support.h"
#include "nx_compatibility.h"
#include "achievements.h"
#include "offline_achievements.h"
#include "game_list.h"
#include "host.h"
#include "settings.h"
#include "common/byte_stream.h"
#include "common/file_system.h"
#include "common/path.h"
#include "util/cd_image.h"
#include "util/http_downloader.h"
#include "common/progress_callback.h"
#include "rc_api_runtime.h"
#include "rc_error.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"
#include <algorithm>
#include <ctime>
#include <map>

namespace AchievementSupport {
namespace {
using Json=rapidjson::Document;
using Value=rapidjson::Value;
constexpr size_t MaxBytes=8*1024*1024;
std::string Directory() {return Path::Combine(EmuFolders::DataRoot,"offline-achievements/support");}
std::string Text(const Value& value,const char* key) {
 auto i=value.FindMember(key);return i!=value.MemberEnd() && i->value.IsString() ? i->value.GetString() : "";
}
u64 Number(const Value& value,const char* key) {
 auto i=value.FindMember(key);return i!=value.MemberEnd() && i->value.IsUint64() ? i->value.GetUint64() : 0;
}
bool Parse(std::string_view text,Json* json) {
 return !text.empty() && text.size()<=MaxBytes && !json->Parse<rapidjson::kParseValidateEncodingFlag>(text.data(),text.size()).HasParseError();
}
std::optional<std::string> Read(const std::string& path) {
 FILESYSTEM_STAT_DATA stat{};
 if (!FileSystem::StatFile(path.c_str(),&stat) || stat.Size>MaxBytes) return {};
 return FileSystem::ReadFileToString(path.c_str());
}
bool Save(const std::string& path,std::string_view text) {
 if (!FileSystem::EnsureDirectoryExists(std::string(Path::GetDirectory(path)).c_str(),true)) return false;
 auto f=ByteStream::OpenFile(path.c_str(),BYTESTREAM_OPEN_CREATE|BYTESTREAM_OPEN_WRITE|BYTESTREAM_OPEN_TRUNCATE|BYTESTREAM_OPEN_ATOMIC_UPDATE);
 if (!f) return false;
 if (!f->Write2(text.data(),static_cast<u32>(text.size())) || !f->Commit()) {f->Discard();return false;}
 return true;
}
void String(Value& obj,const char* key,const std::string& text,Json::AllocatorType& a) {
 obj.AddMember(Value(key,a),Value(text.c_str(),static_cast<rapidjson::SizeType>(text.size()),a),a);
}
std::vector<Entry> Library() {
 std::vector<Entry> entries;auto lock=GameList::GetLock();
 for (u32 i=0;i<GameList::GetEntryCount();i++) {
  const auto* e=GameList::GetEntryByIndex(i);
  if(e->type!=GameList::EntryType::Disc && e->type!=GameList::EntryType::Playlist) continue;
  Entry entry;entry.path=e->path;entry.title=e->title;entry.serial=e->serial;entry.modified=e->last_modified_time;entry.size=e->file_size;
  entries.push_back(std::move(entry));
 }
 return entries;
}
void AnalyzeGameplayTrace(Entry& entry, const OfflineAchievements::Store& store, ProgressCallback* progress)
{
 const auto input=Read(Path::Combine(Directory(),"traces/"+entry.hash+".json"));
 if(!input) return;
 Json trace,patch;
 if(!Parse(*input,&trace) || !trace.IsObject() || Text(trace,"target_hash")!=entry.hash ||
    Text(trace,"executable_sha256")!=entry.executable_sha256 || !trace.HasMember("scenes") || !trace["scenes"].IsObject()) return;
 const u32 game_id=static_cast<u32>(Number(trace,"game_id"));
 const auto raw=store.ReadGame(game_id);
 if(!raw || NXCompatibility::SHA256(*raw)!=Text(trace,"patch_sha256") || !Parse(*raw,&patch) ||
    !patch.HasMember("PatchData") || !patch["PatchData"].IsObject()) return;
 const auto& data=patch["PatchData"];
 if(!data.HasMember("Achievements") || !data["Achievements"].IsArray())return;
 Json proposal(rapidjson::kObjectType);
 auto& a=proposal.GetAllocator();
 String(proposal,"kind","duckstation-nx-draft",a);String(proposal,"target_hash",entry.hash,a);
 String(proposal,"trace_sha256",NXCompatibility::SHA256(*input),a);
 proposal.AddMember("game_id",game_id,a);
 Value rules(rapidjson::kArrayType);
 u32 core=0;
 for(const auto& item:data["Achievements"].GetArray()) {
   if(progress->IsCancelled())return;
   if(!item.IsObject() || Number(item,"Flags")!=RC_ACHIEVEMENT_CATEGORY_CORE)continue;
   ++core;
   const auto id=static_cast<u32>(Number(item,"ID"));
   const auto key=std::to_string(id);
   const auto found=trace["scenes"].FindMember(key.c_str());
   if(found==trace["scenes"].MemberEnd())continue;
   rapidjson::StringBuffer bytes;rapidjson::Writer<rapidjson::StringBuffer> writer(bytes);found->value.Accept(writer);
   const auto rule=NXCompatibility::SuggestCondition(Text(item,"MemAddr"),{bytes.GetString(),bytes.GetSize()});
   if(!rule)continue;
   Value row(rapidjson::kObjectType);row.AddMember("id",id,a);String(row,"condition",*rule,a);rules.PushBack(row,a);
 }
 const auto count=rules.Size();
 proposal.AddMember("candidates",rules,a);
 rapidjson::StringBuffer output;rapidjson::Writer<rapidjson::StringBuffer> writer(output);proposal.Accept(writer);
 if(!Save(Path::Combine(Directory(),"drafts/"+entry.hash+".json"),{output.GetString(),output.GetSize()}))return;
 entry.reason+=" Trace replay matched "+std::to_string(count)+" of "+std::to_string(core)+" core conditions. Draft only; publisher review required.";
}
bool SaveReport(const Report& report) {
 Json json(rapidjson::kObjectType);auto& a=json.GetAllocator();
 json.AddMember("schema",1,a);json.AddMember("checked",report.checked,a);json.AddMember("partial",report.partial,a);String(json,"note",report.note,a);
 Value rows(rapidjson::kArrayType);
 for(const auto& e:report.entries) {
  Value row(rapidjson::kObjectType);
  String(row,"path",e.path,a);String(row,"title",e.title,a);String(row,"serial",e.serial,a);String(row,"hash",e.hash,a);
  String(row,"executable",e.executable_sha256,a);String(row,"status",e.status,a);String(row,"reason",e.reason,a);
  row.AddMember("modified",static_cast<u64>(e.modified),a);row.AddMember("size",static_cast<u64>(e.size),a);row.AddMember("game_id",e.game_id,a);
  Value matches(rapidjson::kArrayType);
  for(const auto& m:e.matches) {
   Value match(rapidjson::kObjectType);match.AddMember("id",m.id,a);match.AddMember("achievements",m.achievements,a);
   String(match,"title",m.title,a);String(match,"version_note",m.version_note,a);
   Value versions(rapidjson::kArrayType);for(const auto& v:m.versions) versions.PushBack(Value(v.c_str(),a),a);
   match.AddMember("versions",versions,a);matches.PushBack(match,a);
  }
  row.AddMember("matches",matches,a);rows.PushBack(row,a);
 }
 json.AddMember("entries",rows,a);rapidjson::StringBuffer buffer;rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);json.Accept(writer);
 return buffer.GetSize()<=MaxBytes && Save(Path::Combine(Directory(),"library-report.json"),{buffer.GetString(),buffer.GetSize()});
}
}
std::string NormalizeTitle(std::string_view title) {
 std::string result;unsigned bracket=0;
 for(unsigned char c:title) {
  if(c=='(' || c=='[') {bracket++;continue;} if(c==')' || c==']') {if(bracket)bracket--;continue;}
  if(bracket) continue;
  if(c>='A'&&c<='Z') c+='a'-'A';
  if((c>='a'&&c<='z') || (c>='0'&&c<='9') || c>=128) result+=static_cast<char>(c);
 }
 return result;
}
bool ParseCatalog(std::string_view text,std::vector<Match>* games) {
 Json json;if(!Parse(text,&json) || !json.IsObject() || !json.HasMember("Success") || !json["Success"].IsTrue() || !json.HasMember("Response") || !json["Response"].IsArray()) return false;
 std::vector<Match> parsed;
 for(const auto& row:json["Response"].GetArray()) {
  if(!row.IsObject()) return false;
  Match m;m.id=static_cast<u32>(Number(row,"ID"));m.achievements=static_cast<u32>(Number(row,"NumAchievements"));m.title=Text(row,"Title");
  if(!m.id || m.title.empty() || !row.HasMember("NumAchievements") || !row["NumAchievements"].IsUint()) return false;
  parsed.push_back(std::move(m));
 }
 *games=std::move(parsed);return true;
}
bool ParseVersions(std::string_view text,std::vector<std::string>* versions) {
 Json json;if(!Parse(text,&json) || !json.IsObject() || !json.HasMember("Results") || !json["Results"].IsArray()) return false;
 std::vector<std::string> parsed;
 for(const auto& row:json["Results"].GetArray()) {
  if(!row.IsObject() || !OfflineAchievements::Store::ValidHash(Text(row,"MD5")) || Text(row,"Name").empty()) return false;
  parsed.push_back(Text(row,"Name"));
 }
 *versions=std::move(parsed);return true;
}
Report CurrentReport() {
 Report report;report.entries=Library();const auto text=Read(Path::Combine(Directory(),"library-report.json"));
 Json json;if(!text || !Parse(*text,&json) || !json.IsObject() || Number(json,"schema")!=1 || !json.HasMember("entries") || !json["entries"].IsArray()) {
  report.note="Check library support online to identify unrecognized discs and download supported-version details.";return report;
 }
 report.checked=Number(json,"checked");report.partial=json.HasMember("partial") && json["partial"].IsTrue();report.note=Text(json,"note");
 for(auto& e:report.entries) for(const auto& row:json["entries"].GetArray()) {
  if(!row.IsObject() || Text(row,"path")!=e.path || Number(row,"modified")!=static_cast<u64>(e.modified) || Number(row,"size")!=static_cast<u64>(e.size)) continue;
  e.executable_sha256=Text(row,"executable");e.status=Text(row,"status");e.reason=Text(row,"reason");e.hash=Text(row,"hash");e.game_id=static_cast<u32>(Number(row,"game_id"));
  if(row.HasMember("matches") && row["matches"].IsArray()) for(const auto& item:row["matches"].GetArray()) {
   if(!item.IsObject()) continue;
   Match m;m.id=static_cast<u32>(Number(item,"id"));m.achievements=static_cast<u32>(Number(item,"achievements"));
   m.title=Text(item,"title");m.version_note=Text(item,"version_note");
   if(item.HasMember("versions") && item["versions"].IsArray()) for(const auto& v:item["versions"].GetArray()) if(v.IsString()) m.versions.push_back(v.GetString());
   if(m.id)e.matches.push_back(std::move(m));
  }
  break;
 }
 return report;
}
std::string Refresh(ProgressCallback* progress, const std::string& path, ScanMode mode) {
 if(progress->IsCancelled()) return "Cancelled. Existing support report preserved.";
 Report report=CurrentReport();report.note.clear();report.partial=false;report.checked=std::time(nullptr);progress->SetCancellable(true);
 if(report.entries.empty() && mode != ScanMode::DownloadProfiles) return "No disc games are in the library. Scan or import games first.";
 auto http=HTTPDownloader::Create(Host::GetHTTPUserAgent());if(!http)return "Could not initialize the support checker. Existing report preserved.";
 http->SetTimeout(15);http->SetMaxActiveRequests(1);http->SetMaxResponseSize(MaxBytes);
 auto fetch=[&](const std::string& url,const std::string& form)->std::optional<std::string> {
  std::optional<std::string> result;
  auto callback=[&](s32 status,const std::string&,HTTPDownloader::Request::Data bytes){if(status==200&&!bytes.empty())result=std::string(bytes.begin(),bytes.end());};
  if(form.empty()) http->CreateRequest(url,callback,progress);else http->CreatePostRequest(url,form,callback,progress);
  http->WaitForAllRequests();return result;
 };
 const auto source=NXCompatibility::ParseSource(Host::GetBaseStringSettingValue("Cheevos","CompatibilitySource"));
 NXCompatibility::Profiles profiles;
 if (source) {
   const auto index=Path::Combine(Directory(),"profiles-"+source->digest+".json");
   auto data=Read(index);
   if (mode==ScanMode::DownloadProfiles || !data) {
     const auto downloaded=fetch(source->url,{});
     if (downloaded && NXCompatibility::SHA256(*downloaded)==source->digest &&
         NXCompatibility::ParseDatabase(*downloaded) && !progress->IsCancelled() && Save(index,*downloaded)) data=downloaded;
     else if (mode==ScanMode::DownloadProfiles) return "Profile download failed verification or was cancelled. Existing profiles were preserved.";
   }
   if (data && NXCompatibility::SHA256(*data)==source->digest) {
     if (auto parsed=NXCompatibility::ParseDatabase(*data)) profiles=std::move(*parsed);
   }
   if (mode==ScanMode::DownloadProfiles) return std::to_string(profiles.size())+" validated local profiles in this database.";
 } else if (mode==ScanMode::DownloadProfiles) return "Configure a trusted HTTPS manifest URL and SHA-256 fingerprint first.";
 std::vector<Match> catalog;const std::string catalog_path=Path::Combine(Directory(),"ps1-catalog.json");
 auto cached=Read(catalog_path);FILESYSTEM_STAT_DATA stat{};
 const bool fresh=FileSystem::StatFile(catalog_path.c_str(),&stat) && std::time(nullptr)-stat.ModificationTime<86400;
 if(!fresh || !cached || !ParseCatalog(*cached,&catalog)) {
  auto body=fetch("https://retroachievements.org/dorequest.php","r=systemgames&s=12");
  if(body && ParseCatalog(*body,&catalog)) Save(catalog_path,*body);
  else if(cached && ParseCatalog(*cached,&catalog)) report.note="Using an older cached PS1 catalog; current online details were unavailable.";
  else report.note="PS1 catalog unavailable. Unrecognized hashes cannot yet be matched to possible sets.";
 }
 const std::string web_key=Host::GetBaseStringSettingValue("Cheevos","WebAPIKey");
 const bool valid_key=!web_key.empty() && std::all_of(web_key.begin(),web_key.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');});
 std::map<u32,Match> version_cache;
 auto versions=[&](Match match) {
  if(!match.achievements) {match.version_note="The catalog lists no published achievement set for this game.";return match;}
  if(auto it=version_cache.find(match.id);it!=version_cache.end()) return it->second;
  const std::string path=Path::Combine(Directory(),"versions/"+std::to_string(match.id)+".json");
  auto text=Read(path);FILESYSTEM_STAT_DATA stat{};
  const bool fresh=FileSystem::StatFile(path.c_str(),&stat) && std::time(nullptr)-stat.ModificationTime<7*86400;
  if(!(text && ParseVersions(*text,&match.versions) && fresh)) {
   if(valid_key && !progress->IsCancelled()) {
    auto body=fetch("https://retroachievements.org/API/API_GetGameHashes.php?i="+std::to_string(match.id)+"&y="+web_key,{});
    if(body && ParseVersions(*body,&match.versions)) {Save(path,*body);match.version_note="Official supported file labels.";}
    else match.version_note="Version lookup failed; cached labels, if any, may be outdated. Check the Web API key and connection.";
   } else match.version_note=valid_key?"Version lookup cancelled.":"Add your RetroAchievements Web API key to retrieve supported-version names (separate from emulator login).";
  } else match.version_note="Cached official supported file labels.";
  version_cache.emplace(match.id,match);return match;
 };
 OfflineAchievements::Store store(Path::Combine(EmuFolders::DataRoot,"offline-achievements"));
 progress->SetProgressRange(static_cast<u32>(report.entries.size()));
 for(u32 i=0;i<report.entries.size();i++) {
  if(progress->IsCancelled()) {report.partial=true;break;}
  auto& e=report.entries[i];if(!path.empty() && path!=e.path) continue;
  e.matches.clear();e.game_id=0;e.reason.clear();e.executable_sha256.clear();progress->SetProgressValue(i);progress->SetStatusText(e.title.c_str());
  auto disc=CDImage::Open(e.path.c_str(),false,nullptr);e.hash=disc?Achievements::GetGameHash(disc.get(), (mode==ScanMode::Advanced || !profiles.empty()) ? &e.executable_sha256 : nullptr):"";disc.reset();
  if(e.hash.empty()) {e.status="Read failed";e.reason="Could not read the PS1 executable/hash. This is not an unsupported-version verdict.";continue;}
  const u32 cached_id=store.FindGame(e.hash);
  {
   rc_api_resolve_hash_request_t params{};params.game_hash=e.hash.c_str();rc_api_request_t request{};
   if(rc_api_init_resolve_hash_request(&request,&params)!=RC_OK) {e.status="Check failed";e.reason="Could not create the hash lookup.";continue;}
   auto body=fetch(request.url,request.post_data);rc_api_destroy_request(&request);
   rc_api_resolve_hash_response_t response{};
   const bool ok=body && !progress->IsCancelled() && rc_api_process_resolve_hash_response(&response,body->c_str())==RC_OK && response.response.succeeded;
   e.game_id=ok?response.game_id:0;rc_api_destroy_resolve_hash_response(&response);
   if(!ok) {
    e.status=progress->IsCancelled()?"Not checked":(cached_id?"Downloaded; support not rechecked":"Check failed");
    e.reason=cached_id?"Downloaded local data remains available, but the current online compatibility check failed or was cancelled.":
      "Hash lookup failed or was cancelled; compatibility is unknown.";
    continue;
   }
  }
  const auto root=Path::Combine(EmuFolders::DataRoot,"offline-achievements");
  const auto dir=NXCompatibility::StoreDirectory(root,e.hash);
  const auto marker=Path::Combine(dir,"validated.txt");
  // Successful official resolution supersedes a previously prepared local variant.
  if (FileSystem::FileExists(marker.c_str()) && !FileSystem::DeleteFile(marker.c_str()))
    return "Could not invalidate an earlier profile. Check SD card permissions.";
  if (!e.game_id && source) {
    if (auto it=profiles.find(e.hash); it!=profiles.end() && it->second.executable_sha256==e.executable_sha256) {
      const auto& p=it->second;
      const auto original=store.ReadGame(p.game_id);
      const auto adapted=original ? NXCompatibility::Adapt(p,*original) : std::nullopt;
      if (adapted && OfflineAchievements::Store(dir).CacheGame(e.hash,*adapted,nullptr) &&
          Save(marker,source->digest+"\n"+e.executable_sha256)) {
        e.status="Validated local profile";e.reason="Gameplay-validated core set for this executable. Available in Local Offline Achievements.";
      } else {
        e.status="Profile needs matching set";e.reason="The validated source definition is missing or changed, or the local profile could not be saved.";
      }
      continue;
    }
  }
  const auto normalized=NormalizeTitle(e.title);
  for(const auto& m:catalog) if((e.game_id && m.id==e.game_id) || (!e.game_id && !normalized.empty() && NormalizeTitle(m.title)==normalized)) e.matches.push_back(versions(m));
  if(e.game_id) {
   const bool no_set=!e.matches.empty() && e.matches[0].achievements==0;
   e.status=no_set?"No achievement set":(store.FindGame(e.hash)?"Downloaded":"Recognized; not downloaded");
   e.reason=no_set?"The catalog lists zero published achievements for this recognized game.":"Exact disc hash recognized. Artwork failures do not change compatibility.";
  } else {
   e.status="Unrecognized disc version";
   e.reason=e.matches.empty()?"No exact hash match and no confident title match. The game's absence or lack of achievements has not been established.":
    "No exact hash match. The sets below match by title only; they are not compatible-version overrides.";
  }
 }
 if(mode==ScanMode::Advanced) {
   for(auto& e:report.entries) {
     if((!path.empty() && e.path!=path) || e.status!="Unrecognized disc version" || e.executable_sha256.empty()) continue;
     const auto match=std::find_if(report.entries.begin(),report.entries.end(),[&e](const auto& other) {
       return other.game_id && other.hash!=e.hash && other.executable_sha256==e.executable_sha256;
     });
     if(match!=report.entries.end()) {
       e.status="Executable match candidate";
       e.reason="Identical boot executable to "+match->title+". Gameplay validation is required before local activation.";
     }
     AnalyzeGameplayTrace(e,store,progress);
   }
 }
 if(progress->IsCancelled()) report.partial=true;
 const auto count=std::count_if(report.entries.begin(),report.entries.end(),[](const Entry& e){return e.status=="Unrecognized disc version";});
 if (!path.empty() && std::any_of(report.entries.begin(),report.entries.end(),[](const Entry& e){return e.status=="Not checked";})) report.partial=true;
 if(!SaveReport(report)) return "Could not save the support report. Existing report and local achievements were preserved.";
 return std::string(report.partial?"Partial report saved. ":"Report saved. ")+std::to_string(count)+" unrecognized disc versions. Open Library Achievement Support to see each title, reason and available supported versions.";
}
}
