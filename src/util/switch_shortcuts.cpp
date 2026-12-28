// SPDX-License-Identifier: GPL-3.0-or-later
#include "switch_shortcuts.h"
#include "switch_input_source.h"
#include "forwarder.h"
#include "ini_settings_interface.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/path.h"
#include "common/string_util.h"
#include <switch.h>
#include <algorithm>
#include <cstdio>
#include <unistd.h>

namespace SwitchShortcuts {
static constexpr const char* RecordDirectory="sdmc:/switch/duckstation-nx/shortcuts";
static std::string KeyFor(const std::string& path, const std::string& serial)
{
  const std::string identity=Identity(path,serial);
  u8 hash[32]; sha256CalculateHash(hash,identity.data(),identity.size());
  std::string key;
  for(u8 b:hash) { char hex[3]; std::snprintf(hex,sizeof(hex),"%02x",b); key+=hex; }
  return key;
}
bool PromptTitle(const std::string& path, const std::string& serial, std::string* title, Error* error)
{
  INISettingsInterface saved(Path::Combine(RecordDirectory,KeyFor(path,serial)+".ini"));
  if(saved.Load()) {
    const auto previous=saved.GetStringValue("Shortcut","Title");
    if(ValidTitle(previous)) *title=previous;
  }
  SwkbdConfig keyboard{};
  const Result created=swkbdCreate(&keyboard,0);
  if(R_FAILED(created)) {
    Error::SetStringFmt(error,"Could not open the title keyboard (0x{:08x}).",created); return false;
  }
  swkbdConfigMakePresetDefault(&keyboard);
  swkbdConfigSetHeaderText(&keyboard,"HOME shortcut title");
  swkbdConfigSetGuideText(&keyboard,"Changes the HOME name only; saves and game identity stay the same.");
  swkbdConfigSetInitialText(&keyboard,title->c_str());
  swkbdConfigSetStringLenMin(&keyboard,1);
  swkbdConfigSetStringLenMax(&keyboard,127);
  swkbdConfigSetReturnButtonFlag(&keyboard,0);
  char result[512]{};
  SwitchInputSource::RequestInputReset();
  const Result rc=swkbdShow(&keyboard,result,sizeof(result));
  swkbdClose(&keyboard);
  SwitchInputSource::RequestInputReset();
  if(R_FAILED(rc)) return false;
  if(!ValidTitle(result)) {
    Error::SetString(error,"Use a non-empty title of at most 511 UTF-8 bytes, without control characters."); return false;
  }
  *title=result;
  return true;
}
bool Create(const std::string& path,const std::string& serial,const std::string& title,
            const std::string& cover,Error* error)
{
  if(!ValidTitle(title)) {
    Error::SetString(error,"The HOME title is empty, too long, or contains control characters."); return false;
  }
  if(!ValidPathText(path,FS_MAX_PATH)||
     !FileSystem::FileExists(path.c_str())) {
    Error::SetString(error,"The selected game cannot be found. Select its current file or M3U playlist first."); return false;
  }
  if(!FileSystem::FileExists(InstallationPath)) {
    Error::SetString(error,"Install the candidate at sdmc:/switch/duckstation-nx/duckstation.nro before creating HOME shortcuts."); return false;
  }
  if(!FileSystem::EnsureDirectoryExists(RecordDirectory,true)) {
    Error::SetString(error,"Cannot create the shortcut records directory. Check SD card space and permissions."); return false;
  }
  // The serial survives moves. Unidentified/homebrew images use their complete path.
  const std::string key=KeyFor(path,serial);
  const std::string record=Path::Combine(RecordDirectory,key+".ini");
  const std::string pending=record+".pending";
  // A pending record is never consumed by the HOME loader. Preserve a previous
  // successful record if creation fails, including a user-edited recovery path.
  {
    INISettingsInterface config(pending);
    config.SetUIntValue("Shortcut","Version",1);
    config.SetStringValue("Shortcut","Path",path.c_str());
    config.SetStringValue("Shortcut","Serial",serial.c_str());
    config.SetStringValue("Shortcut","Title",title.c_str());
    if(!cover.empty()) config.SetStringValue("Shortcut","Cover",cover.c_str());
    if(!config.Save(error)) return false;
  }
  // Back up before installing: lack of SD space cannot replace a working icon
  // and only then discover that its old record cannot be preserved.
  if(FileSystem::FileExists(record.c_str())&&!FileSystem::CopyFilePath(record.c_str(),(record+".backup").c_str(),true)) {
    Error::SetString(error,"Cannot back up the previous shortcut record. Check SD card space and retry."); return false;
  }
  char message[512]{};
  const std::string art=cover.empty()?"romfs:/resources/duckstation-home-icon.jpg":cover;
  if(!forwarder_create(key,title,"DuckStation contributors",art,message,sizeof(message))) {
    Error::SetString(error,message); return false;
  }
  if(!FileSystem::RenamePath(pending.c_str(),record.c_str(),error)) return false;
  fsdevCommitDevice("sdmc");
  return true;
}
bool Resolve(std::string_view key,std::string* path,Error* error)
{
  if(!ValidKey(key)) { Error::SetString(error,"The HOME shortcut configuration is missing or invalid. Recreate the shortcut from the game library. If an existing icon cannot be updated, remove that HOME icon and create it again. DuckStation saves stay in the shared installation."); return false; }
  const std::string record=Path::Combine(RecordDirectory,std::string(key)+".ini");
  INISettingsInterface config(record);
  if(!config.Load()||config.GetUIntValue("Shortcut","Version",0u)!=1) {
    Error::SetString(error,"The HOME shortcut record is missing or invalid. Open the game library and create its shortcut again."); return false;
  }
  *path=config.GetStringValue("Shortcut","Path");
  if(!ValidPathText(*path,FS_MAX_PATH)||!FileSystem::FileExists(path->c_str())) {
    Error::SetStringFmt(error,"Game missing or moved: {}. Select the current game or M3U playlist in the library and choose Create / Update HOME Shortcut. Your saves and mappings remain in DuckStation.",*path);
    path->clear(); return false;
  }
  return true;
}
std::vector<Record> List()
{
  std::vector<Record> out;
  FileSystem::FindResultsArray results;
  if(!FileSystem::FindFiles(RecordDirectory,"*.ini",FILESYSTEM_FIND_FILES,&results))
    return out;
  for(const FILESYSTEM_FIND_DATA& fd:results) {
    const std::string stem=std::string(Path::GetFileTitle(fd.FileName));
    if(!ValidKey(stem)) continue;
    INISettingsInterface config(fd.FileName);
    if(!config.Load()||config.GetUIntValue("Shortcut","Version",0u)!=1) continue;
    Record r;
    r.key=stem;
    r.path=config.GetStringValue("Shortcut","Path");
    r.serial=config.GetStringValue("Shortcut","Serial");
    r.title=config.GetStringValue("Shortcut","Title");
    r.cover=config.GetStringValue("Shortcut","Cover");
    out.push_back(std::move(r));
  }
  std::sort(out.begin(),out.end(),[](const Record& a,const Record& b){ return a.title<b.title; });
  return out;
}
bool RemoveRecord(std::string_view key, Error* error)
{
  if(!ValidKey(key)) {
    Error::SetString(error,"Invalid shortcut record key.");
    return false;
  }
  const std::string base=Path::Combine(RecordDirectory,std::string(key)+".ini");
  const std::string pending=base+".pending";
  const std::string backup=base+".backup";
  bool removed=false;
  if(FileSystem::FileExists(base.c_str())) {
    if(!FileSystem::DeleteFile(base.c_str())) {
      Error::SetString(error,"Could not remove shortcut record file from SD card.");
      return false;
    }
    removed=true;
  }
  if(FileSystem::FileExists(pending.c_str())) FileSystem::DeleteFile(pending.c_str());
  if(FileSystem::FileExists(backup.c_str())) FileSystem::DeleteFile(backup.c_str());
  if(!removed) {
    Error::SetString(error,"Shortcut record was already removed.");
    return false;
  }
  fsdevCommitDevice("sdmc");
  return true;
}
}
