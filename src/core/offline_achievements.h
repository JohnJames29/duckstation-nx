// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <map>
#include <string>
#include <string_view>

class Error;
namespace OfflineAchievements {
// Local-only protocol adapter for the existing rcheevos runtime. No transport,
// account token, account unlock history, or upload queue is stored here.
class Store {
public:
  explicit Store(std::string directory);
  bool CacheGame(std::string_view hash, std::string_view json, Error* error);
  std::optional<std::string> ReadGame(uint32_t id) const;
  uint32_t FindGame(std::string_view hash) const;
  std::map<uint32_t, uint32_t> GetUnlockTimes(uint32_t game) const;
  bool Unlock(uint32_t game, uint32_t achievement, uint32_t when, Error* error);
  std::string Serve(std::string_view request) const;
  static std::string Parameter(std::string_view form, std::string_view name);
  static bool ValidHash(std::string_view hash);
  static uint32_t ValidateGame(std::string_view json);
private:
  std::string m_directory;
  std::string GamePath(uint32_t id) const;
  std::string UnlockPath(uint32_t id) const;
};
}
