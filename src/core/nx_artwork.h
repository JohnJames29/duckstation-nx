// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "common/types.h"
#include "util/image.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace NXArtwork {

struct CropParams
{
  bool fill_mode = true; // true = cover destination without blank bars; false = fit entire image
  float zoom = 1.0f;     // clamped [1.0f, 3.0f]
  float pan_x = 0.0f;    // clamped [-1.0f, 1.0f]
  float pan_y = 0.0f;    // clamped [-1.0f, 1.0f]
  u32 bg_rgba = 0xFF101624u;
};

struct SearchGame
{
  u32 id = 0;
  std::string name;
};

struct MediaItem
{
  u32 id = 0;
  u32 width = 0;
  u32 height = 0;
  std::string style;
  std::string url;
  std::string thumb;
};

// Pure-C++ helpers (unit-tested on host without network or Switch hardware).
struct FittedRect
{
  float x = 0.0f;
  float y = 0.0f;
  float w = 0.0f;
  float h = 0.0f;
};

inline FittedRect FitRect(float box_x, float box_y, float box_w, float box_h, float src_w, float src_h)
{
  if (box_w <= 0.0f || box_h <= 0.0f)
    return {box_x, box_y, 0.0f, 0.0f};
  if (src_w <= 0.0f || src_h <= 0.0f)
    return {box_x, box_y, box_w, box_h};
  const float scale = (box_w / src_w < box_h / src_h) ? (box_w / src_w) : (box_h / src_h);
  const float w = src_w * scale;
  const float h = src_h * scale;
  return {box_x + (box_w - w) * 0.5f, box_y + (box_h - h) * 0.5f, w, h};
}

CropParams ClampCrop(const CropParams& params);
bool RenderAdjustedImage(const RGBA8Image& src, u32 dst_w, u32 dst_h, const CropParams& params, RGBA8Image* dst);
std::string MaskApiKey(std::string_view key);
std::string TrimWhitespace(std::string_view text);
std::string UrlEncode(std::string_view text);
std::vector<SearchGame> ParseSearchGamesJson(std::string_view json);
std::vector<MediaItem> ParseMediaListJson(std::string_view json);
bool ShouldDownloadCoverForBatch(bool has_existing_cover);

// File helpers (available on Switch and host when linked with util/core).
bool SaveAdjustedCover(const RGBA8Image& src, const CropParams& params, const std::string& dest_png);
bool SaveAdjustedForwarderIcon(const RGBA8Image& src, const CropParams& params, const std::string& dest_jpg);

inline constexpr const char* ApiKeyPath = "sdmc:/switch/duckstation-nx/steamgriddb.key";
std::string LoadApiKey();
bool SaveApiKey(std::string_view key);
void ClearApiKey();
bool HasApiKey();

// Non-blocking SteamGridDB v2 client polled from UI frame loop.
class Client
{
public:
  using SearchCallback = std::function<void(bool ok, std::vector<SearchGame> games, std::string error)>;
  using MediaCallback = std::function<void(bool ok, std::vector<MediaItem> items, std::string error)>;
  using FileCallback = std::function<void(bool ok, std::string local_path, std::string error)>;

  Client();
  ~Client();

  void Poll();
  bool IsBusy() const;
  void SearchGames(std::string_view query, SearchCallback callback);
  void FetchGrids(u32 game_id, MediaCallback callback);
  void FetchHeroes(u32 game_id, MediaCallback callback);
  void DownloadToFile(std::string url, std::string dest_path, FileCallback callback);

private:
  struct Impl;
  Impl* m_impl = nullptr;
};

} // namespace NXArtwork
