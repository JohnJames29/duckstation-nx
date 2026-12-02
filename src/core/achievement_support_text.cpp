// SPDX-License-Identifier: GPL-3.0-or-later
#include "achievement_support.h"
#include <algorithm>
#include <ctime>

std::string AchievementSupport::DescribeReport(const Report& report)
{
  std::string text="Library Achievement Support\n";
  if (!report.checked)
    text+="Not checked yet. Use Refresh to check the library online.\n";
  else if (report.checked < 4102444800ULL)
  {
    const std::time_t time=static_cast<std::time_t>(report.checked);
    std::tm local{};
#ifdef _WIN32
    const bool valid=(localtime_s(&local,&time)==0);
#else
    const bool valid=(localtime_r(&time,&local)!=nullptr);
#endif
    char date[64]{};
    if (valid && std::strftime(date,sizeof(date),"%Y-%m-%d %H:%M:%S",&local))
      text+="Last check: "+std::string(date)+"\n";
    else
      text+="Saved check date unavailable.\n";
  }
  else
    text+="Saved check date unavailable.\n";

  const auto official=std::count_if(report.entries.begin(),report.entries.end(),[](const Entry& e){return e.game_id && e.status!="No achievement set";});
  const auto local=std::count_if(report.entries.begin(),report.entries.end(),[](const Entry& e){return e.status=="Validated local profile";});
  text+="Coverage across "+std::to_string(report.entries.size())+" library entries: "+std::to_string(official)+" official matches, "+std::to_string(local)+" validated local profiles.\n";
  if (report.partial) text+="Partial report: some games were not checked.\n";
  if (!report.note.empty()) text+=report.note+"\n";
  text+="\nUnrecognized games and failures appear first. Artwork failures are separate from compatibility.\n";
  if (report.entries.empty()) text+="\nNo disc games are currently in the library.\n";

  std::vector<const Entry*> entries;
  for (const auto& entry:report.entries) entries.push_back(&entry);
  std::stable_sort(entries.begin(),entries.end(),[](const Entry* left,const Entry* right) {
    return (left->status!="Downloaded") > (right->status!="Downloaded");
  });
  for (const Entry* entry:entries)
  {
    text+="\n--------------------------------\n"+entry->title+"\n";
    text+="Status: "+(entry->status.empty()?std::string("Not checked"):entry->status)+"\n";
    if (!entry->serial.empty()) text+="Disc: "+entry->serial+"\n";
    if (!entry->reason.empty()) text+=entry->reason+"\n";
    if (!entry->hash.empty()) text+="Disc hash: "+entry->hash+"\n";
    for (const Match& match:entry->matches)
    {
      text+=(entry->game_id?"PS1 set: ":"Possible PS1 title match: ")+match.title+"\n";
      text+="Published achievements: "+std::to_string(match.achievements)+"\n";
      if (!match.versions.empty())
      {
        text+="Official supported versions:\n";
        for (const auto& version:match.versions) text+="  - "+version+"\n";
      }
      if (!match.version_note.empty()) text+=match.version_note+"\n";
      text+="Source: https://retroachievements.org/game/"+std::to_string(match.id)+"/hashes\n";
    }
  }
  return text;
}
