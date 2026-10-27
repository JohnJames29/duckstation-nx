// SPDX-License-Identifier: GPL-3.0-or-later
// Production GameList downloader, request scheduler and atomic file I/O.
// Transport replies, image decoder and the CUE host/core bridges are fixtures.
#define main library_scan_fixture_main
#include "library_scan_tests.cpp"
#undef main
#include "util/http_downloader.h"
#include "util/image.h"
#include "common/progress_callback.h"
#include "common/file_system.h"
#include "common/timer.h"
#include <chrono>
#include <thread>

namespace EmuFolders { std::string Covers; }
std::string Host::GetHTTPUserAgent() { return "DuckStation cover regression test"; }
namespace Common {
Timer::Value Timer::GetCurrentValue() { return std::chrono::steady_clock::now().time_since_epoch().count(); }
double Timer::ConvertValueToSeconds(Value v) { return std::chrono::duration<double>(std::chrono::steady_clock::duration(v)).count(); }
void Timer::NanoSleep(u64 n) { std::this_thread::sleep_for(std::chrono::nanoseconds(n)); }
}
static const std::vector<u8> test_image={0x89,'P','N','G',13,10,26,10,1,2,3,4};
RGBA8Image::RGBA8Image() = default;
bool RGBA8Image::LoadFromBuffer(const char*,const void* p,size_t n)
{ return n==test_image.size()&&std::memcmp(p,test_image.data(),n)==0; }
static int response=200;
static std::string response_type="image/png";
static std::vector<u8> response_data=test_image;
static std::vector<std::string> requested;
static bool fail_create=false,fail_request=false;
class FakeDownloader final : public HTTPDownloader {
  Request* InternalCreateRequest() override { return fail_request?nullptr:new Request; }
  bool StartRequest(Request* r) override {
    requested.push_back(r->url);r->state=Request::State::Started;return true;
  }
  void InternalPollRequests() override {
    for(auto* r:m_pending_http_requests) {
      r->status_code=response;r->content_type=response_type;r->data=response_data;r->state=Request::State::Complete;
    }
  }
  void CloseRequest(Request* r) override { delete r; }
};
std::unique_ptr<HTTPDownloader> HTTPDownloader::Create(std::string)
{ return fail_create?nullptr:std::make_unique<FakeDownloader>(); }
class Progress final : public BaseProgressCallback {
public:
  void Cancel() { m_cancelled=true; }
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
  if(argc!=3)return 2;
  const std::filesystem::path output=argv[2];
  std::filesystem::create_directories(output);
  EmuFolders::Cache=output.string();EmuFolders::DataRoot=output.string();
  lists["Files"]={argv[1]};GameList::Refresh(true);
  unsigned checks=0;
  auto check=[&](bool good){++checks;if(!good)throw std::runtime_error("cover check "+std::to_string(checks));};
  check(GameList::GetEntryCount()==1);
  const std::vector<std::string> urls={"https://fixture.invalid/covers/${serial}.png"};
  const auto folder=[&](const char* name){EmuFolders::Covers=(output/name).string();requested.clear();};
  GameList::CoverDownloadResult r;
  unsigned saves=0;
  folder("success");
  check(GameList::DownloadCovers(urls,true,nullptr,[&](const GameList::Entry*,std::string){saves++;},&r));
  check(r.saved==1&&r.failed==0&&saves==1);
  check(requested==std::vector<std::string>{"https://fixture.invalid/covers/SLES-03932.png"});
  check(FileSystem::ReadBinaryFile((std::filesystem::path(EmuFolders::Covers)/"SLES-03932.png").string().c_str()).value()==test_image);
  requested.clear();response_data={'x'};
  check(GameList::DownloadCovers(urls,true,nullptr,{},&r));
  check(r.existing==1&&r.saved==0&&requested.empty()); // Never overwrite an existing cover.
  folder("missing");response=404;
  check(GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.unavailable==1&&r.failed==0);
  folder("offline");response=HTTPDownloader::HTTP_STATUS_ERROR;
  check(!GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.failed==1&&!r.issues.empty());
  folder("timeout");response=HTTPDownloader::HTTP_STATUS_TIMEOUT;
  check(!GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.issues[0].find("timed out")!=std::string::npos);
  folder("invalid-image");response=200;response_data={'<','h','t','m','l','>'};
  check(!GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.failed==1&&r.saved==0);
  check(!FileSystem::FileExists((std::filesystem::path(EmuFolders::Covers)/"SLES-03932.png").string().c_str()));
  folder("cannot-write");{std::ofstream f(EmuFolders::Covers);f<<"existing file, not a folder";}
  check(!GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.failed==1&&requested.empty());
  folder("cancelled");Progress progress;progress.Cancel();response_data=test_image;
  check(!GameList::DownloadCovers(urls,true,&progress,{},&r));check(r.cancelled&&requested.empty());
  folder("allocation-failed");fail_request=true;
  check(!GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.failed==1&&requested.empty());fail_request=false;
  folder("init-failed");fail_create=true;
  check(!GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.failed==1&&!r.issues.empty());fail_create=false;
  check(!GameList::DownloadCovers({"https://fixture.invalid/no-token"},true,nullptr,{},&r));check(r.failed==1);
  auto* entry=const_cast<GameList::Entry*>(GameList::GetEntryByIndex(0));entry->serial.clear();
  folder("unidentified");check(GameList::DownloadCovers(urls,true,nullptr,{},&r));check(r.unidentified==1&&requested.empty());
  std::cout<<"PASS "<<checks<<" production cover workflow/scheduler/storage checks; transport and image decoder are fixtures, no native networking\n";
}
