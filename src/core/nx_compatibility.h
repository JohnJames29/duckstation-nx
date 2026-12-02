// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "common/types.h"
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace NXCompatibility {
struct Profile {
  u32 game_id = 0;
  std::string executable_sha256, patch_sha256, evidence_sha256;
  std::map<u32, std::string> conditions;
};
using Profiles = std::map<std::string, Profile>;
struct Source { std::string url, digest; };
std::optional<Source> ParseSource(std::string_view address);
std::optional<Profiles> ParseDatabase(std::string_view json);
std::optional<std::string> SuggestCondition(std::string_view condition, std::string_view trace);
std::string SHA256(std::string_view bytes);
std::optional<std::string> Adapt(const Profile& profile, std::string_view original_patch);
std::string StoreDirectory(const std::string& root, const std::string& target_hash);
}
