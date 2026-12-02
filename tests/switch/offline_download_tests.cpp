// SPDX-License-Identifier: GPL-3.0-or-later
// Production download workflow, HTTP scheduler, CUE reader and atomic storage.
// Transport and executable hash are fixtures; no real account/network/game.
#define main library_fixture_main
#include "library_scan_tests.cpp"
#undef main
#include "offline_achievement_fixture.h"
#include "core/achievements.h"
#include "core/achievement_support.h"
#include "core/nx_compatibility.h"
#include "common/string_util.h"
#include "core/offline_achievements.h"
#include "util/http_downloader.h"
#include "util/image.h"
#include "common/timer.h"
#include <thread>
// Unused cover workflow is also in game_list.cpp; no cover decoding runs here.
namespace EmuFolders { std::string Covers; }
RGBA8Image::RGBA8Image() = default;
bool RGBA8Image::LoadFromBuffer(const char*,const void*,size_t) { return false; }
static bool credentials=true,network_fail=false,badge_fail=false,unsupported=false,bad_patch=false;
static bool web_key=false,no_achievements=false,cancel_lookup=false;
static std::vector<std::string> requests;
static std::string manifest_source, manifest;
static void CancelProgress(ProgressCallback* progress);
std::string Host::GetHTTPUserAgent() { return "offline-achievement-regression"; }
std::string Host::GetBaseStringSettingValue(const char*,const char* key,const char*)
{
 if(std::string(key)=="CompatibilitySource") return manifest_source;
 if(std::string(key)=="WebAPIKey") return web_key?"FixtureWebKey":"";
 return credentials ? (std::string(key)=="Token" ? "unit-test-token" : "TestUser") : "";
}
std::string Achievements::GetGameHash(CDImage*,std::string* executable) {
 if(executable)*executable=std::string(64,'e');
 return std::string(32,'a');
}
extern "C" unsigned char* SHA256(const unsigned char*,size_t,unsigned char*);
std::string NXCompatibility::SHA256(std::string_view bytes) {
 unsigned char digest[32];::SHA256(reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size(),digest);
 return StringUtil::EncodeHex(digest,sizeof(digest));
}
namespace Common {
Timer::Value Timer::GetCurrentValue() { return std::chrono::steady_clock::now().time_since_epoch().count(); }
double Timer::ConvertValueToSeconds(Value v) { return std::chrono::duration<double>(std::chrono::steady_clock::duration(v)).count(); }
void Timer::NanoSleep(u64 n) { std::this_thread::sleep_for(std::chrono::nanoseconds(n)); }
}
class FakeDownloader final : public HTTPDownloader {
 Request* InternalCreateRequest() override { return new Request; }
 bool StartRequest(Request* r) override {
   requests.push_back(r->post_data.empty()?"image":OfflineAchievements::Store::Parameter(r->post_data,"r"));
   if(cancel_lookup && OfflineAchievements::Store::Parameter(r->post_data,"r")=="gameid" && r->progress) CancelProgress(r->progress);
   r->state=Request::State::Started;return true;
 }
 void InternalPollRequests() override {
   for(auto* r:m_pending_http_requests) {
     std::string body;
     const auto action=OfflineAchievements::Store::Parameter(r->post_data,"r");
     if(r->url=="https://fixture.invalid/profiles") body=manifest;
     else if(action=="gameid") body=unsupported ? R"({"Success":true,"GameID":0})" : R"({"Success":true,"GameID":42})";
     else if(action=="systemgames") body=no_achievements?
       R"({"Success":true,"Response":[{"ID":42,"Title":"Pink Panther: Pinkadelic Pursuit","NumAchievements":0}]})":
       R"({"Success":true,"Response":[{"ID":16599,"Title":"Pink Panther: Pinkadelic Pursuit","NumAchievements":38}]})";
     else if(action=="patch") body=bad_patch ? R"({"Success":false,"Error":"Invalid login"})" : definition;
     else if(r->url.find("API_GetGameHashes.php")!=std::string::npos) body=R"json({"Results":[{"Name":"Pink Panther - Pinkadelic Pursuit (USA)","MD5":"89845f204552381fef97a4db1e4dc568","Labels":["redump"],"PatchUrl":null}]})json";
     else body=std::string("\x89PNG\r\n\x1a\nfixture",15);
     r->status_code=(network_fail || (badge_fail && action.empty()))?500:200;
     r->data.assign(body.begin(),body.end());r->state=Request::State::Complete;
   }
 }
 void CloseRequest(Request* r) override { delete r; }
};
std::unique_ptr<HTTPDownloader> HTTPDownloader::Create(std::string) { return std::make_unique<FakeDownloader>(); }
class Progress final : public BaseProgressCallback {
public:
 void Cancel() {m_cancelled=true;}
 void SetTitle(const char*) override {}
 void DisplayError(const char*) override {}
 void DisplayWarning(const char*) override {}
 void DisplayInformation(const char*) override {}
 void DisplayDebugMessage(const char*) override {}
 void ModalError(const char*) override {}
 bool ModalConfirmation(const char*) override { return false; }
 void ModalInformation(const char*) override {}
};
static void CancelProgress(ProgressCallback* progress) { static_cast<Progress*>(progress)->Cancel(); }
int main(int argc,char** argv)
{
 if(argc!=3) return 2;
 const std::filesystem::path root=argv[2];std::filesystem::create_directories(root);
 auto folder=[&](const char* name) {
   EmuFolders::DataRoot=(root/name).string();EmuFolders::Cache=(root/name/"cache").string();
   std::filesystem::create_directories(EmuFolders::Cache);requests.clear();
 };
 folder("scan");lists["Files"]={argv[1]};GameList::Refresh(true);
 unsigned checks=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("download check "+std::to_string(checks+1));checks++;};
 auto run=[](){Progress p;return Achievements::DownloadLibrary(&p);};
 credentials=false;check(run().find("Sign in")!=std::string::npos);check(requests.empty());credentials=true;
 folder("cancel");Progress cancelled;cancelled.Cancel();check(Achievements::DownloadLibrary(&cancelled).find("Cancelled")!=std::string::npos);check(requests.empty());
 folder("network");network_fail=true;check(run().find("Network request failed")!=std::string::npos);network_fail=false;
 folder("unsupported");unsupported=true;check(run().find("1 not recognized")!=std::string::npos);unsupported=false;
 folder("invalid-definition");bad_patch=true;check(run().find("valid PS1 achievement set")!=std::string::npos);bad_patch=false;
 check(OfflineAchievements::Store(Path::Combine(EmuFolders::DataRoot,"offline-achievements")).FindGame(std::string(32,'a'))==0);
 folder("good");check(run().find("1 library entries ready")!=std::string::npos);check(requests.size()==5);
 OfflineAchievements::Store store(Path::Combine(EmuFolders::DataRoot,"offline-achievements"));check(store.FindGame(std::string(32,'a'))==42);
 Error error;check(store.Unlock(42,100,123,&error));
 requests.clear();check(run().find("1 library entries ready")!=std::string::npos);check(requests.empty());
 check(store.Serve("r=startsession&g=42").find("\"ID\":100")!=std::string::npos);
 folder("missing-badges");badge_fail=true;check(run().find("3 badges unavailable")!=std::string::npos);badge_fail=false;
 check(OfflineAchievements::Store(Path::Combine(EmuFolders::DataRoot,"offline-achievements")).FindGame(std::string(32,'a'))==42);
 requests.clear();check(run().find("0 badges unavailable")!=std::string::npos);check(requests.size()==3);
 std::cout<<"PASS "<<checks<<" production batch-download checks: no credentials, cancel, network failure, unsupported hash, invalid definitions, cache reuse, persistent unlock preservation and missing badge retry. Transport/hash are fixtures.\n";
 using namespace AchievementSupport;
 auto* entry=const_cast<GameList::Entry*>(GameList::GetEntryByIndex(0));
 entry->title="Pink Panther - Pinkadelic Pursuit (Europe) (En,Fr,De,Es,It)";
 check(NormalizeTitle(entry->title)==NormalizeTitle("Pink Panther: Pinkadelic Pursuit"));
 check(NormalizeTitle("Crash Bash")!=NormalizeTitle("Crash Bandicoot"));
 std::vector<Match> catalog;std::vector<std::string> names;
 check(!ParseCatalog("<html>unavailable</html>",&catalog));
 check(!ParseVersions(R"({"Results":[{"Name":"USA","MD5":"../unsafe"}]})",&names));
 check(!ParseCatalog(R"({"Success":false,"Response":[]})",&catalog));
 check(HTTPDownloader::GetSafeURL("https://example.test/data?y=secret&i=42")=="https://example.test/data");
 auto refresh=[](){Progress p;return AchievementSupport::Refresh(&p);};
 folder("support");unsupported=true;
 check(CurrentReport().entries[0].status=="Not checked");
 check(refresh().find("1 unrecognized")!=std::string::npos);
 auto report=CurrentReport();check(report.entries.size()==1);check(report.entries[0].serial=="SLES-03932");
 check(report.entries[0].status=="Unrecognized disc version");check(report.entries[0].matches.size()==1);
 check(report.entries[0].matches[0].versions.empty());check(report.entries[0].matches[0].version_note.find("Web API key")!=std::string::npos);
 check(report.entries[0].hash==std::string(32,'a'));
 web_key=true;requests.clear();check(refresh().find("Report saved")!=std::string::npos);
 report=CurrentReport();check(report.entries[0].matches[0].versions==std::vector<std::string>{"Pink Panther - Pinkadelic Pursuit (USA)"});
 check(report.entries[0].status=="Unrecognized disc version");
 check(OfflineAchievements::Store(Path::Combine(EmuFolders::DataRoot,"offline-achievements")).FindGame(std::string(32,'a'))==0);
 web_key=false;requests.clear();report=CurrentReport();check(requests.empty());check(!report.entries[0].matches[0].versions.empty());
 network_fail=true;refresh();check(CurrentReport().entries[0].status=="Check failed");network_fail=false;
 refresh();check(CurrentReport().entries[0].matches[0].versions.size()==1);
 requests.clear();Progress pre_cancel;pre_cancel.Cancel();check(AchievementSupport::Refresh(&pre_cancel).find("preserved")!=std::string::npos);check(requests.empty());
 auto timestamp=entry->last_modified_time;entry->last_modified_time++;check(CurrentReport().entries[0].status=="Not checked");entry->last_modified_time=timestamp;
 folder("support-cancel");cancel_lookup=true;refresh();cancel_lookup=false;
 check(CurrentReport().partial);check(CurrentReport().entries[0].status=="Not checked");
 folder("support-no-set");unsupported=false;no_achievements=true;refresh();
 check(CurrentReport().entries[0].status=="No achievement set");no_achievements=false;
 folder("support-downloaded");OfflineAchievements::Store downloaded(Path::Combine(EmuFolders::DataRoot,"offline-achievements"));
 check(downloaded.CacheGame(std::string(32,'a'),definition,&error));check(downloaded.Unlock(42,100,123,&error));refresh();
 check(CurrentReport().entries[0].status=="Downloaded");check(downloaded.Serve("r=startsession&g=42").find("\"ID\":100")!=std::string::npos);
 network_fail=true;refresh();check(CurrentReport().entries[0].status=="Downloaded; support not rechecked");network_fail=false;
 std::cout<<"PASS "<<checks-19<<" production support-report/redaction checks: regional mismatch, official version labels, no forced mapping, offline cache, network errors, cancellation, changed entries and unlock preservation. Server/hash replies are fixtures.\n";
 folder("compatibility-sandbox");
 const std::string target(32,'a'), official_hash(32,'b');
 auto& pjson=manifest;
 pjson=R"({"schema":1,"kind":"duckstation-nx-gameplay-validated","profiles":[{"game_id":42,"target_hash":")"+target+
 R"(","executable_sha256":")"+std::string(64,'e')+R"(","patch_sha256":")"+NXCompatibility::SHA256(definition)+
 R"(","gameplay_evidence_sha256":")"+std::string(64,'f')+R"(","tested_core":[{"id":100,"condition":"0xH000007=1"}]}]})";
 manifest_source="https://fixture.invalid/profiles#sha256="+NXCompatibility::SHA256(manifest);
 check(!NXCompatibility::ParseSource("http://fixture.invalid/profiles#sha256="+std::string(64,'a')));
 check(!NXCompatibility::ParseDatabase(R"({"kind":"draft","schema":1,"profiles":[]})"));
 check(!NXCompatibility::ParseDatabase(R"({"kind":"fixture","schema":1,"profiles":[]})"));
 const auto profiles=NXCompatibility::ParseDatabase(pjson); check(profiles && profiles->size()==1);
 auto profile=profiles->at(target);
 check(NXCompatibility::Adapt(profile,definition)->find("0xH000007=1")!=std::string::npos);
 check(!NXCompatibility::Adapt(profile,std::string(definition)+" "));
 profile.conditions.clear();check(!NXCompatibility::Adapt(profile,definition));
 profile=profiles->at(target);profile.conditions.emplace(101,"0xH000001=1");check(!NXCompatibility::Adapt(profile,definition));
 OfflineAchievements::Store source_set(Path::Combine(EmuFolders::DataRoot,"offline-achievements"));
 check(source_set.CacheGame(official_hash,definition,&error));check(source_set.Unlock(42,100,11,&error));
 unsupported=true;Progress single;
 check(AchievementSupport::Refresh(&single,entry->path).find("Report saved")!=std::string::npos);
 check(CurrentReport().entries[0].status=="Validated local profile");
 const auto variant_dir=NXCompatibility::StoreDirectory(Path::Combine(EmuFolders::DataRoot,"offline-achievements"),target);
 OfflineAchievements::Store variant(variant_dir);
 check(variant.FindGame(target)==42);check(variant.GetUnlockTimes(42).empty());check(source_set.FindGame(target)==0);
 check(variant.Unlock(42,100,22,&error));check(source_set.GetUnlockTimes(42).at(100)==11);
 check(source_set.ReadGame(42)==definition);
 unsupported=false;refresh();check(CurrentReport().entries[0].game_id==42);
 check(!std::filesystem::exists(variant_dir+"/validated.txt"));check(variant.GetUnlockTimes(42).at(100)==22);
 manifest_source.back()=manifest_source.back()=='0'?'1':'0';
 check(AchievementSupport::Refresh(&single,{},ScanMode::DownloadProfiles).find("failed verification")!=std::string::npos);
 manifest_source.clear();check(AchievementSupport::Refresh(&single,{},ScanMode::DownloadProfiles).find("Configure")!=std::string::npos);
 std::cout<<"PASS compatibility fixtures: official precedence, pinned database, coverage, adapted conditions, isolated progress, revocation and invalid downloads. No production profiles.\n";

 const std::string traces=R"([{"reference":{"1":[0,0,1]},"target":{"7":[0,0,1],"8":[0,1,0]},"unlock_frame":2},{"reference":{"1":[0,0,0]},"target":{"7":[0,0,0],"8":[1,1,1]},"unlock_frame":-1}])";
 check(NXCompatibility::SuggestCondition("0xH000001=1",traces)=="0xH000007=1");
 auto ambiguous=traces;auto at=ambiguous.find("[0,1,0]");ambiguous.replace(at,7,"[0,0,1]");
 at=ambiguous.find("[1,1,1]");ambiguous.replace(at,7,"[0,0,0]");check(!NXCompatibility::SuggestCondition("0xH000001=1",ambiguous));
 auto wrong=traces;at=wrong.find(":2}");check(at!=std::string::npos);wrong[at+1]='1';check(!NXCompatibility::SuggestCondition("0xH000001=1",wrong));
 check(!NXCompatibility::SuggestCondition("I:0xH000001_0xH000002=1",traces));
 std::cout<<"PASS direct-byte trace replay, ambiguous address rejection, negative controls and unsupported indirect conditions.\n";

}
