// SPDX-License-Identifier: GPL-3.0-or-later
// Production download workflow, HTTP scheduler, CUE reader and atomic storage.
// Transport and executable hash are fixtures; no real account/network/game.
#define main library_fixture_main
#include "library_scan_tests.cpp"
#undef main
#include "offline_achievement_fixture.h"
#include "core/achievements.h"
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
static std::vector<std::string> requests;
std::string Host::GetHTTPUserAgent() { return "offline-achievement-regression"; }
std::string Host::GetBaseStringSettingValue(const char*,const char* key,const char*)
{ return credentials ? (std::string(key)=="Token" ? "unit-test-token" : "TestUser") : ""; }
std::string Achievements::GetGameHash(CDImage*) { return std::string(32,'a'); }
namespace Common {
Timer::Value Timer::GetCurrentValue() { return std::chrono::steady_clock::now().time_since_epoch().count(); }
double Timer::ConvertValueToSeconds(Value v) { return std::chrono::duration<double>(std::chrono::steady_clock::duration(v)).count(); }
void Timer::NanoSleep(u64 n) { std::this_thread::sleep_for(std::chrono::nanoseconds(n)); }
}
class FakeDownloader final : public HTTPDownloader {
 Request* InternalCreateRequest() override { return new Request; }
 bool StartRequest(Request* r) override {
   requests.push_back(r->post_data.empty()?"image":OfflineAchievements::Store::Parameter(r->post_data,"r"));
   r->state=Request::State::Started;return true;
 }
 void InternalPollRequests() override {
   for(auto* r:m_pending_http_requests) {
     std::string body;
     const auto action=OfflineAchievements::Store::Parameter(r->post_data,"r");
     if(action=="gameid") body=unsupported ? R"({"Success":true,"GameID":0})" : R"({"Success":true,"GameID":42})";
     else if(action=="patch") body=bad_patch ? R"({"Success":false,"Error":"Invalid login"})" : definition;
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
}
