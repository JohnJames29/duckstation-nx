// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nx_artwork.h"

#include <cassert>
#include <cstdio>

// Minimal RGBA8Image method stubs when compiling NX_ARTWORK_CORE_ONLY without libpng/libjpeg.
RGBA8Image::RGBA8Image() = default;
RGBA8Image::RGBA8Image(u32 width, u32 height) : Image(width, height) {}
RGBA8Image::RGBA8Image(u32 width, u32 height, const u32* pixels) : Image(width, height, pixels) {}
RGBA8Image::RGBA8Image(u32 width, u32 height, std::vector<u32> pixels) : Image(width, height, std::move(pixels)) {}
RGBA8Image::RGBA8Image(const RGBA8Image& copy) : Image(copy) {}
RGBA8Image::RGBA8Image(RGBA8Image&& move) : Image(move) {}
RGBA8Image& RGBA8Image::operator=(const RGBA8Image& copy) { Image<u32>::operator=(copy); return *this; }
RGBA8Image& RGBA8Image::operator=(RGBA8Image&& move) { Image<u32>::operator=(move); return *this; }

int main()
{
  // 1. Key masking & trimming
  assert(NXArtwork::MaskApiKey("") == "Not configured");
  assert(NXArtwork::MaskApiKey("   \r\n") == "Not configured");
  assert(NXArtwork::MaskApiKey("abc") == "****");
  assert(NXArtwork::MaskApiKey("  my_secret_key_9876\n") == "****9876");
  assert(NXArtwork::UrlEncode("Crash Bandicoot: Warped!") == "Crash%20Bandicoot%3A%20Warped%21");

  // 2. Non-overwrite policy
  assert(NXArtwork::ShouldDownloadCoverForBatch(false) == true);
  assert(NXArtwork::ShouldDownloadCoverForBatch(true) == false);

  // 3. Crop clamping
  const NXArtwork::CropParams clamped = NXArtwork::ClampCrop({true, 99.0f, -5.0f, 5.0f, 0xFF000000u});
  assert(clamped.zoom == 3.0f);
  assert(clamped.pan_x == -1.0f);
  assert(clamped.pan_y == 1.0f);

  // 4. Fill mode on 16:9 image -> 512x512 square (no dead background bars, center stays red, left/right pan works)
  RGBA8Image wide(160, 90);
  for (u32 y = 0; y < 90; y++)
    for (u32 x = 0; x < 160; x++)
      wide.SetPixel(x, y, x < 40 ? 0xFFFF0000u : (x >= 120 ? 0xFF00FF00u : 0xFF0000FFu));

  RGBA8Image fill_center;
  assert(NXArtwork::RenderAdjustedImage(wide, 64, 64, {true, 1.0f, 0.0f, 0.0f, 0xFF112233u}, &fill_center));
  assert(fill_center.GetWidth() == 64 && fill_center.GetHeight() == 64);
  assert(fill_center.GetPixel(32, 32) == 0xFF0000FFu);
  assert(fill_center.GetPixel(0, 0) != 0xFF112233u); // Fill has zero backdrop bars!

  RGBA8Image fill_left;
  assert(NXArtwork::RenderAdjustedImage(wide, 64, 64, {true, 1.0f, -1.0f, 0.0f, 0xFF112233u}, &fill_left));
  assert(fill_left.GetPixel(2, 32) == 0xFFFF0000u); // Panned to left blue region

  RGBA8Image fill_right;
  assert(NXArtwork::RenderAdjustedImage(wide, 64, 64, {true, 1.0f, 1.0f, 0.0f, 0xFF112233u}, &fill_right));
  assert(fill_right.GetPixel(61, 32) == 0xFF00FF00u); // Panned to right green region

  // 5. Fit mode on 16:9 image -> square (aspect preserved, top/bottom have backdrop color)
  RGBA8Image fit_out;
  assert(NXArtwork::RenderAdjustedImage(wide, 64, 64, {false, 1.0f, 0.0f, 0.0f, 0xFF112233u}, &fit_out));
  assert(fit_out.GetPixel(32, 0) == 0xFF112233u);  // Top letterbox
  assert(fit_out.GetPixel(32, 63) == 0xFF112233u); // Bottom letterbox
  assert(fit_out.GetPixel(32, 32) == 0xFF0000FFu); // Center preserved

  // 6. SteamGridDB v2 JSON parsers
  const auto games = NXArtwork::ParseSearchGamesJson(
    R"({"success":true,"data":[{"id":123,"name":"Ridge Racer Type 4"},{"id":456,"name":"Tekken 3"}]})");
  assert(games.size() == 2);
  assert(games[0].id == 123 && games[0].name == "Ridge Racer Type 4");
  assert(games[1].id == 456 && games[1].name == "Tekken 3");

  const auto bad_games = NXArtwork::ParseSearchGamesJson(R"({"success":false,"data":[]})");
  assert(bad_games.empty());

  const auto media = NXArtwork::ParseMediaListJson(
    R"({"success":true,"data":[{"id":9,"width":512,"height":512,"style":"alternate","url":"https://cdn.example/full.png","thumb":"https://cdn.example/thumb.png"}]})");
  assert(media.size() == 1);
  assert(media[0].id == 9 && media[0].width == 512 && media[0].height == 512);
  assert(media[0].url == "https://cdn.example/full.png");
  assert(media[0].thumb == "https://cdn.example/thumb.png");

  // 7. Aspect-ratio-preserving FitRect helper for SteamGridDB thumbnails & previews
  const auto port = NXArtwork::FitRect(10.0f, 20.0f, 200.0f, 160.0f, 600.0f, 900.0f);
  assert(std::abs(port.h - 160.0f) < 0.01f);
  assert(std::abs((port.w / port.h) - (600.0f / 900.0f)) < 0.001f);
  assert(std::abs((port.x + port.w * 0.5f) - 110.0f) < 0.01f);
  const auto sq = NXArtwork::FitRect(0.0f, 0.0f, 200.0f, 160.0f, 1024.0f, 1024.0f);
  assert(std::abs(sq.w - 160.0f) < 0.01f && std::abs(sq.h - 160.0f) < 0.01f);
  assert(std::abs(sq.x - 20.0f) < 0.01f && std::abs(sq.y) < 0.01f);
  const auto hero = NXArtwork::FitRect(0.0f, 0.0f, 340.0f, 146.0f, 1920.0f, 620.0f);
  assert(std::abs(hero.w - 340.0f) < 0.01f);
  assert(std::abs((hero.w / hero.h) - (1920.0f / 620.0f)) < 0.01f);

  std::puts("PASS artwork core: Fill/Fit aspect preservation, FitRect, pan/zoom clamp, key mask, JSON parsers, batch policy");
  return 0;
}
