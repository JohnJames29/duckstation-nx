// SPDX-License-Identifier: GPL-3.0-or-later
// Real local store + rcheevos client/runtime/parser; synthetic PS1 memory only.
#include "core/offline_achievements.h"
#include "core/nx_trophies.h"
namespace EmuFolders {std::string DataRoot, Cache;}
#include "common/error.h"
#include "common/log.h"
#include "rc_client.h"
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
std::string switch_program_path;
void Log::Writef(const char*,const char*,LOGLEVEL,const char*,...) {}
void Log::WriteFmtArgs(const char*,const char*,LOGLEVEL,fmt::string_view,fmt::format_args) {}
void Log::Write(const char*,const char*,LOGLEVEL,std::string_view) {}
using OfflineAchievements::Store;
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) throw std::runtime_error("line "+std::to_string(__LINE__)+": " #x); } while(0)
const std::string hash(32,'a');
#include "offline_achievement_fixture.h"
struct Context { Store* store; std::array<uint8_t,16> memory{}; unsigned unlocks=0; unsigned requests=0; bool loaded=false; };
uint32_t read_memory(uint32_t address,uint8_t* buffer,uint32_t size,rc_client_t* client)
{
 auto* ctx=static_cast<Context*>(rc_client_get_userdata(client));
 if (address>ctx->memory.size() || size>ctx->memory.size()-address) return 0;
 memcpy(buffer,ctx->memory.data()+address,size);return size;
}
void server(const rc_api_request_t* req,rc_client_server_callback_t callback,void* data,rc_client_t* client)
{
 auto* ctx=static_cast<Context*>(rc_client_get_userdata(client));ctx->requests++;
 CHECK(std::string(req->post_data).find("real-account-token")==std::string::npos);
 auto body=ctx->store->Serve(req->post_data);
 const rc_api_server_response_t response{body.data(),body.size(),200};callback(&response,data);
}
void event(const rc_client_event_t* e,rc_client_t* client)
{
 if(e->type!=RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED) return;
 auto* ctx=static_cast<Context*>(rc_client_get_userdata(client));ctx->unlocks++;
 Error error;CHECK(ctx->store->Unlock(42,e->achievement->id,123,&error));
}
void login(int result,const char*,rc_client_t*,void*) { CHECK(result==RC_OK); }
void loaded(int result,const char*,rc_client_t* client,void*)
{
 CHECK(result==RC_OK);static_cast<Context*>(rc_client_get_userdata(client))->loaded=true;
}
rc_client_t* boot(Context& ctx,const std::string& game_hash=hash)
{
 auto* client=rc_client_create(read_memory,server);CHECK(client);
 rc_client_set_userdata(client,&ctx);rc_client_set_event_handler(client,event);
 rc_client_set_hardcore_enabled(client,0);
 rc_client_begin_login_with_token(client,"LocalOffline","local-only",login,nullptr);
 CHECK(rc_client_get_user_info(client));
 rc_client_begin_load_game(client,game_hash.c_str(),loaded,nullptr);
 CHECK(ctx.loaded);CHECK(rc_client_get_game_info(client)->id==42);
 return client;
}
int main(int argc,char** argv)
{
 try {
  CHECK(argc==2);std::filesystem::create_directories(argv[1]);Store store(argv[1]);Error error;
  CHECK(Store::ValidHash(hash));CHECK(!Store::ValidHash("../../settings.ini"));
  CHECK(!Store::ValidHash(std::string(32,'A')));
  CHECK(Store::ValidateGame(definition)==42);CHECK(!Store::ValidateGame("<html>error</html>"));
  CHECK(store.CacheGame(hash,definition,&error));CHECK(store.FindGame(hash)==42);
  CHECK(!store.CacheGame(hash,"{\"Success\":false}",&error));CHECK(store.FindGame(hash)==42);
  CHECK(!store.CacheGame("../unsafe",definition,&error));
  CHECK(store.Serve("r=unknown").find("unavailable")!=std::string::npos);
  CHECK(Store::Parameter("r=gameid&m=abc","m")=="abc");
  CHECK(store.Serve("r=patch&g=99").find("Download")!=std::string::npos);
  CHECK(!store.Unlock(0,100,123,&error));
  Context first{&store};auto* client=boot(first);
  std::vector<uint8_t> old_state(rc_client_progress_size(client));
  CHECK(rc_client_serialize_progress(client,old_state.data())==RC_OK);
  rc_client_do_frame(client);first.memory[1]=1;rc_client_do_frame(client);
  CHECK(first.unlocks==1);CHECK(rc_client_get_achievement_info(client,100)->state==RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED);
  CHECK(rc_client_deserialize_progress(client,old_state.data())==RC_OK);
  CHECK(rc_client_get_achievement_info(client,100)->state==RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED);
  for(int n=0;n<5;n++) rc_client_do_frame(client);
  CHECK(first.unlocks==1);rc_client_destroy(client);
  // Destroying both runtime and store models an application restart, with no server.
  Store restarted(argv[1]);Context second{&restarted};client=boot(second);
  CHECK(rc_client_get_achievement_info(client,100)->state==RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED);
  second.memory[1]=1;rc_client_do_frame(client);CHECK(second.unlocks==0);
  rc_client_user_game_summary_t summary{};rc_client_get_user_game_summary(client,&summary);
  CHECK(summary.num_unlocked_achievements==1);CHECK(summary.points_unlocked==5);
  rc_client_reset(client);rc_client_do_frame(client);CHECK(second.unlocks==0);
  rc_client_destroy(client);
  // A regional hash may share a set, and refreshing definitions must not reset local unlocks.
  const std::string region(32,'b');CHECK(restarted.CacheGame(region,definition,&error));
  Context third{&restarted};client=boot(third,region);
  CHECK(rc_client_get_achievement_info(client,100)->state==RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED);
  rc_client_destroy(client);
  const auto progress=std::filesystem::path(argv[1])/"progress/42.txt";
  std::ifstream f(progress);std::string text((std::istreambuf_iterator<char>(f)),{});CHECK(text=="100 123\n");
  CHECK(restarted.Unlock(42,100,456,&error));
  std::ifstream f2(progress);std::string text2((std::istreambuf_iterator<char>(f2)),{});CHECK(text==text2);
  std::ofstream(std::filesystem::path(argv[1])/"games/42.json")<<"bad data";
  CHECK(!restarted.ReadGame(42));CHECK(!restarted.FindGame(hash));
  CHECK(restarted.CacheGame(hash,definition,&error));
  std::cout<<"PASS "<<checks<<" real rcheevos/local store checks: offline load/trigger, restart persistence, duplicates, regional hashes, safe cache repair, reset and validation. No native network/hardware.\n";

  using namespace NXTrophies;
  CHECK(Classify(0)==Tier::Unranked && Classify(1)==Tier::Bronze && Classify(5)==Tier::Bronze);
  CHECK(Classify(6)==Tier::Unranked && Classify(9)==Tier::Unranked && Classify(10)==Tier::Silver && Classify(25)==Tier::Silver);
  CHECK(Classify(26)==Tier::Unranked && Classify(49)==Tier::Unranked && Classify(50)==Tier::Gold);
  EmuFolders::DataRoot=std::string(argv[1])+"/projection";
  EmuFolders::Cache=EmuFolders::DataRoot+"/cache";
  Store fixture(EmuFolders::DataRoot+"/offline-achievements");CHECK(fixture.CacheGame(hash,definition,&error));
  auto local=ReadCollection(EmuFolders::DataRoot,"");
  CHECK(local.games.size()==1 && !local.games[0].Complete() && local.recent.empty());
  CHECK(fixture.Unlock(42,100,500,&error));CHECK(fixture.Unlock(42,100,600,&error));
  local=ReadCollection(EmuFolders::DataRoot,"");
  CHECK((local.counts==std::array<u32,4>{1,0,0,1}));CHECK(local.xp==105 && local.recent.size()==2);
  CHECK(local.recent[0].when==500 && local.games[0].trophies[0].description=="Set byte one");
  CHECK(local.games[0].Complete() && !local.games[0].Complete(true));
  CHECK(ReadCollection(EmuFolders::DataRoot,"",true).games.empty());
  CHECK(ReadCollection(EmuFolders::DataRoot,"OtherAccount").games.empty());
  Context account_fixture{&fixture};client=boot(account_fixture);
  BeginServerSession(client,1);
  ConfirmAward("WrongAccount",42,100,true);ConfirmAward("LocalOffline",91,100,true);
  auto account=ReadCollection(EmuFolders::DataRoot,"localoffline");
  CHECK(account.games.size()==1 && !account.games[0].Complete(true));
  ConfirmAward("LocalOffline",42,100,true);ConfirmAward("LocalOffline",42,100,true);
  EndServerSession();rc_client_destroy(client);
  account=ReadCollection(EmuFolders::DataRoot,"LOCALOFFLINE");
  CHECK(account.games.size()==1 && account.games[0].Complete(true));
  CHECK(account.xp==105 && account.counts==local.counts);
  CHECK(!ReadCollection(EmuFolders::DataRoot,"").games[0].Complete(true));
  std::cout<<"PASS trophy tier boundaries, Platinum, retroactive unlocks, account isolation, verification, duplicate awards and persistence.\n";
 } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
