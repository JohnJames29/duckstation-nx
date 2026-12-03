// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "common/types.h"
#include <array>
#include <ctime>
#include <string>
#include <vector>

struct rc_client_t;
namespace NXTrophies {
enum class Tier : u8 { Bronze, Silver, Gold, Platinum, Unranked };
constexpr Tier Classify(u32 points)
{
  if (points >= 50) return Tier::Gold;
  if (points >= 10 && points <= 25) return Tier::Silver;
  if (points >= 1 && points <= 5) return Tier::Bronze;
  return Tier::Unranked;
}
inline constexpr const char* Names[] = {"Bronze", "Silver", "Gold", "Platinum", "Achievement"};
struct Trophy {
  u32 id = 0, points = 0;
  std::string title, description, badge_path;
  std::time_t when = 0;
  bool earned = false, hardcore = false;
  float rarity = 0;
};
struct Game {
  u32 id = 0, required = 0;
  std::string title;
  std::vector<Trophy> trophies;
  u32 Earned(bool hardcore_only = false) const;
  bool Complete(bool hardcore_only = false) const { return required && Earned(hardcore_only) == required; }
  std::array<u32, 4> TierCounts() const;
};
struct Recent { std::time_t when; Tier tier; std::string game, title; };
struct Collection {
  std::vector<Game> games;
  std::vector<Recent> recent;
  std::array<u32,4> counts{};
  u64 xp = 0;
};
Collection ReadCollection(std::string data_root, std::string account, bool unofficial = false);
void BeginServerSession(rc_client_t* client, u32 required);
void ConfirmAward(const std::string& account, u32 game, u32 achievement, bool hardcore);
void EndServerSession();
} // namespace NXTrophies
