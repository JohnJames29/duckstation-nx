// SPDX-License-Identifier: GPL-3.0-or-later
// Real GameList scanning/cache and CUE/ISO I/O. The core/database/host bridges
// are constrained to the supplied CUE fixture; this does not execute a game.
#include "core/game_list.h"
#include "core/bios.h"
#include "core/host.h"
#include "core/settings.h"
#include "core/system.h"
#include "util/iso_reader.h"
#include "common/error.h"
#include "common/log.h"
#include "common/path.h"
#include "common/string_util.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <chrono>
#include <cstdlib>

void Log::Writef(const char*, const char*, LOGLEVEL, const char*, ...) {}
void Log::WriteFmtArgs(const char*, const char*, LOGLEVEL, fmt::string_view, fmt::format_args) {}
void Log::Write(const char*, const char*, LOGLEVEL, std::string_view) {}
LOGLEVEL Log::GetLogLevel() { return LOGLEVEL_ERROR; }
namespace EmuFolders { std::string Cache, DataRoot; }
static std::map<std::string,std::vector<std::string>> lists;
std::vector<std::string> Host::GetBaseStringListSetting(const char*,const char* key) { return lists[key]; }
bool System::IsExeFileName(const std::string_view&) { return false; }
bool System::IsPsfFileName(const std::string_view&) { return false; }
bool System::IsLoadableFilename(const std::string_view& path) { return StringUtil::EndsWithNoCase(path,".cue"); }
bool System::GetGameDetailsFromImage(CDImage* image,std::string* id,GameHash* hash)
{
  IsoReader iso;std::vector<u8> cnf;
  if (!iso.Open(image,1) || !iso.ReadFile("SYSTEM.CNF",&cnf)) return false;
  std::string text(cnf.begin(),cnf.end());
  if (text.find("SLES_039.32") == std::string::npos) return false;
  *id="SLES-03932";*hash=1;return true;
}
DiscRegion System::GetRegionForImage(CDImage*) { return DiscRegion::PAL; }
const GameDatabase::Entry* GameDatabase::GetEntryForGameDetails(const std::string&,u64) { return nullptr; }
bool BIOS::IsValidPSExeHeader(const BIOS::PSEXEHeader&,u32) { throw std::runtime_error("unexpected EXE"); }
DiscRegion BIOS::GetPSExeDiscRegion(const BIOS::PSEXEHeader&) { throw std::runtime_error("unexpected EXE"); }

// Only the CUE factory is real here. Other format factories cannot be called
// by this fixture but are present so the production dispatcher links unchanged.
#define UNUSED_FACTORY(name) std::unique_ptr<CDImage> CDImage::name(const char*,Error*) { throw std::runtime_error("unexpected non-CUE format"); }
UNUSED_FACTORY(OpenBinImage)
UNUSED_FACTORY(OpenCHDImage)
UNUSED_FACTORY(OpenEcmImage)
UNUSED_FACTORY(OpenMdsImage)
UNUSED_FACTORY(OpenPBPImage)
UNUSED_FACTORY(OpenDeviceImage)
std::unique_ptr<CDImage> CDImage::OpenM3uImage(const char*,bool,Error*) { throw std::runtime_error("unexpected playlist"); }
bool CDImage::IsDeviceName(const char*) { return false; }

int main(int argc,char** argv)
{
  if (argc!=3) return 2;
  const std::string cue=argv[1], output=argv[2];
  std::filesystem::create_directories(output);
  EmuFolders::DataRoot=output;EmuFolders::Cache=output;
  if (const char* count_text=std::getenv("LIBRARY_BENCH"))
  {
    const unsigned count=std::stoul(count_text);
    const auto folder=std::filesystem::path(output)/"benchmark-games";
    std::filesystem::create_directories(folder);
    std::ifstream input(cue); std::string line,contents;
    while(std::getline(input,line)) {
      if(line.rfind("FILE \"",0)==0) {
        const auto end=line.find('"',6);
        const auto track=std::filesystem::absolute(std::filesystem::path(cue).parent_path()/line.substr(6,end-6));
        line="FILE \""+track.generic_string()+line.substr(end);
      }
      contents+=line+'\n';
    }
    for(unsigned i=0;i<count;i++) {
      std::ofstream file(folder/("Game "+std::to_string(i)+".cue"));file<<contents;
    }
    lists["RecursivePaths"]={folder.string(),folder.string()}; // overlapping searches must not duplicate entries
    for(int pass=0;pass<6;pass++) {
      const auto start=std::chrono::steady_clock::now();
      GameList::Refresh(pass==0);
      const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
      if(GameList::GetEntryCount()!=count)throw std::runtime_error("benchmark entry count");
      std::cout<<"BENCH "<<(pass==0?"cold":"warm")<<" entries="<<count<<" milliseconds="<<ms<<'\n';
    }
    return 0;
  }
  unsigned checks=0;
  auto check=[&](bool good){++checks;if(!good)throw std::runtime_error("library check "+std::to_string(checks));};
  auto valid=[&](){auto lock=GameList::GetLock();check(GameList::GetEntryCount()==1);auto* entry=GameList::GetEntryForPath(cue.c_str());check(entry&&entry->serial=="SLES-03932");};
  check(GameList::IsScannableFilename(cue));
  check(!GameList::IsScannableFilename(Path::ReplaceExtension(cue,"bin")));
  lists["Files"]={cue};
  GameList::Refresh(true);valid();check(GameList::GetScanIssues().empty());
  GameList::Refresh(false,true);valid(); // cache-only startup retains the import
  GameList::Refresh(false);valid(); // restart/full scan retains the import
  lists["RecursivePaths"]={std::string(Path::GetDirectory(cue))};
  GameList::Refresh(true);valid(); // same CUE found by folder and explicit entry only once
  lists.clear();lists["Files"]={cue+".missing.cue"};
  GameList::Refresh(true);check(GameList::GetEntryCount()==0);check(GameList::GetScanIssues().size()==1);
  lists.clear();lists["RecursivePaths"]={output+"/missing-search-folder"};
  GameList::Refresh(true);check(GameList::GetScanIssues().size()==1);
  const std::string broken=output+"/missing-track.cue";
  { std::ofstream f(broken); f<<"FILE \"absent-track.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n"; }
  Error error;GameList::Entry bad_entry;
  check(!GameList::PopulateEntryFromPath(broken,&bad_entry,&error));
  check(error.GetDescription().find("absent-track.bin")!=std::string::npos);
  lists.clear();lists["Files"]={broken};GameList::Refresh(true);
  check(GameList::GetEntryCount()==0);check(GameList::GetScanIssues().size()==1);
  check(GameList::GetScanIssues()[0].find("absent-track.bin")!=std::string::npos);
  lists["Files"].clear();for(unsigned i=0;i<20;i++)lists["Files"].push_back(output+"/absent"+std::to_string(i)+".cue");
  GameList::Refresh(true);check(GameList::GetScanIssues().size()==16);
  lists.clear();lists["Files"]={cue};lists["ExcludedPaths"]={cue};
  GameList::Refresh(true);check(GameList::GetEntryCount()==0);
  lists["ExcludedPaths"].clear();GameList::Refresh(true);valid();check(GameList::GetScanIssues().empty());
  std::cout<<"PASS "<<checks<<" production CUE library/import/cache/error checks; core identity/database bridges stubbed, actual CUE/ISO/file/cache I/O\n";
  return 0;
}
