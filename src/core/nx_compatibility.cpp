// SPDX-License-Identifier: GPL-3.0-or-later
#include "nx_compatibility.h"
#include "offline_achievements.h"
#include "common/path.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"
#include "rc_runtime_types.h"
#include "rc_api_runtime.h"
#include <algorithm>
#include <set>

namespace NXCompatibility {
namespace {
bool Digest(std::string_view text)
{
  return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == text.npos;
}

std::string Field(const rapidjson::Value& object, const char* name)
{
  const auto it = object.FindMember(name);
  if (it == object.MemberEnd() || !it->value.IsString()) return {};
  const std::string value(it->value.GetString(), it->value.GetStringLength());
  return value.find('\0') == value.npos ? value : std::string();
}

bool Parse(rapidjson::Document& doc, std::string_view text)
{
  return !text.empty() && text.size() <= 8 * 1024 * 1024 && text.find('\0') == text.npos &&
         !doc.Parse<rapidjson::kParseValidateEncodingFlag>(text.data(), text.size()).HasParseError() && doc.IsObject();
}
}

std::optional<Source> ParseSource(std::string_view address)
{
  constexpr std::string_view pin = "#sha256=";
  const auto split = address.find('#');
  if (split == address.npos || !address.starts_with("https://") || address.substr(split, pin.size()) != pin ||
      !Digest(address.substr(split + pin.size())) || address.size() > 2048) return {};
  const auto url = address.substr(0, split);
  const auto host_end = url.find('/', 8);
  if (host_end == url.npos || host_end == 8 || url.find_first_of("@?#\\ \t\r\n") != url.npos) return {};
  return Source{std::string(url), std::string(address.substr(split + pin.size()))};
}

std::optional<Profiles> ParseDatabase(std::string_view json)
{
  rapidjson::Document doc;
  if (!Parse(doc, json) || Field(doc,"kind") != "duckstation-nx-gameplay-validated" ||
      !doc.HasMember("schema") || !doc["schema"].IsUint() || doc["schema"].GetUint() != 1 ||
      !doc.HasMember("profiles") || !doc["profiles"].IsArray()) return {};
  Profiles profiles;
  for (const auto& row : doc["profiles"].GetArray()) {
    if (!row.IsObject() || !row.HasMember("game_id") || !row["game_id"].IsUint() ||
        !row.HasMember("tested_core") || !row["tested_core"].IsArray()) return {};
    const auto hash = Field(row,"target_hash");
    Profile p;
    p.game_id = row["game_id"].GetUint();
    p.executable_sha256 = Field(row,"executable_sha256");
    p.patch_sha256 = Field(row,"patch_sha256");
    p.evidence_sha256 = Field(row,"gameplay_evidence_sha256");
    if (!OfflineAchievements::Store::ValidHash(hash) || !p.game_id || !Digest(p.executable_sha256) ||
        !Digest(p.patch_sha256) || !Digest(p.evidence_sha256)) return {};
    for (const auto& entry : row["tested_core"].GetArray()) {
      if (!entry.IsObject() || !entry.HasMember("id") || !entry["id"].IsUint() || !entry["id"].GetUint()) return {};
      const auto condition = Field(entry,"condition");
      if (condition.empty() || condition.size() > 65535 || rc_trigger_size(condition.c_str()) <= 0 ||
          !p.conditions.emplace(entry["id"].GetUint(),condition).second) return {};
    }
    if (p.conditions.empty() || !profiles.emplace(hash,std::move(p)).second) return {};
  }
  return profiles;
}

std::optional<std::string> Adapt(const Profile& profile, std::string_view original_patch)
{
  if (SHA256(original_patch) != profile.patch_sha256 ||
      OfflineAchievements::Store::ValidateGame(original_patch) != profile.game_id) return {};
  rapidjson::Document doc;
  if (!Parse(doc, original_patch) || !doc.HasMember("PatchData") || !doc["PatchData"].IsObject()) return {};
  auto& patch = doc["PatchData"];
  if (!patch.HasMember("Achievements") || !patch["Achievements"].IsArray()) return {};
  auto& achievements = patch["Achievements"];
  std::set<u32> covered;
  for (auto it = achievements.Begin(); it != achievements.End();) {
    if (!it->IsObject() || !it->HasMember("Flags") || !(*it)["Flags"].IsUint()) return {};
    if ((*it)["Flags"].GetUint() != RC_ACHIEVEMENT_CATEGORY_CORE) {
      it = achievements.Erase(it);
      continue;
    }
    if (!it->HasMember("ID") || !(*it)["ID"].IsUint() || !it->HasMember("MemAddr")) return {};
    const auto id = (*it)["ID"].GetUint();
    const auto rule = profile.conditions.find(id);
    if (rule == profile.conditions.end() || !covered.insert(id).second) return {};
    (*it)["MemAddr"].SetString(rule->second.c_str(),doc.GetAllocator());
    ++it;
  }
  if (covered.empty() || covered.size() != profile.conditions.size()) return {};
  if (patch.HasMember("Leaderboards")) patch["Leaderboards"].SetArray();
  if (patch.HasMember("RichPresencePatch")) patch["RichPresencePatch"].SetString("");
  rapidjson::StringBuffer buf;
  rapidjson::Writer<rapidjson::StringBuffer> writer(buf);
  doc.Accept(writer);
  return std::string(buf.GetString(),buf.GetSize());
}

std::string StoreDirectory(const std::string& root, const std::string& hash)
{
  return OfflineAchievements::Store::ValidHash(hash) ? Path::Combine(root,"compatibility/sets/" + hash) : std::string();
}
}
