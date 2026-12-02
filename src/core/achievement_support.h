// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "common/types.h"
#include <string>
#include <string_view>
#include <vector>
class ProgressCallback;
namespace AchievementSupport {
struct Match {
  u32 id=0, achievements=0;
  std::string title, version_note;
  std::vector<std::string> versions;
};
struct Entry {
  std::string path,title,serial,hash,executable_sha256,status="Not checked",reason;
  s64 modified=0,size=0;
  u32 game_id=0;
  std::vector<Match> matches;
};
struct Report { u64 checked=0; bool partial=false; std::string note; std::vector<Entry> entries; };
std::string NormalizeTitle(std::string_view title);
bool ParseCatalog(std::string_view json,std::vector<Match>* games);
bool ParseVersions(std::string_view json,std::vector<std::string>* versions);
Report CurrentReport();
// An owned, read-only UI snapshot; never returns references into a popup callback.
std::string DescribeReport(const Report& report);
enum class ScanMode { Scan, Advanced, DownloadProfiles };
std::string Refresh(ProgressCallback* progress, const std::string& path = {}, ScanMode mode = ScanMode::Scan);
}
