// SPDX-License-Identifier: GPL-3.0-or-later
#include "switch_shortcuts.h"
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
static constexpr const char* RecordDirectory="sdmc:/switch/duckstation/shortcuts";
bool Create(const std::string& path,const std::string& serial,const std::string& title,
            const std::string& cover,Error* error)
{
  if(!ValidPathText(path,FS_MAX_PATH)||
     !FileSystem::FileExists(path.c_str())) {
    Error::SetString(error,"The selected game cannot be found. Select its current file or M3U playlist first."); return false;
  }
  if(!FileSystem::FileExists(InstallationPath)) {
    Error::SetString(error,"Install the candidate at sdmc:/switch/duckstation/duckstation.nro before creating HOME shortcuts."); return false;
  }
  if(!FileSystem::EnsureDirectoryExists(RecordDirectory,true)) {
    Error::SetString(error,"Cannot create the shortcut records directory. Check SD card space and permissions."); return false;
  }
  // The serial survives moves. Unidentified/homebrew images use their complete path.
  const std::string identity=Identity(path,serial);
  u8 hash[32]; sha256CalculateHash(hash,identity.data(),identity.size());
  std::string key;
  for(u8 b:hash) { char hex[3]; std::snprintf(hex,sizeof(hex),"%02x",b); key+=hex; }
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
}
