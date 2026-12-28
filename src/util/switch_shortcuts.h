// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <string_view>
#include <vector>
class Error;
namespace SwitchShortcuts {
struct Record
{
  std::string key;
  std::string path;
  std::string serial;
  std::string title;
  std::string cover;
};
inline constexpr const char* InstallationPath="sdmc:/switch/duckstation-nx/duckstation.nro";
constexpr bool ValidKey(std::string_view key) {
  if(key.size()!=64) return false;
  for(char c:key) if(!((c>='0'&&c<='9')||(c>='a'&&c<='f'))) return false;
  return true;
}
constexpr bool ValidPathText(std::string_view path, size_t capacity) {
  return !path.empty()&&path.size()<capacity&&path.find_first_of(std::string_view("\r\n\0",3))==std::string_view::npos;
}
inline std::string Identity(std::string_view path, std::string_view serial) {
  return serial.empty()?"path:"+std::string(path):"serial:"+std::string(serial);
}
inline bool ValidTitle(std::string_view title) {
  if(title.empty() || title.size() >= 512) return false;
  bool visible=false;
  for(unsigned char c:title) {
    if(c<32 || c==127) return false;
    visible |= c!=' ';
  }
  return visible;
}
// False with no error means the keyboard was cancelled; no files are changed.
bool PromptTitle(const std::string& path, const std::string& serial, std::string* title, Error* error);
bool Create(const std::string& path,const std::string& serial,const std::string& title,
            const std::string& cover,Error* error);
bool Resolve(std::string_view key,std::string* path,Error* error);
std::vector<Record> List();
bool RemoveRecord(std::string_view key, Error* error);
}
