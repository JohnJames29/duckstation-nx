// SPDX-License-Identifier: GPL-3.0-or-later
#include "nx_artwork.h"

#include "rapidjson/document.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifndef NX_ARTWORK_CORE_ONLY
#include "common/file_system.h"
#include "common/path.h"
#include "util/http_downloader.h"
#include <memory>
#endif

namespace NXArtwork {

CropParams ClampCrop(const CropParams& params)
{
  CropParams out = params;
  out.zoom = std::clamp(std::isfinite(out.zoom) ? out.zoom : 1.0f, 1.0f, 3.0f);
  out.pan_x = std::clamp(std::isfinite(out.pan_x) ? out.pan_x : 0.0f, -1.0f, 1.0f);
  out.pan_y = std::clamp(std::isfinite(out.pan_y) ? out.pan_y : 0.0f, -1.0f, 1.0f);
  return out;
}

static inline u32 SampleBilinear(const RGBA8Image& src, float sx, float sy)
{
  const float max_x = static_cast<float>(src.GetWidth() - 1);
  const float max_y = static_cast<float>(src.GetHeight() - 1);
  sx = std::clamp(sx, 0.0f, max_x);
  sy = std::clamp(sy, 0.0f, max_y);

  const u32 x0 = static_cast<u32>(std::floor(sx));
  const u32 y0 = static_cast<u32>(std::floor(sy));
  const u32 x1 = std::min(x0 + 1, src.GetWidth() - 1);
  const u32 y1 = std::min(y0 + 1, src.GetHeight() - 1);
  const float fx = sx - static_cast<float>(x0);
  const float fy = sy - static_cast<float>(y0);

  const u32 c00 = src.GetPixel(x0, y0);
  const u32 c10 = src.GetPixel(x1, y0);
  const u32 c01 = src.GetPixel(x0, y1);
  const u32 c11 = src.GetPixel(x1, y1);

  u32 out = 0;
  for (int ch = 0; ch < 4; ch++)
  {
    const int shift = ch * 8;
    const float v00 = static_cast<float>((c00 >> shift) & 0xFFu);
    const float v10 = static_cast<float>((c10 >> shift) & 0xFFu);
    const float v01 = static_cast<float>((c01 >> shift) & 0xFFu);
    const float v11 = static_cast<float>((c11 >> shift) & 0xFFu);
    const float top = v00 + (v10 - v00) * fx;
    const float bot = v01 + (v11 - v01) * fx;
    const float val = top + (bot - top) * fy;
    out |= (static_cast<u32>(std::clamp(std::lround(val), 0l, 255l)) << shift);
  }
  return out;
}

bool RenderAdjustedImage(const RGBA8Image& src, u32 dst_w, u32 dst_h, const CropParams& raw_params, RGBA8Image* dst)
{
  if (!dst || !src.IsValid() || dst_w == 0 || dst_h == 0)
    return false;

  const CropParams p = ClampCrop(raw_params);
  dst->SetSize(dst_w, dst_h, p.bg_rgba);

  const float sw = static_cast<float>(src.GetWidth());
  const float sh = static_cast<float>(src.GetHeight());
  const float dw = static_cast<float>(dst_w);
  const float dh = static_cast<float>(dst_h);

  // Uniform aspect-preserving scale from source pixels to destination pixels.
  const float base_scale = p.fill_mode ? std::max(dw / sw, dh / sh) : std::min(dw / sw, dh / sh);
  const float scale = base_scale * p.zoom;
  const float drawn_w = sw * scale;
  const float drawn_h = sh * scale;

  // Pan range shifts the image inside the destination frame without exposing dead space in Fill mode.
  const float max_shift_x = std::max(0.0f, (drawn_w - dw) * 0.5f);
  const float max_shift_y = std::max(0.0f, (drawn_h - dh) * 0.5f);
  const float fit_slack_x = std::max(0.0f, (dw - drawn_w) * 0.5f);
  const float fit_slack_y = std::max(0.0f, (dh - drawn_h) * 0.5f);

  const float offset_x = p.fill_mode ? (-p.pan_x * max_shift_x)
                                     : (p.pan_x * (max_shift_x > 0.0f ? max_shift_x : fit_slack_x));
  const float offset_y = p.fill_mode ? (-p.pan_y * max_shift_y)
                                     : (p.pan_y * (max_shift_y > 0.0f ? max_shift_y : fit_slack_y));

  const float src_cx = sw * 0.5f;
  const float src_cy = sh * 0.5f;
  const float dst_cx = dw * 0.5f + offset_x;
  const float dst_cy = dh * 0.5f + offset_y;
  const float inv_scale = 1.0f / scale;

  for (u32 y = 0; y < dst_h; y++)
  {
    const float dy = static_cast<float>(y) + 0.5f;
    const float sy = (dy - dst_cy) * inv_scale + src_cy - 0.5f;
    if (!p.fill_mode && (sy < -0.5f || sy > sh - 0.5f))
      continue;

    for (u32 x = 0; x < dst_w; x++)
    {
      const float dx = static_cast<float>(x) + 0.5f;
      const float sx = (dx - dst_cx) * inv_scale + src_cx - 0.5f;
      if (!p.fill_mode && (sx < -0.5f || sx > sw - 0.5f))
        continue;
      dst->SetPixel(x, y, SampleBilinear(src, sx, sy));
    }
  }
  return true;
}

std::string TrimWhitespace(std::string_view text)
{
  size_t b = 0;
  size_t e = text.size();
  while (b < e && (text[b] == ' ' || text[b] == '\t' || text[b] == '\r' || text[b] == '\n'))
    b++;
  while (e > b && (text[e - 1] == ' ' || text[e - 1] == '\t' || text[e - 1] == '\r' || text[e - 1] == '\n'))
    e--;
  return std::string(text.substr(b, e - b));
}

std::string MaskApiKey(std::string_view key)
{
  const std::string clean = TrimWhitespace(key);
  if (clean.empty())
    return "Not configured";
  if (clean.size() <= 4)
    return "****";
  return std::string("****") + clean.substr(clean.size() - 4);
}

std::string UrlEncode(std::string_view text)
{
  static constexpr char hex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(text.size() * 2);
  for (unsigned char c : text)
  {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~')
    {
      out.push_back(static_cast<char>(c));
    }
    else
    {
      out.push_back('%');
      out.push_back(hex[(c >> 4) & 0xF]);
      out.push_back(hex[c & 0xF]);
    }
  }
  return out;
}

std::vector<SearchGame> ParseSearchGamesJson(std::string_view json)
{
  std::vector<SearchGame> out;
  rapidjson::Document doc;
  doc.Parse(json.data(), json.size());
  if (doc.HasParseError() || !doc.IsObject())
    return out;
  if (!doc.HasMember("success") || !doc["success"].IsBool() || !doc["success"].GetBool())
    return out;
  if (!doc.HasMember("data") || !doc["data"].IsArray())
    return out;

  for (const auto& item : doc["data"].GetArray())
  {
    if (!item.IsObject() || !item.HasMember("id") || !item["id"].IsUint() || !item.HasMember("name") ||
        !item["name"].IsString())
      continue;
    SearchGame g;
    g.id = item["id"].GetUint();
    g.name = item["name"].GetString();
    out.push_back(std::move(g));
  }
  return out;
}

std::vector<MediaItem> ParseMediaListJson(std::string_view json)
{
  std::vector<MediaItem> out;
  rapidjson::Document doc;
  doc.Parse(json.data(), json.size());
  if (doc.HasParseError() || !doc.IsObject())
    return out;
  if (!doc.HasMember("success") || !doc["success"].IsBool() || !doc["success"].GetBool())
    return out;
  if (!doc.HasMember("data") || !doc["data"].IsArray())
    return out;

  for (const auto& item : doc["data"].GetArray())
  {
    if (!item.IsObject() || !item.HasMember("url") || !item["url"].IsString())
      continue;
    MediaItem m;
    if (item.HasMember("id") && item["id"].IsUint())
      m.id = item["id"].GetUint();
    if (item.HasMember("width") && item["width"].IsUint())
      m.width = item["width"].GetUint();
    if (item.HasMember("height") && item["height"].IsUint())
      m.height = item["height"].GetUint();
    if (item.HasMember("style") && item["style"].IsString())
      m.style = item["style"].GetString();
    m.url = item["url"].GetString();
    if (item.HasMember("thumb") && item["thumb"].IsString())
      m.thumb = item["thumb"].GetString();
    else
      m.thumb = m.url;
    out.push_back(std::move(m));
  }
  return out;
}

bool ShouldDownloadCoverForBatch(bool has_existing_cover)
{
  return !has_existing_cover;
}

#ifndef NX_ARTWORK_CORE_ONLY

bool SaveAdjustedCover(const RGBA8Image& src, const CropParams& params, const std::string& dest_png)
{
  RGBA8Image out;
  if (!RenderAdjustedImage(src, 512, 512, params, &out))
    return false;
  const std::string parent = std::string(Path::GetDirectory(dest_png));
  if (!parent.empty())
    FileSystem::EnsureDirectoryExists(parent.c_str(), true);
  return out.SaveToFile(dest_png.c_str(), 90);
}

bool SaveAdjustedForwarderIcon(const RGBA8Image& src, const CropParams& params, const std::string& dest_jpg)
{
  RGBA8Image out;
  if (!RenderAdjustedImage(src, 256, 256, params, &out))
    return false;
  const std::string parent = std::string(Path::GetDirectory(dest_jpg));
  if (!parent.empty())
    FileSystem::EnsureDirectoryExists(parent.c_str(), true);
  return out.SaveToFile(dest_jpg.c_str(), 90);
}

std::string LoadApiKey()
{
  const std::optional<std::string> data = FileSystem::ReadFileToString(ApiKeyPath);
  if (!data.has_value())
    return {};
  return TrimWhitespace(*data);
}

bool SaveApiKey(std::string_view key)
{
  const std::string clean = TrimWhitespace(key);
  if (clean.empty())
    return false;
  const std::string parent = std::string(Path::GetDirectory(ApiKeyPath));
  if (!parent.empty())
    FileSystem::EnsureDirectoryExists(parent.c_str(), true);
  return FileSystem::WriteStringToFile(ApiKeyPath, clean);
}

void ClearApiKey()
{
  if (FileSystem::FileExists(ApiKeyPath))
    FileSystem::DeleteFile(ApiKeyPath);
}

bool HasApiKey()
{
  return !LoadApiKey().empty();
}

struct Client::Impl
{
  std::unique_ptr<HTTPDownloader> http;
  Impl()
  {
    http = HTTPDownloader::Create("DuckStation-NX/1.1");
    if (http)
    {
      http->SetTimeout(20.0f);
      http->SetMaxActiveRequests(3);
      http->SetMaxResponseSize(8 * 1024 * 1024);
    }
  }
};

Client::Client() : m_impl(new Impl())
{
}

Client::~Client()
{
  delete m_impl;
}

void Client::Poll()
{
  if (m_impl && m_impl->http)
    m_impl->http->PollRequests();
}

bool Client::IsBusy() const
{
  return m_impl && m_impl->http && m_impl->http->HasAnyRequests();
}

static std::vector<std::string> MakeAuthHeaders(const std::string& key)
{
  return {std::string("Authorization: Bearer ") + key};
}

void Client::SearchGames(std::string_view query, SearchCallback callback)
{
  const std::string key = LoadApiKey();
  if (key.empty())
  {
    callback(false, {}, "SteamGridDB API key is not configured.");
    return;
  }
  if (!m_impl || !m_impl->http)
  {
    callback(false, {}, "HTTP client unavailable.");
    return;
  }
  const std::string url =
    std::string("https://www.steamgriddb.com/api/v2/search/autocomplete/") + UrlEncode(query);
  m_impl->http->CreateRequestWithHeaders(
    url, MakeAuthHeaders(key),
    [cb = std::move(callback)](s32 status, const std::string&, HTTPDownloader::Request::Data data) {
      if (status != HTTPDownloader::HTTP_STATUS_OK)
      {
        cb(false, {}, status == 401 ? "Invalid SteamGridDB API key (HTTP 401)." : "SteamGridDB search failed.");
        return;
      }
      const std::string_view body(reinterpret_cast<const char*>(data.data()), data.size());
      cb(true, ParseSearchGamesJson(body), {});
    });
}

void Client::FetchGrids(u32 game_id, MediaCallback callback)
{
  const std::string key = LoadApiKey();
  if (key.empty())
  {
    callback(false, {}, "SteamGridDB API key is not configured.");
    return;
  }
  if (!m_impl || !m_impl->http)
  {
    callback(false, {}, "HTTP client unavailable.");
    return;
  }
  char url[256];
  std::snprintf(
    url, sizeof(url),
    "https://www.steamgriddb.com/api/v2/grids/game/%u?dimensions=512x512,600x900,1024x1024&styles=alternate,material,no_logo,white_logo",
    game_id);
  m_impl->http->CreateRequestWithHeaders(
    url, MakeAuthHeaders(key),
    [cb = std::move(callback)](s32 status, const std::string&, HTTPDownloader::Request::Data data) {
      if (status != HTTPDownloader::HTTP_STATUS_OK)
      {
        cb(false, {}, status == 401 ? "Invalid SteamGridDB API key (HTTP 401)." : "SteamGridDB grid fetch failed.");
        return;
      }
      const std::string_view body(reinterpret_cast<const char*>(data.data()), data.size());
      cb(true, ParseMediaListJson(body), {});
    });
}

void Client::FetchHeroes(u32 game_id, MediaCallback callback)
{
  const std::string key = LoadApiKey();
  if (key.empty())
  {
    callback(false, {}, "SteamGridDB API key is not configured.");
    return;
  }
  if (!m_impl || !m_impl->http)
  {
    callback(false, {}, "HTTP client unavailable.");
    return;
  }
  char url[192];
  std::snprintf(url, sizeof(url), "https://www.steamgriddb.com/api/v2/heroes/game/%u", game_id);
  m_impl->http->CreateRequestWithHeaders(
    url, MakeAuthHeaders(key),
    [cb = std::move(callback)](s32 status, const std::string&, HTTPDownloader::Request::Data data) {
      if (status != HTTPDownloader::HTTP_STATUS_OK)
      {
        cb(false, {}, status == 401 ? "Invalid SteamGridDB API key (HTTP 401)." : "SteamGridDB hero fetch failed.");
        return;
      }
      const std::string_view body(reinterpret_cast<const char*>(data.data()), data.size());
      cb(true, ParseMediaListJson(body), {});
    });
}

void Client::DownloadToFile(std::string url, std::string dest_path, FileCallback callback)
{
  if (!m_impl || !m_impl->http)
  {
    callback(false, {}, "HTTP client unavailable.");
    return;
  }
  m_impl->http->CreateRequest(
    std::move(url),
    [dest = std::move(dest_path), cb = std::move(callback)](s32 status, const std::string&,
                                                            HTTPDownloader::Request::Data data) {
      if (status != HTTPDownloader::HTTP_STATUS_OK || data.empty())
      {
        cb(false, {}, "Artwork download failed.");
        return;
      }
      const std::string parent = std::string(Path::GetDirectory(dest));
      if (!parent.empty())
        FileSystem::EnsureDirectoryExists(parent.c_str(), true);
      if (!FileSystem::WriteBinaryFile(dest.c_str(), data.data(), data.size()))
      {
        cb(false, {}, "Could not save downloaded artwork to SD card.");
        return;
      }
      cb(true, dest, {});
    });
}

#endif // NX_ARTWORK_CORE_ONLY

} // namespace NXArtwork
