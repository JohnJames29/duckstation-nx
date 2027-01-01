// SPDX-License-Identifier: GPL-3.0-or-later
// Artwork Manager (Local + SteamGridDB v2), Interactive Adjust Image Editor,
// and Nintendo Switch HOME Forwarder Setup & Manager.
// Deterministic controller focus + full touchscreen support.

namespace FullscreenUI {
namespace {

constexpr const char* ForwarderIconsDir = "sdmc:/switch/duckstation-nx/shortcuts/icons";

NXArtwork::Client& GetArtworkClient()
{
  static NXArtwork::Client s_client;
  return s_client;
}

std::string MakeSGDBCachePath(u32 id, const std::string& url)
{
  std::string ext = std::string(Path::GetExtension(url));
  if (ext.empty() || ext.size() > 5)
    ext = "png";
  for (char& c : ext)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (ext != "png" && ext != "jpg" && ext != "jpeg" && ext != "webp")
    ext = "png";
  return Path::Combine(Path::Combine(EmuFolders::Covers, "sgdb_cache"),
                       fmt::format("sgdb_{}.{}", id, ext));
}

bool DrawModalBtn(ImDrawList* dl, const char* label, const ImVec2& sz, bool focused, bool pad_ok,
                  bool primary = false)
{
  if (focused)
    ImGui::PushStyleColor(ImGuiCol_Button, UISecondaryStrongColor);
  else if (primary)
    ImGui::PushStyleColor(ImGuiCol_Button, ImGuiFullscreen::ModAlpha(UISecondaryStrongColor, 0.72f));
  const bool clicked = ImGui::Button(label, sz);
#ifdef __SWITCH__
  if (clicked)
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
#endif
  if (focused || primary)
    ImGui::PopStyleColor();
  if (focused || ImGui::IsItemHovered())
    dl->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                ImGui::GetColorU32(UITextHighlightColor), LayoutScale(6.0f), 0, LayoutScale(2.6f));
  return clicked || (focused && pad_ok);
}

struct BatchArtworkState
{
  bool active = false;
  bool waiting = false;
  std::vector<std::pair<std::string, std::string>> queue;
  size_t index = 0;
  u32 saved = 0;
  u32 failed = 0;
  std::string current_label;
};
BatchArtworkState s_batch_art;

void AdvanceBatchArtwork()
{
  if (!s_batch_art.active || s_batch_art.waiting)
    return;
  if (s_batch_art.index >= s_batch_art.queue.size())
  {
    s_batch_art.active = false;
    InvalidateCoverCache();
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
    ShowToast("Artwork Batch Done",
              fmt::format("Saved {} missing cover(s), {} unavailable.", s_batch_art.saved, s_batch_art.failed));
    return;
  }

  const auto [title, dest_path] = s_batch_art.queue[s_batch_art.index];
  s_batch_art.current_label = title;
  s_batch_art.waiting = true;
  GetArtworkClient().SearchGames(
    title, [dest_path](bool ok, std::vector<NXArtwork::SearchGame> games, std::string) {
      if (!s_batch_art.active) { s_batch_art.waiting = false; return; }
      if (!ok || games.empty()) { s_batch_art.failed++; s_batch_art.index++; s_batch_art.waiting = false; return; }
      GetArtworkClient().FetchGrids(
        games[0].id, [dest_path](bool gok, std::vector<NXArtwork::MediaItem> items, std::string) {
          if (!s_batch_art.active) { s_batch_art.waiting = false; return; }
          if (!gok || items.empty()) { s_batch_art.failed++; s_batch_art.index++; s_batch_art.waiting = false; return; }
          size_t pick = 0;
          for (size_t i = 0; i < items.size(); i++)
          {
            if (items[i].width > 0 && items[i].width == items[i].height)
            {
              pick = i;
              break;
            }
          }
          GetArtworkClient().DownloadToFile(
            items[pick].url, dest_path, [](bool dok, std::string saved_path, std::string) {
              if (dok)
              {
                s_batch_art.saved++;
                ImGuiFullscreen::InvalidateCachedTexture(saved_path);
                InvalidateCoverCache();
              }
              else
                s_batch_art.failed++;
              s_batch_art.index++;
              s_batch_art.waiting = false;
            });
        });
    });
}

} // namespace

void StartNXBatchArtworkDownload()
{
  if (s_batch_art.active)
  {
    s_batch_art.active = false;
    ShowToast("Batch Artwork", "Cancelled.");
    return;
  }
  if (!NXArtwork::HasApiKey())
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
    ImGuiFullscreen::OpenInfoMessageDialog(
      "SteamGridDB API Key Required",
      "Configure your own SteamGridDB API key in Manage Games first.\nExisting custom covers are never overwritten.");
    return;
  }

  s_batch_art = {};
  {
    auto lock = GameList::GetLock();
    const u32 count = GameList::GetEntryCount();
    for (u32 i = 0; i < count; i++)
    {
      const GameList::Entry* e = GameList::GetEntryByIndex(i);
      if (!e)
        continue;
      if (!NXArtwork::ShouldDownloadCoverForBatch(!GameList::GetCoverImagePathForEntry(e).empty()))
        continue;
      s_batch_art.queue.emplace_back(e->title, GameList::GetNewCoverImagePathForEntry(e, "sgdb.png", false));
    }
  }
  if (s_batch_art.queue.empty())
  {
    ShowToast("Artwork Up to Date", "Every library game already has cover artwork.");
    return;
  }
  s_batch_art.active = true;
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
  ShowToast("Batch Artwork Started", fmt::format("Searching {} missing cover(s)...", s_batch_art.queue.size()));
}

namespace {

struct AdjustImageState
{
  bool open = false;
  int open_frame = 0;
  int focus_idx = 1; // 0=Mode, 1=Zoom, 2=Pan X, 3=Pan Y, 4=Reset, 5=Save, 6=Cancel
  bool forwarder_icon = false;
  bool disc_art = false;
  std::string title;
  std::string dest_path;
  RGBA8Image src_img;
  NXArtwork::CropParams params;
  bool preview_dirty = true;
  std::unique_ptr<GPUTexture> preview_tex;
  std::unique_ptr<GPUTexture> retired_tex;
  std::function<void(const std::string&)> on_saved;
};
AdjustImageState s_adjust_img;

void OpenNXAdjustImageModal(const std::string& src_path, bool forwarder_icon, const std::string& title,
                            const std::string& dest_path, std::function<void(const std::string&)> on_saved,
                            bool disc_art = false)
{
  RGBA8Image img;
  if (!img.LoadFromFile(src_path.c_str()) || !img.IsValid())
  {
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
    ImGuiFullscreen::OpenInfoMessageDialog("Could Not Load Image",
                                           fmt::format("Unsupported or unreadable image:\n{}", src_path));
    return;
  }
  s_adjust_img = {};
  s_adjust_img.open = true;
  s_adjust_img.open_frame = ImGui::GetFrameCount();
  s_adjust_img.forwarder_icon = forwarder_icon;
  s_adjust_img.disc_art = disc_art;
  s_adjust_img.title = title;
  s_adjust_img.dest_path = dest_path;
  s_adjust_img.src_img = std::move(img);
  s_adjust_img.params = {true, 1.0f, 0.0f, 0.0f, 0xFF101624u};
  s_adjust_img.preview_dirty = true;
  s_adjust_img.on_saved = std::move(on_saved);
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
}

void CloseNXAdjustImageModal()
{
  s_adjust_img.open = false;
  s_adjust_img.preview_tex.reset();
  s_adjust_img.retired_tex.reset();
  s_adjust_img.src_img.Invalidate();
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
}

void UpdateAdjustPreviewTexture()
{
  s_adjust_img.retired_tex.reset();
  if (!s_adjust_img.preview_dirty || !g_gpu_device || !s_adjust_img.src_img.IsValid())
    return;
  RGBA8Image out;
  constexpr u32 kPrevSize = 256;
  if (!NXArtwork::RenderAdjustedImage(s_adjust_img.src_img, kPrevSize, kPrevSize, s_adjust_img.params, &out))
    return;
  auto tex = g_gpu_device->CreateTexture(kPrevSize, kPrevSize, 1, 1, 1,
                                         GPUTexture::Type::Texture, GPUTexture::Format::RGBA8,
                                         out.GetPixels(), out.GetPitch());
  if (tex)
  {
    s_adjust_img.retired_tex = std::move(s_adjust_img.preview_tex);
    s_adjust_img.preview_tex = std::move(tex);
  }
  s_adjust_img.preview_dirty = false;
}

struct DiscBrowserEntry
{
  std::string name;
  std::string full_path;
  bool is_dir = false;
  bool is_parent = false;
};

struct ArtworkModalState
{
  bool open = false;
  int open_frame = 0;
  int focus_idx = 0; // 0..6 left action buttons
  int right_idx = -1; // >=0 when navigating right pane
  int last_game_idx = 0;
  u32 active_game_id = 0;
  bool heroes_mode = false;
  bool disc_browser_mode = false;
  int disc_source_tab = 0; // 0=Discs, 1=Covers, 2=SD Card
  bool scroll_dirty = false;
  float results_scroll = 0.0f;
  std::string disc_dir;
  std::string current_disc_art;
  std::vector<DiscBrowserEntry> disc_entries;
  std::string path;
  std::string serial;
  std::string raw_title;
  std::string clean_title;
  std::string current_cover;
  std::string sgdb_status;
  bool sgdb_busy = false;
  std::vector<NXArtwork::SearchGame> games;
  std::vector<NXArtwork::MediaItem> items;
  std::unordered_map<u32, std::string> thumb_paths;
  std::vector<u32> thumb_failed;
  std::vector<u32> thumb_fallback_tried;
};
ArtworkModalState s_art_modal;

bool IsSupportedImageFile(std::string_view name)
{
  std::string ext = std::string(Path::GetExtension(name));
  for (char& c : ext)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp";
}

std::string FindExistingDiscArtPath(const std::string& raw_title)
{
  std::string safe = raw_title;
  for (char& c : safe)
  {
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
      c = '_';
  }
  const std::string discs_dir = Path::Combine(EmuFolders::Covers, "discs");
  static constexpr const char* kExts[] = {".png", ".jpg", ".jpeg", ".webp"};
  for (const char* ext : kExts)
  {
    const std::string candidate = Path::Combine(discs_dir, safe + ext);
    if (FileSystem::FileExists(candidate.c_str()))
      return candidate;
  }
  return {};
}

void LoadDiscBrowserDir(const std::string& raw_dir)
{
  std::string dir = raw_dir;
  while (dir.size() > 1 && (dir.back() == '/' || dir.back() == '\\') && !(dir.size() == 7 && dir == "sdmc:/"))
    dir.pop_back();
  if (dir.empty())
    dir = "sdmc:/";
  s_art_modal.disc_dir = dir;
  s_art_modal.disc_entries.clear();
  s_art_modal.right_idx = 0;
  s_art_modal.scroll_dirty = true;
  s_art_modal.results_scroll = 0.0f;

  // Add "Up Folder" tile when not at filesystem root
  if (dir != "sdmc:/" && dir != "sdmc:" && dir != "/")
  {
    std::string parent;
    const size_t slash = dir.find_last_of("/\\");
    if (slash != std::string::npos)
    {
      parent = dir.substr(0, slash);
      if (parent == "sdmc:")
        parent = "sdmc:/";
    }
    if (!parent.empty())
      s_art_modal.disc_entries.push_back({"Up Folder", std::move(parent), true, true});
  }

  FileSystem::FindResultsArray results;
  FileSystem::FindFiles(dir.c_str(), "*",
                        FILESYSTEM_FIND_FILES | FILESYSTEM_FIND_FOLDERS | FILESYSTEM_FIND_RELATIVE_PATHS,
                        &results);
  std::sort(results.begin(), results.end(), [](const FILESYSTEM_FIND_DATA& a, const FILESYSTEM_FIND_DATA& b) {
    const bool da = (a.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool db = (b.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (da != db) return da;
    return StringUtil::Strcasecmp(a.FileName.c_str(), b.FileName.c_str()) < 0;
  });
  for (const auto& fd : results)
  {
    if (fd.FileName.empty() || fd.FileName.front() == '.')
      continue;
    const bool is_dir = (fd.Attributes & FILESYSTEM_FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (!is_dir && !IsSupportedImageFile(fd.FileName))
      continue;
    const std::string full = (dir.back() == '/') ? (dir + fd.FileName) : (dir + "/" + fd.FileName);
    s_art_modal.disc_entries.push_back({fd.FileName, full, is_dir, false});
  }
}

void OpenDiscArtBrowser(int source_tab = -1)
{
  s_art_modal.disc_browser_mode = true;
  if (source_tab >= 0)
    s_art_modal.disc_source_tab = source_tab;
  std::string target_dir;
  if (s_art_modal.disc_source_tab == 0)
  {
    target_dir = Path::Combine(EmuFolders::Covers, "discs");
    FileSystem::EnsureDirectoryExists(target_dir.c_str(), false);
  }
  else if (s_art_modal.disc_source_tab == 1)
  {
    target_dir = EmuFolders::Covers;
  }
  else
  {
    target_dir = "sdmc:/";
  }
  LoadDiscBrowserDir(target_dir);
  s_art_modal.sgdb_status = "Choose a PNG, JPG, or WebP for the circular PS1 disc";
}

bool HasThumbId(const std::vector<u32>& list, u32 id)
{
  return std::find(list.begin(), list.end(), id) != list.end();
}

std::string CleanSGDBQuery(const std::string& input)
{
  std::string out;
  out.reserve(input.size());
  int depth = 0;
  for (char c : input)
  {
    if (c == '(' || c == '[') { depth++; continue; }
    if (c == ')' || c == ']') { if (depth > 0) depth--; continue; }
    if (depth == 0) out.push_back(c);
  }
  return NXArtwork::TrimWhitespace(out);
}

} // namespace

void OpenNXArtworkModal(const GameList::Entry& e)
{
  s_art_modal = {};
  s_art_modal.open = true;
  s_art_modal.open_frame = ImGui::GetFrameCount();
  s_art_modal.focus_idx = 0;
  s_art_modal.right_idx = -1;
  s_art_modal.path = e.path;
  s_art_modal.serial = e.serial;
  s_art_modal.raw_title = e.title;
  s_art_modal.clean_title = e.title;
  s_art_modal.current_cover = GameList::GetCoverImagePathForEntry(&e);
  s_art_modal.current_disc_art = FindExistingDiscArtPath(e.title);
  s_art_modal.sgdb_status = NXArtwork::HasApiKey()
                              ? fmt::format("SteamGridDB ready (key {})", NXArtwork::MaskApiKey(NXArtwork::LoadApiKey()))
                              : "SteamGridDB API key not set";
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
}

namespace {

void CloseNXArtworkModal()
{
  s_art_modal.open = false;
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
}

void StartArtworkSGDBSearch(const std::string& query)
{
  const std::string clean_q = CleanSGDBQuery(query);
  const std::string effective = clean_q.empty() ? query : clean_q;
  if (effective.empty())
    return;
  s_art_modal.sgdb_busy = true;
  s_art_modal.sgdb_status = fmt::format("Searching SteamGridDB for \"{}\"...", effective);
  s_art_modal.games.clear();
  s_art_modal.items.clear();
  s_art_modal.thumb_failed.clear();
  s_art_modal.thumb_fallback_tried.clear();
  s_art_modal.active_game_id = 0;
  s_art_modal.right_idx = -1;
  s_art_modal.last_game_idx = 0;
  GetArtworkClient().SearchGames(effective, [](bool ok, std::vector<NXArtwork::SearchGame> games, std::string err) {
    s_art_modal.sgdb_busy = false;
    if (!ok)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
      s_art_modal.sgdb_status = err.empty() ? "SteamGridDB search failed." : err;
      return;
    }
    if (games.empty())
    {
      s_art_modal.sgdb_status = "No matching games found on SteamGridDB. Press Y to edit search.";
      return;
    }
    s_art_modal.games = std::move(games);
    s_art_modal.right_idx = 0;
    s_art_modal.scroll_dirty = true;
    s_art_modal.sgdb_status = fmt::format("Found {} match(es). Press A to browse, Y to search.", s_art_modal.games.size());
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
  });
}

void DownloadSGDBThumb(u32 id, const std::string& url, const std::string& fallback_url)
{
  if (url.empty())
  {
    if (!fallback_url.empty() && !HasThumbId(s_art_modal.thumb_fallback_tried, id))
    {
      s_art_modal.thumb_fallback_tried.push_back(id);
      DownloadSGDBThumb(id, fallback_url, {});
    }
    else if (!HasThumbId(s_art_modal.thumb_failed, id))
    {
      s_art_modal.thumb_failed.push_back(id);
    }
    return;
  }
  const std::string tp = MakeSGDBCachePath(id, url);
  if (FileSystem::FileExists(tp.c_str()))
  {
    s_art_modal.thumb_paths[id] = tp;
    return;
  }
  GetArtworkClient().DownloadToFile(url, tp, [id, fallback_url](bool dok, std::string local, std::string) {
    if (dok)
    {
      s_art_modal.thumb_paths[id] = std::move(local);
    }
    else if (!fallback_url.empty() && !HasThumbId(s_art_modal.thumb_fallback_tried, id))
    {
      s_art_modal.thumb_fallback_tried.push_back(id);
      DownloadSGDBThumb(id, fallback_url, {});
    }
    else if (!HasThumbId(s_art_modal.thumb_failed, id))
    {
      s_art_modal.thumb_failed.push_back(id);
    }
  });
}

void FetchArtworkSGDBMedia(u32 game_id, bool heroes)
{
  if (!game_id)
    return;
  s_art_modal.sgdb_busy = true;
  s_art_modal.active_game_id = game_id;
  s_art_modal.heroes_mode = heroes;
  s_art_modal.sgdb_status = heroes ? "Fetching hero banners..." : "Fetching covers...";
  s_art_modal.items.clear();
  s_art_modal.thumb_failed.clear();
  s_art_modal.thumb_fallback_tried.clear();
  s_art_modal.right_idx = -1;
  auto cb = [heroes](bool ok, std::vector<NXArtwork::MediaItem> items, std::string err) {
    s_art_modal.sgdb_busy = false;
    if (!ok)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
      s_art_modal.sgdb_status = err.empty() ? "Fetch failed." : err;
      return;
    }
    if (items.size() > 12)
      items.resize(12);
    s_art_modal.items = std::move(items);
    s_art_modal.right_idx = s_art_modal.items.empty() ? -1 : 0;
    s_art_modal.scroll_dirty = true;
    const char* lr = NXUIAssets::IsSingleJoyConPromptsActive() ? "SL/SR" : "L/R";
    s_art_modal.sgdb_status = s_art_modal.items.empty()
                                ? (heroes ? fmt::format("No hero banners found. Press {} to switch.", lr)
                                          : fmt::format("No covers found. Press {} to switch.", lr))
                                : fmt::format("Loaded {} {} option(s). {}: Covers/Heroes.",
                                              s_art_modal.items.size(), heroes ? "hero banner" : "cover", lr);
    for (const auto& it : s_art_modal.items)
      DownloadSGDBThumb(it.id, it.thumb, it.url);
  };
  if (heroes)
    GetArtworkClient().FetchHeroes(game_id, std::move(cb));
  else
    GetArtworkClient().FetchGrids(game_id, std::move(cb));
}

void OpenCustomSGDBSearchKeyboard()
{
  Host::ShowSwitchSoftwareKeyboard(
    "Search SteamGridDB",
    "Enter a game title to search on SteamGridDB.",
    CleanSGDBQuery(s_art_modal.clean_title), 120u, false, false,
    [](bool ok, std::string query) {
      if (!ok)
        return;
      const std::string trimmed = NXArtwork::TrimWhitespace(query);
      if (!trimmed.empty())
      {
        if (!NXArtwork::HasApiKey()) OpenNXSteamGridDBKeyDialog(true);
        else StartArtworkSGDBSearch(trimmed);
      }
    });
}

struct ForwarderModalState
{
  bool open = false;
  int open_frame = 0;
  int focus_idx = 3; // default on Create / Update HOME Forwarder
  std::string path;
  std::string serial;
  std::string title;
  std::string cover;
};
ForwarderModalState s_fwd_modal;

struct ForwarderManagerState
{
  bool open = false;
  int open_frame = 0;
  int focus_idx = 0; // 0 = Close, then 1+i*2 = Edit, 2+i*2 = Remove
  std::vector<SwitchShortcuts::Record> records;
};
ForwarderManagerState s_fwd_mgr;

} // namespace

void OpenNXForwarderModal(const std::string& path, const std::string& serial, const std::string& title,
                          const std::string& cover)
{
  s_fwd_modal = {};
  s_fwd_modal.open = true;
  s_fwd_modal.open_frame = ImGui::GetFrameCount();
  s_fwd_modal.focus_idx = 3;
  s_fwd_modal.path = path;
  s_fwd_modal.serial = serial;
  s_fwd_modal.title = title;
  s_fwd_modal.cover = cover;
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
}

void OpenNXForwarderManagerModal()
{
  s_fwd_mgr = {};
  s_fwd_mgr.open = true;
  s_fwd_mgr.open_frame = ImGui::GetFrameCount();
  s_fwd_mgr.focus_idx = 0;
  s_fwd_mgr.records = SwitchShortcuts::List();
  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Open);
}

void OpenNXSteamGridDBKeyDialog(bool start_search_after_save)
{
  const std::string cur = NXArtwork::LoadApiKey();
  OpenInputStringDialog(
    "SteamGridDB API Key",
    cur.empty() ? "Enter your SteamGridDB v2 API key (stored locally on SD card)."
                : fmt::format("Current key: {}  (leave blank to clear).", NXArtwork::MaskApiKey(cur)),
    "", "Save Key",
    [start_search_after_save](std::string key) {
      const std::string trimmed = NXArtwork::TrimWhitespace(key);
      if (trimmed.empty())
      {
        NXArtwork::ClearApiKey();
        s_art_modal.sgdb_status = "SteamGridDB API key not set";
        ShowToast("SteamGridDB", "API key cleared.");
        return;
      }
      if (NXArtwork::SaveApiKey(trimmed))
      {
        s_art_modal.sgdb_status = fmt::format("SteamGridDB ready (key {})", NXArtwork::MaskApiKey(trimmed));
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
        ShowToast("SteamGridDB", fmt::format("Saved key {}", NXArtwork::MaskApiKey(trimmed)));
        if (start_search_after_save && s_art_modal.open)
          StartArtworkSGDBSearch(s_art_modal.clean_title);
      }
      else
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
        ImGuiFullscreen::OpenInfoMessageDialog("Error", "Could not save SteamGridDB API key to SD card.");
      }
    });
}

namespace {

std::string MakeCoverSavePath(const std::string& path, const std::string& serial, const std::string& raw_title)
{
  GameList::Entry dummy;
  dummy.path = path;
  dummy.serial = serial;
  dummy.title = raw_title;
  return GameList::GetNewCoverImagePathForEntry(&dummy, "custom.png", false);
}

std::string MakeDiscArtSavePath(const std::string& raw_title)
{
  std::string safe = raw_title;
  for (char& c : safe)
  {
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
      c = '_';
  }
  const std::string dir = Path::Combine(EmuFolders::Covers, "discs");
  FileSystem::EnsureDirectoryExists(dir.c_str(), false);
  return Path::Combine(dir, safe + ".png");
}

std::string MakeForwarderIconSavePath(const std::string& serial, const std::string& raw_title)
{
  std::string base = serial.empty() ? raw_title : serial;
  for (char& c : base)
  {
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'))
      c = '_';
  }
  if (base.empty())
    base = "shortcut";
  return Path::Combine(ForwarderIconsDir, base + ".jpg");
}

} // namespace

bool IsNXArtworkOrForwarderModalOpen()
{
  return s_adjust_img.open || s_art_modal.open || s_fwd_modal.open || s_fwd_mgr.open;
}

void DrawNXArtworkModals()
{
  GetArtworkClient().Poll();
  if (s_batch_art.active && !s_batch_art.waiting)
    AdvanceBatchArtwork();

  static bool s_was_swkbd_open = false;
  const bool now_swkbd_open = Host::IsSwitchSoftwareKeyboardOpen();
  if (s_was_swkbd_open && !now_swkbd_open)
  {
    const int f = ImGui::GetFrameCount();
    s_adjust_img.open_frame = f;
    s_art_modal.open_frame = f;
    s_fwd_modal.open_frame = f;
    s_fwd_mgr.open_frame = f;
  }
  s_was_swkbd_open = now_swkbd_open;

  const bool child_open = ImGuiFullscreen::IsChoiceDialogOpen() || ImGuiFullscreen::IsFileSelectorOpen() ||
                          ImGuiFullscreen::IsInputDialogOpen() || ImGuiFullscreen::IsMessageBoxDialogOpen() ||
                          now_swkbd_open;
  const ImVec2 display = ImGui::GetIO().DisplaySize;

  // 1) Interactive Adjust Image Editor
  if (s_adjust_img.open)
  {
    const bool can_pad = !child_open && ImGui::GetFrameCount() > s_adjust_img.open_frame;
    if (can_pad && WantsToCloseMenu())
    {
      CloseNXAdjustImageModal();
      return;
    }

    bool pad_ok = false;
    if (can_pad)
    {
      const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
      bool changed = false;
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp, false) ||
          ImGui::IsKeyPressed(ImGuiKey_UpArrow, false))
      {
        s_adjust_img.focus_idx = (s_adjust_img.focus_idx + 6) % 7;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      }
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown, false) ||
          ImGui::IsKeyPressed(ImGuiKey_DownArrow, false))
      {
        s_adjust_img.focus_idx = (s_adjust_img.focus_idx + 1) % 7;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      }
      if (ImGui::IsKeyDown(ImGuiKey_GamepadL1)) { s_adjust_img.params.zoom -= 1.25f * dt; changed = true; }
      if (ImGui::IsKeyDown(ImGuiKey_GamepadR1)) { s_adjust_img.params.zoom += 1.25f * dt; changed = true; }
      // On Switch Pro Controller / Joy-Con, physical X maps to GamepadFaceUp and physical Y to GamepadFaceLeft.
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
      {
        s_adjust_img.params.fill_mode = !s_adjust_img.params.fill_mode;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::ToggleOn);
        changed = true;
      }
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false))
      {
        s_adjust_img.params = {true, 1.0f, 0.0f, 0.0f, 0xFF101624u};
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        changed = true;
      }
      pad_ok = ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false);
      if (changed)
      {
        s_adjust_img.params = NXArtwork::ClampCrop(s_adjust_img.params);
        s_adjust_img.preview_dirty = true;
      }
    }

    UpdateAdjustPreviewTexture();

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), display, IM_COL32(5, 8, 16, 212));
    const ImVec2 sz(LayoutScale(840.0f), LayoutScale(540.0f));
    const ImVec2 pos(std::floor((display.x - sz.x) * 0.5f), std::floor((display.y - sz.y) * 0.5f));
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(sz, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(LayoutScale(24.0f), LayoutScale(20.0f)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGuiFullscreen::UIPopupBackgroundColor);
    ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
    ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin("##nx-adjust-image", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav |
                       (child_open ? ImGuiWindowFlags_NoInputs : 0)))
    {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      ImGui::PushFont(g_large_font);
      ImGui::TextColored(UIPrimaryTextColor, ICON_FA_SLIDERS_H "  Adjust Image - %s",
                         s_adjust_img.disc_art ? "Disc Art (512x512 Circle)"
                           : s_adjust_img.forwarder_icon ? "HOME Icon (256x256)"
                                                         : "Library Cover (512x512)");
      ImGui::PopFont();
      ImGui::TextColored(UIDisabledColor, "%s  |  Source: %ux%u", s_adjust_img.title.c_str(),
                         s_adjust_img.src_img.GetWidth(), s_adjust_img.src_img.GetHeight());
      ImGui::Spacing();

      const float prev_px = LayoutScale(340.0f);
      const ImVec2 p0 = ImGui::GetCursorScreenPos();
      const ImVec2 p1(p0.x + prev_px, p0.y + prev_px);
      dl->AddRectFilled(p0, p1, IM_COL32(16, 22, 36, 255),
                        LayoutScale(s_adjust_img.forwarder_icon ? 24.0f : 10.0f));
      if (s_adjust_img.preview_tex)
        dl->AddImageRounded(s_adjust_img.preview_tex.get(), p0, p1, ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32(255, 255, 255, 255),
                            LayoutScale(s_adjust_img.forwarder_icon ? 24.0f : 10.0f));
      dl->AddRect(p0, p1, ImGui::GetColorU32(UITextHighlightColor),
                  LayoutScale(s_adjust_img.forwarder_icon ? 24.0f : 10.0f), 0, LayoutScale(2.0f));
      if (s_adjust_img.disc_art)
      {
        const ImVec2 cc((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
        const float rr = prev_px * 0.5f;
        dl->AddCircle(cc, rr, ImGui::GetColorU32(UITextHighlightColor), 64, LayoutScale(2.2f));
        dl->AddCircle(cc, rr * 0.28f, IM_COL32(255, 255, 255, 160), 48, LayoutScale(1.4f));
        dl->AddCircleFilled(cc, rr * 0.145f, IM_COL32(10, 13, 20, 220), 32);
        dl->AddCircle(cc, rr * 0.145f, IM_COL32(255, 255, 255, 200), 32, LayoutScale(1.6f));
      }

      ImGui::InvisibleButton("##adj-drag", ImVec2(prev_px, prev_px));
      if (!child_open)
      {
        float tdx = 0.0f, tdy = 0.0f, tsx = 0.0f, tsy = 0.0f;
        if (SwitchInputSource::ConsumeTouchDragDelta(&tdx, &tdy, &tsx, &tsy) &&
            tsx >= p0.x && tsx <= p1.x && tsy >= p0.y && tsy <= p1.y)
        {
          s_adjust_img.params.pan_x -= tdx / (prev_px * 0.45f);
          s_adjust_img.params.pan_y -= tdy / (prev_px * 0.45f);
          s_adjust_img.params = NXArtwork::ClampCrop(s_adjust_img.params);
          s_adjust_img.preview_dirty = true;
        }
        else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 2.0f))
        {
          const ImVec2 d = ImGui::GetIO().MouseDelta;
          s_adjust_img.params.pan_x -= d.x / (prev_px * 0.45f);
          s_adjust_img.params.pan_y -= d.y / (prev_px * 0.45f);
          s_adjust_img.params = NXArtwork::ClampCrop(s_adjust_img.params);
          s_adjust_img.preview_dirty = true;
        }
      }

      ImGui::SetCursorScreenPos(ImVec2(p1.x + LayoutScale(28.0f), p0.y));
      ImGui::BeginGroup();
      const ImVec2 bsz(LayoutScale(390.0f), LayoutScale(40.0f));
      if (DrawModalBtn(dl, s_adjust_img.params.fill_mode ? ICON_FA_CHECK "  Mode: Fill (X to toggle)"
                                                         : ICON_FA_IMAGE "  Mode: Fit (X to toggle)",
                       bsz, false, pad_ok && s_adjust_img.focus_idx == 0, s_adjust_img.focus_idx == 0))
      {
        s_adjust_img.focus_idx = 0;
        s_adjust_img.params.fill_mode = !s_adjust_img.params.fill_mode;
        s_adjust_img.preview_dirty = true;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::ToggleOn);
      }
      ImGui::Spacing();
      auto adj_slider = [&](int idx, const char* id_str, const char* label, const char* fmt_str,
                            float* val, float min_v, float max_v, float step_v) {
        const ImVec2 sp = ImGui::GetCursorScreenPos();
        const float sw = LayoutScale(390.0f);
        const float sh = LayoutScale(48.0f);
        const bool is_foc = (s_adjust_img.focus_idx == idx);
        const ImGuiID sid = ImGui::GetID(id_str);
        ImGui::Dummy(ImVec2(sw, sh));
        if (is_foc)
        {
          dl->AddRectFilled(sp, ImVec2(sp.x + sw, sp.y + sh), ImGui::GetColorU32(UIPrimaryLightColor), LayoutScale(8.0f));
          dl->AddRect(sp, ImVec2(sp.x + sw, sp.y + sh), ImGui::GetColorU32(UITextHighlightColor), LayoutScale(8.0f), 0,
                      LayoutScale(1.6f));
        }
        const TinyString vt = TinyString::from_sprintf(fmt_str, *val);
        const ImVec2 vs = g_medium_font->CalcTextSizeA(LayoutScale(13.5f), FLT_MAX, 0.0f, vt.c_str());
        dl->AddText(g_medium_font, LayoutScale(14.5f), ImVec2(sp.x + LayoutScale(12), sp.y + LayoutScale(6)),
                    ImGui::GetColorU32(UIPrimaryTextColor), label);
        const ImVec2 vp_max(sp.x + sw - LayoutScale(10), sp.y + LayoutScale(24));
        const ImVec2 vp_min(vp_max.x - vs.x - LayoutScale(16), sp.y + LayoutScale(5));
        dl->AddRectFilled(vp_min, vp_max, ImGui::GetColorU32(UIPrimaryDarkColor), (vp_max.y - vp_min.y) * 0.5f);
        dl->AddText(g_medium_font, LayoutScale(13.0f),
                    ImVec2(std::floor((vp_min.x + vp_max.x - vs.x) * 0.5f + 0.5f),
                           std::floor((vp_min.y + vp_max.y - vs.y) * 0.5f + 0.5f)),
                    ImGui::GetColorU32(UIPrimaryTextColor), vt.c_str());
        const ImRect tr(ImVec2(sp.x + LayoutScale(12), sp.y + LayoutScale(32)),
                        ImVec2(sp.x + sw - LayoutScale(12), sp.y + LayoutScale(38)));
        const ImRect hr(ImVec2(sp.x, sp.y + LayoutScale(18)), ImVec2(sp.x + sw, sp.y + sh + LayoutScale(4)));
        const bool ch = ImGuiFullscreen::DrawModernSliderFloat(
          sid, tr, hr, val, min_v, max_v, step_v, is_foc && !child_open, !child_open, false, !child_open, true,
          ImGuiFullscreen::SliderVisualStyle::CompactPanel);
        if (ch)
        {
          s_adjust_img.focus_idx = idx;
          s_adjust_img.params = NXArtwork::ClampCrop(s_adjust_img.params);
          s_adjust_img.preview_dirty = true;
        }
      };
      adj_slider(1, "##adj_zoom",
                 NXUIAssets::IsSingleJoyConPromptsActive() ? (ICON_FA_SEARCH_PLUS "  Zoom (SL/SR)")
                                                           : (ICON_FA_SEARCH_PLUS "  Zoom (L/R)"),
                 "%.2fx", &s_adjust_img.params.zoom, 1.0f, 3.0f, 0.05f);
      ImGui::Dummy(ImVec2(0, LayoutScale(3.0f)));
      adj_slider(2, "##adj_panx", ICON_FA_RULER_HORIZONTAL "  Pan X", "%+.2f", &s_adjust_img.params.pan_x, -1.0f, 1.0f, 0.05f);
      ImGui::Dummy(ImVec2(0, LayoutScale(3.0f)));
      adj_slider(3, "##adj_pany", ICON_FA_RULER_VERTICAL "  Pan Y", "%+.2f", &s_adjust_img.params.pan_y, -1.0f, 1.0f, 0.05f);
      ImGui::Dummy(ImVec2(0, LayoutScale(6.0f)));
      if (DrawModalBtn(dl, ICON_FA_UNDO "  Reset Crop (Y)", bsz, false,
                       pad_ok && s_adjust_img.focus_idx == 4, s_adjust_img.focus_idx == 4))
      {
        s_adjust_img.focus_idx = 4;
        s_adjust_img.params = {true, 1.0f, 0.0f, 0.0f, 0xFF101624u};
        s_adjust_img.preview_dirty = true;
      }
      ImGui::Spacing();
      if (DrawModalBtn(dl, s_adjust_img.forwarder_icon ? ICON_FA_SAVE "  Save 256x256 HOME Icon (A)"
                                                       : ICON_FA_SAVE "  Save 512x512 Cover (A)",
                       bsz, true, pad_ok && (s_adjust_img.focus_idx == 5 || s_adjust_img.focus_idx == 1 ||
                                             s_adjust_img.focus_idx == 2 || s_adjust_img.focus_idx == 3),
                       s_adjust_img.focus_idx == 5))
      {
        const bool ok = s_adjust_img.forwarder_icon
                          ? NXArtwork::SaveAdjustedForwarderIcon(s_adjust_img.src_img, s_adjust_img.params,
                                                                 s_adjust_img.dest_path)
                          : NXArtwork::SaveAdjustedCover(s_adjust_img.src_img, s_adjust_img.params,
                                                         s_adjust_img.dest_path);
        if (ok)
        {
          ImGuiFullscreen::InvalidateCachedTexture(s_adjust_img.dest_path);
          InvalidateCoverCache();
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
          ShowToast("Artwork Saved", s_adjust_img.forwarder_icon ? "Updated HOME forwarder icon." : "Updated game cover.");
          auto cb = std::move(s_adjust_img.on_saved);
          const std::string saved = s_adjust_img.dest_path;
          CloseNXAdjustImageModal();
          if (cb)
            cb(saved);
          ImGui::EndGroup();
          ImGui::End();
          ImGui::PopStyleColor(3);
          ImGui::PopStyleVar(2);
          return;
        }
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
        ImGuiFullscreen::OpenInfoMessageDialog("Save Failed",
                                               fmt::format("Could not write image to:\n{}", s_adjust_img.dest_path));
      }
      ImGui::Spacing();
      if (DrawModalBtn(dl, ICON_FA_TIMES "  Cancel (B)", bsz, false,
                       pad_ok && s_adjust_img.focus_idx == 6, s_adjust_img.focus_idx == 6))
      {
        CloseNXAdjustImageModal();
        ImGui::EndGroup();
        ImGui::End();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        return;
      }
      ImGui::EndGroup();

      ImGui::SetCursorPosY(sz.y - LayoutScale(52.0f));
      ImGui::Separator();
      const float fy = ImGui::GetCursorScreenPos().y + LayoutScale(19.0f);
      const ImU32 pfg = ImGui::GetColorU32(UIPrimaryTextColor);
      const std::array<NXUIAssets::PromptItem, 7> adj_prompts = {{
        {NXUIAssets::PromptIcon::DPad, "Adjust"},
        {NXUIAssets::PromptIcon::L, "Out"},
        {NXUIAssets::PromptIcon::R, "In"},
        {NXUIAssets::PromptIcon::X, "Fit/Fill"},
        {NXUIAssets::PromptIcon::Y, "Reset"},
        {NXUIAssets::PromptIcon::A, "Select"},
        {NXUIAssets::PromptIcon::B, "Cancel"},
      }};
      NXUIAssets::DrawPromptBar(adj_prompts, pos.x + sz.x - LayoutScale(24.0f), fy, 14.5f, 22.0f, false, pfg, pfg);
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    return;
  }

  // 2) Artwork Manager Modal (aspect-preserving thumbnails + integrated Disc Art picker + full 2D grid nav)
  if (s_art_modal.open)
  {
    const bool can_pad = !child_open && ImGui::GetFrameCount() > s_art_modal.open_frame;
    const bool in_disc_browser = s_art_modal.disc_browser_mode;
    const bool in_items = !in_disc_browser && !s_art_modal.items.empty();
    const bool in_games = !in_disc_browser && s_art_modal.games.size() > 0 && !in_items;
    const int n_right = in_disc_browser ? static_cast<int>(s_art_modal.disc_entries.size())
                      : in_items ? static_cast<int>(s_art_modal.items.size())
                                 : static_cast<int>(s_art_modal.games.size());
    const int grid_cols = in_disc_browser ? 3 : in_items ? (s_art_modal.heroes_mode ? 2 : 3) : 1;

    if (can_pad && WantsToCloseMenu())
    {
      if (in_disc_browser)
      {
        if (!s_art_modal.disc_entries.empty() && s_art_modal.disc_entries[0].is_parent && s_art_modal.right_idx >= 0)
        {
          LoadDiscBrowserDir(s_art_modal.disc_entries[0].full_path);
        }
        else
        {
          s_art_modal.disc_browser_mode = false;
          s_art_modal.right_idx = -1;
          s_art_modal.sgdb_status = NXArtwork::HasApiKey()
            ? fmt::format("SteamGridDB ready (key {})", NXArtwork::MaskApiKey(NXArtwork::LoadApiKey()))
            : "SteamGridDB API key not set";
        }
      }
      else if (in_items)
      {
        s_art_modal.items.clear();
        s_art_modal.right_idx = s_art_modal.games.empty()
                                  ? -1
                                  : std::clamp(s_art_modal.last_game_idx, 0, static_cast<int>(s_art_modal.games.size()) - 1);
        s_art_modal.scroll_dirty = true;
      }
      else if (s_art_modal.right_idx >= 0)
      {
        s_art_modal.right_idx = -1;
      }
      else
      {
        CloseNXArtworkModal();
        return;
      }
    }

    const bool pad_up = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    const bool pad_down = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow));
    const bool pad_left = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
    const bool pad_right = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) || ImGui::IsKeyPressed(ImGuiKey_RightArrow));
    const bool pad_ok = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false));
    const bool pad_search = can_pad && ImGui::IsKeyPressed(ImGuiKey_NavGamepadInput, false);
    const bool pad_l = can_pad && ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false);
    const bool pad_r = can_pad && ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false);

    if (pad_search && !in_disc_browser)
      OpenCustomSGDBSearchKeyboard();
    else if ((pad_l || pad_r) && in_disc_browser)
    {
      const int next_tab = (s_art_modal.disc_source_tab + (pad_r ? 1 : 2)) % 3;
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      OpenDiscArtBrowser(next_tab);
    }
    else if ((pad_l || pad_r) && (in_items || in_games))
    {
      const bool next_heroes = pad_r ? true : false;
      if (in_items && s_art_modal.active_game_id != 0 && next_heroes != s_art_modal.heroes_mode)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        FetchArtworkSGDBMedia(s_art_modal.active_game_id, next_heroes);
      }
      else if (in_games && next_heroes != s_art_modal.heroes_mode)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_art_modal.heroes_mode = next_heroes;
      }
    }
    else if (pad_up)
    {
      if (s_art_modal.right_idx >= 0)
      {
        if (s_art_modal.right_idx >= grid_cols)
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
          s_art_modal.right_idx -= grid_cols;
          s_art_modal.scroll_dirty = true;
        }
      }
      else if (s_art_modal.focus_idx > 0)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_art_modal.focus_idx--;
      }
    }
    else if (pad_down)
    {
      if (s_art_modal.right_idx >= 0)
      {
        const int next = std::min(std::max(0, n_right - 1), s_art_modal.right_idx + grid_cols);
        if (next != s_art_modal.right_idx)
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
          s_art_modal.right_idx = next;
          s_art_modal.scroll_dirty = true;
        }
      }
      else if (s_art_modal.focus_idx < 6)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_art_modal.focus_idx++;
      }
    }
    else if (pad_right && n_right > 0)
    {
      if (s_art_modal.right_idx < 0)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_art_modal.right_idx = in_games ? std::clamp(s_art_modal.last_game_idx, 0, n_right - 1) : 0;
        s_art_modal.scroll_dirty = true;
      }
      else if ((in_items || in_disc_browser) && (s_art_modal.right_idx % grid_cols) + 1 < grid_cols && s_art_modal.right_idx + 1 < n_right)
      {
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
        s_art_modal.right_idx++;
        s_art_modal.scroll_dirty = true;
      }
    }
    else if (pad_left && s_art_modal.right_idx >= 0)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      if ((in_items || in_disc_browser) && (s_art_modal.right_idx % grid_cols) > 0)
      {
        s_art_modal.right_idx--;
        s_art_modal.scroll_dirty = true;
      }
      else
      {
        if (in_games)
          s_art_modal.last_game_idx = s_art_modal.right_idx;
        s_art_modal.right_idx = -1;
      }
    }

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), display, IM_COL32(5, 8, 16, 204));
    const ImVec2 sz(LayoutScale(1060.0f), LayoutScale(600.0f));
    const ImVec2 pos(std::floor((display.x - sz.x) * 0.5f), std::floor((display.y - sz.y) * 0.5f));
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(sz, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(16.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, LayoutScale(1.2f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(LayoutScale(22.0f), LayoutScale(18.0f)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGuiFullscreen::UIPopupBackgroundColor);
    ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
    ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin("##nx-artwork-modal", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav |
                       (child_open ? ImGuiWindowFlags_NoInputs : 0)))
    {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      ImGui::PushFont(g_large_font);
      ImGui::TextColored(UIPrimaryTextColor, ICON_FA_IMAGE "  Manage Artwork  -  %s", CleanSGDBQuery(s_art_modal.clean_title).c_str());
      ImGui::PopFont();
      ImGui::TextColored(UIDisabledColor, "%s  |  %s",
                         s_art_modal.serial.empty() ? "No Serial" : s_art_modal.serial.c_str(),
                         s_art_modal.sgdb_status.c_str());
      dl->AddLine(ImVec2(pos.x + LayoutScale(22.0f), ImGui::GetCursorScreenPos().y + LayoutScale(6.0f)),
                  ImVec2(pos.x + sz.x - LayoutScale(22.0f), ImGui::GetCursorScreenPos().y + LayoutScale(6.0f)),
                  ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(1.0f));
      ImGui::Dummy(ImVec2(0, LayoutScale(14.0f)));

      const ImVec2 lp = ImGui::GetCursorScreenPos();
      const float cov_sz = LayoutScale(214.0f);
      dl->AddRectFilled(lp, ImVec2(lp.x + cov_sz, lp.y + cov_sz), IM_COL32(14, 19, 30, 255), LayoutScale(10.0f));
      if (in_disc_browser)
      {
        const std::string& disc_prev_path = !s_art_modal.current_disc_art.empty()
                                              ? s_art_modal.current_disc_art
                                              : s_art_modal.current_cover;
        GPUTexture* disc_tex = !disc_prev_path.empty() ? GetCachedTextureAsync(disc_prev_path.c_str()) : nullptr;
        NXUIAssets::DrawTexturedDisc(dl, disc_tex,
                                     ImVec2(lp.x + cov_sz * 0.5f, lp.y + cov_sz * 0.48f),
                                     LayoutScale(76.0f), 0.0f, IM_COL32_WHITE, false,
                                     s_theme == NXTheme::Dark, ImGui::GetColorU32(UITextHighlightColor), false);
        const char* dlbl = !s_art_modal.current_disc_art.empty() ? "Current Disc Art" : "Cover Fallback";
        const ImVec2 dls = g_medium_font->CalcTextSizeA(LayoutScale(12.5f), FLT_MAX, 0.0f, dlbl);
        dl->AddText(g_medium_font, LayoutScale(12.5f),
                    ImVec2(lp.x + (cov_sz - dls.x) * 0.5f, lp.y + cov_sz - LayoutScale(22.0f)),
                    ImGui::GetColorU32(UIDisabledColor), dlbl);
      }
      else if (GPUTexture* cur_tex = !s_art_modal.current_cover.empty()
                                       ? GetCachedTextureAsync(s_art_modal.current_cover.c_str())
                                       : nullptr)
      {
        const auto fr = NXArtwork::FitRect(lp.x + LayoutScale(6.0f), lp.y + LayoutScale(6.0f),
                                           cov_sz - LayoutScale(12.0f), cov_sz - LayoutScale(12.0f),
                                           static_cast<float>(cur_tex->GetWidth()),
                                           static_cast<float>(cur_tex->GetHeight()));
        dl->AddImageRounded(cur_tex, ImVec2(fr.x, fr.y), ImVec2(fr.x + fr.w, fr.y + fr.h), ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32(255, 255, 255, 255), LayoutScale(6.0f));
      }
      else
      {
        const char* nc = "No Cover";
        const ImVec2 ns = g_medium_font->CalcTextSizeA(LayoutScale(14.0f), FLT_MAX, 0.0f, nc);
        dl->AddText(g_medium_font, LayoutScale(14.0f),
                    ImVec2(lp.x + (cov_sz - ns.x) * 0.5f, lp.y + (cov_sz - ns.y) * 0.5f),
                    ImGui::GetColorU32(UIDisabledColor), nc);
      }
      dl->AddRect(lp, ImVec2(lp.x + cov_sz, lp.y + cov_sz), ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(10.0f));

      ImGui::SetCursorScreenPos(ImVec2(lp.x, lp.y + cov_sz + LayoutScale(12.0f)));
      ImGui::BeginGroup();
      const ImVec2 absz(cov_sz, LayoutScale(34.0f));
      const bool left_active = (s_art_modal.right_idx < 0);
      auto abtn = [&](int idx, const char* label, bool primary_state = false) -> bool {
        const bool f = left_active && s_art_modal.focus_idx == idx;
        const bool hit = DrawModalBtn(dl, label, absz, f, f && pad_ok, primary_state);
        if (hit) { s_art_modal.right_idx = -1; s_art_modal.focus_idx = idx; }
        return hit;
      };
      if (abtn(0, ICON_FA_UPLOAD "  Import Local..."))
      {
        ImGuiFullscreen::FileSelectorFilters filters = {"*.png", "*.jpg", "*.jpeg", "*.webp"};
        OpenFileSelector(ICON_FA_IMAGE "  Choose Image", false, [](const std::string& p) {
          CloseFileSelector();
          if (p.empty()) return;
          const std::string dest = MakeCoverSavePath(s_art_modal.path, s_art_modal.serial, s_art_modal.raw_title);
          OpenNXAdjustImageModal(p, false, s_art_modal.clean_title, dest, [](const std::string& saved) {
            s_art_modal.current_cover = saved;
          });
        }, filters);
      }
      if (abtn(1, ICON_FA_COMPACT_DISC "  Disc Art", in_disc_browser))
      {
        OpenDiscArtBrowser(s_art_modal.disc_source_tab);
      }
      if (abtn(2, ICON_FA_SLIDERS_H "  Adjust Current"))
      {
        if (s_art_modal.current_cover.empty())
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
          ShowToast("No Cover", "Import or download artwork first.");
        }
        else
        {
          const std::string dest = MakeCoverSavePath(s_art_modal.path, s_art_modal.serial, s_art_modal.raw_title);
          OpenNXAdjustImageModal(s_art_modal.current_cover, false, s_art_modal.clean_title, dest,
                                 [](const std::string& saved) { s_art_modal.current_cover = saved; });
        }
      }
      if (abtn(3, ICON_FA_SEARCH "  SteamGridDB..."))
      {
        s_art_modal.disc_browser_mode = false;
        if (!NXArtwork::HasApiKey()) OpenNXSteamGridDBKeyDialog(true);
        else StartArtworkSGDBSearch(s_art_modal.clean_title);
      }
      if (abtn(4, ICON_FA_KEY "  API Key"))
        OpenNXSteamGridDBKeyDialog();
      if (abtn(5, ICON_FA_TRASH "  Remove Cover"))
      {
        if (!s_art_modal.current_cover.empty())
        {
          const std::string target = s_art_modal.current_cover;
          OpenConfirmMessageDialog("Remove Cover?", fmt::format("Delete cover file?\n{}", target),
                                   [target](bool yes) {
                                     if (!yes) return;
                                     FileSystem::DeleteFile(target.c_str());
                                     ImGuiFullscreen::InvalidateCachedTexture(target);
                                     InvalidateCoverCache();
                                     s_art_modal.current_cover.clear();
                                     SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                                   });
        }
      }
      if (abtn(6, ICON_FA_TIMES "  Close"))
      {
        CloseNXArtworkModal();
        ImGui::EndGroup();
        ImGui::End();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(3);
        return;
      }
      ImGui::EndGroup();

      // Right column header: Disc Art location chips OR SteamGridDB Covers / Heroes toggles
      const float rx = lp.x + cov_sz + LayoutScale(24.0f);
      const float rw_total = sz.x - cov_sz - LayoutScale(68.0f);
      ImGui::SetCursorScreenPos(ImVec2(rx, lp.y));
      if (in_disc_browser)
      {
        if (DrawModalBtn(dl, ICON_FA_COMPACT_DISC "  Discs", ImVec2(LayoutScale(106.0f), LayoutScale(32.0f)), false, false,
                         s_art_modal.disc_source_tab == 0))
          OpenDiscArtBrowser(0);
        ImGui::SameLine(0, LayoutScale(8.0f));
        if (DrawModalBtn(dl, ICON_FA_IMAGE "  Covers", ImVec2(LayoutScale(112.0f), LayoutScale(32.0f)), false, false,
                         s_art_modal.disc_source_tab == 1))
          OpenDiscArtBrowser(1);
        ImGui::SameLine(0, LayoutScale(8.0f));
        if (DrawModalBtn(dl, ICON_FA_FOLDER_OPEN "  SD Card", ImVec2(LayoutScale(118.0f), LayoutScale(32.0f)), false, false,
                         s_art_modal.disc_source_tab == 2))
          OpenDiscArtBrowser(2);
        ImGui::SameLine(0, LayoutScale(14.0f));
        const std::string crumb = s_art_modal.disc_dir.size() > 36
          ? ("..." + s_art_modal.disc_dir.substr(s_art_modal.disc_dir.size() - 33))
          : s_art_modal.disc_dir;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + LayoutScale(7.0f));
        ImGui::TextColored(UIDisabledColor, "%s", crumb.c_str());
        ImGui::SetCursorScreenPos(ImVec2(rx, lp.y + LayoutScale(42.0f)));
      }
      else if (in_items || in_games)
      {
        if (in_items)
        {
          if (DrawModalBtn(dl, ICON_FA_UNDO "  Matches", ImVec2(LayoutScale(128.0f), LayoutScale(32.0f)), false, false))
          {
            s_art_modal.items.clear();
            s_art_modal.right_idx = s_art_modal.games.empty()
                                      ? -1
                                      : std::clamp(s_art_modal.last_game_idx, 0, static_cast<int>(s_art_modal.games.size()) - 1);
            s_art_modal.scroll_dirty = true;
          }
          ImGui::SameLine(0, LayoutScale(8.0f));
        }
        if (DrawModalBtn(dl, "Covers", ImVec2(LayoutScale(98.0f), LayoutScale(32.0f)), false, false, !s_art_modal.heroes_mode))
        {
          if (in_items && s_art_modal.active_game_id != 0) FetchArtworkSGDBMedia(s_art_modal.active_game_id, false);
          else s_art_modal.heroes_mode = false;
        }
        ImGui::SameLine(0, LayoutScale(6.0f));
        if (DrawModalBtn(dl, "Heroes", ImVec2(LayoutScale(98.0f), LayoutScale(32.0f)), false, false, s_art_modal.heroes_mode))
        {
          if (in_items && s_art_modal.active_game_id != 0) FetchArtworkSGDBMedia(s_art_modal.active_game_id, true);
          else s_art_modal.heroes_mode = true;
        }
        ImGui::SameLine(0, LayoutScale(8.0f));
        if (DrawModalBtn(dl, ICON_FA_SEARCH "  Edit Search", ImVec2(LayoutScale(140.0f), LayoutScale(32.0f)), false, false))
          OpenCustomSGDBSearchKeyboard();
        ImGui::SetCursorScreenPos(ImVec2(rx, lp.y + LayoutScale(42.0f)));
      }

      const float child_h = sz.y - LayoutScale(in_disc_browser || in_items || in_games ? 186.0f : 144.0f);
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, LayoutScale(6.0f));
      if (ImGui::BeginChild("nx-sgdb-results", ImVec2(rw_total, child_h),
                            false, ImGuiWindowFlags_NoNav | (child_open ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0)))
      {
        ImDrawList* rdl = ImGui::GetWindowDrawList();
        if (SwitchInputSource::IsTouchDragging() || std::abs(ImGui::GetIO().MouseWheel) > 0.001f)
        {
          s_art_modal.scroll_dirty = false;
          s_art_modal.results_scroll = ImGui::GetScrollY();
        }
        if (in_disc_browser)
        {
          if (s_art_modal.disc_entries.empty())
          {
            ImGui::PushFont(g_large_font);
            ImGui::TextColored(UIPrimaryTextColor, "No Disc Images Here");
            ImGui::PopFont();
            ImGui::Spacing();
            ImGui::TextWrapped("Place PNG, JPG, or WebP disc artwork inside covers/discs,\n"
                               "or press %s to browse your Covers folder or SD Card.",
                               NXUIAssets::IsSingleJoyConPromptsActive() ? "SL / SR" : "L / R");
          }
          else
          {
            const float gap = LayoutScale(12.0f);
            const float avail_w = ImGui::GetWindowWidth() - LayoutScale(12.0f);
            const float card_w = std::floor((avail_w - gap * (grid_cols - 1)) / static_cast<float>(grid_cols));
            const float card_h = LayoutScale(164.0f);
            const float row_stride = card_h + gap;
            if (s_art_modal.scroll_dirty && s_art_modal.right_idx >= 0)
            {
              const int row = s_art_modal.right_idx / grid_cols;
              const float top = row * row_stride;
              const float bot = top + card_h;
              const float wh = ImGui::GetWindowHeight();
              const float max_s = ImGui::GetScrollMaxY();
              float target_s = std::clamp(s_art_modal.results_scroll, 0.0f, max_s);
              if (top < target_s) target_s = std::max(0.0f, top - LayoutScale(4.0f));
              else if (bot > target_s + wh) target_s = std::min(max_s, bot - wh + LayoutScale(4.0f));
              if (s_reduce_animations || std::abs(target_s - s_art_modal.results_scroll) < 1.0f)
              {
                s_art_modal.results_scroll = target_s;
                s_art_modal.scroll_dirty = false;
              }
              else
              {
                s_art_modal.results_scroll += (target_s - s_art_modal.results_scroll) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
              }
              ImGui::SetScrollY(std::clamp(s_art_modal.results_scroll, 0.0f, max_s));
            }
            else
            {
              s_art_modal.results_scroll = ImGui::GetScrollY();
            }

            std::string next_dir;
            std::string pick_image;
            for (int idx = 0; idx < static_cast<int>(s_art_modal.disc_entries.size()); idx++)
            {
              const auto& entry = s_art_modal.disc_entries[idx];
              const int col = idx % grid_cols;
              if (col > 0) ImGui::SameLine(0, gap);
              ImGui::PushID(idx + 5000);
              const ImVec2 ip = ImGui::GetCursorScreenPos();
              const ImVec2 isz(card_w, card_h);
              const bool f = (s_art_modal.right_idx == idx);
              const bool clicked = ImGui::InvisibleButton("##disc_item", isz);
              const bool hovered = !IsGamepadInputSource() && !SwitchInputSource::IsTouchDragging() && ImGui::IsItemHovered();
              const bool hit = clicked || (f && pad_ok);

              rdl->AddRectFilled(ip, ip + isz, IM_COL32(16, 22, 36, 255), LayoutScale(12.0f));
              if (entry.is_dir)
              {
                const char* ic = entry.is_parent ? ICON_FA_UNDO : ICON_FA_FOLDER;
                const ImVec2 ic_sz = g_large_font->CalcTextSizeA(LayoutScale(38.0f), FLT_MAX, 0.0f, ic);
                rdl->AddText(g_large_font, LayoutScale(38.0f),
                             ImVec2(ip.x + (isz.x - ic_sz.x) * 0.5f, ip.y + LayoutScale(40.0f)),
                             ImGui::GetColorU32(entry.is_parent ? UIDisabledColor : UISecondaryStrongColor), ic);
              }
              else
              {
                GPUTexture* t = GetCachedTextureAsync(entry.full_path.c_str());
                NXUIAssets::DrawTexturedDisc(rdl, t,
                                             ImVec2(ip.x + isz.x * 0.5f, ip.y + LayoutScale(64.0f)),
                                             LayoutScale(48.0f), 0.0f, IM_COL32_WHITE, f || hovered,
                                             s_theme == NXTheme::Dark, ImGui::GetColorU32(UITextHighlightColor), false);
              }

              std::string lbl = entry.name;
              const float label_px = LayoutScale(13.5f);
              const float max_lw = isz.x - LayoutScale(20.0f);
              if (g_medium_font->CalcTextSizeA(label_px, FLT_MAX, 0.0f, lbl.c_str()).x > max_lw && lbl.size() > 12)
              {
                while (lbl.size() > 6 &&
                       g_medium_font->CalcTextSizeA(label_px, FLT_MAX, 0.0f, (lbl + "...").c_str()).x > max_lw)
                  lbl.pop_back();
                lbl += "...";
              }
              const ImVec2 ls = g_medium_font->CalcTextSizeA(label_px, FLT_MAX, 0.0f, lbl.c_str());
              rdl->AddText(g_medium_font, label_px,
                           ImVec2(ip.x + (isz.x - ls.x) * 0.5f, ip.y + isz.y - LayoutScale(32.0f)),
                           ImGui::GetColorU32(UIPrimaryTextColor), lbl.c_str());

              if (f || hovered)
              {
                rdl->AddRect(ip - ImVec2(1.5f, 1.5f), ip + isz + ImVec2(1.5f, 1.5f),
                             ImGui::GetColorU32(ImGuiFullscreen::ModAlpha(UITextHighlightColor, 0.30f)),
                             LayoutScale(13.5f), 0, LayoutScale(3.0f));
                rdl->AddRect(ip, ip + isz, ImGui::GetColorU32(UITextHighlightColor), LayoutScale(12.0f), 0, LayoutScale(2.4f));
              }
              else
              {
                rdl->AddRect(ip, ip + isz, ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(12.0f), 0, LayoutScale(1.0f));
              }

              if (hit)
              {
                s_art_modal.right_idx = idx;
                SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                if (entry.is_dir)
                  next_dir = entry.full_path;
                else
                  pick_image = entry.full_path;
              }
              ImGui::PopID();
            }
            if (!next_dir.empty())
              LoadDiscBrowserDir(next_dir);
            else if (!pick_image.empty())
            {
              const std::string dest = MakeDiscArtSavePath(s_art_modal.raw_title);
              OpenNXAdjustImageModal(pick_image, false, s_art_modal.clean_title, dest, [](const std::string& saved) {
                s_art_modal.current_disc_art = saved;
                ResetDashboardMedia();
              }, true);
            }
          }
        }
        else if (s_art_modal.games.empty() && s_art_modal.items.empty())
        {
          ImGui::PushFont(g_large_font);
          ImGui::TextColored(UIPrimaryTextColor, "Local Artwork & SteamGridDB");
          ImGui::PopFont();
          ImGui::Spacing();
          ImGui::TextWrapped("%s",
                             "- Use \"Import Local...\" to pick any PNG, JPG, or WebP from SD.\n"
                             "- Use \"Adjust Current\" to crop (Fill/Fit), zoom, and pan.\n"
                             "- Use \"SteamGridDB...\" with your own API key to browse covers and hero banners.\n\n"
                             "Press Y anytime to run a custom SteamGridDB title search.\n"
                             "Existing custom artwork is never overwritten automatically.");
        }
        else if (in_items)
        {
          const float gap = LayoutScale(12.0f);
          const float avail_w = ImGui::GetWindowWidth() - LayoutScale(12.0f);
          const float card_w = std::floor((avail_w - gap * (grid_cols - 1)) / static_cast<float>(grid_cols));
          const float card_h = LayoutScale(s_art_modal.heroes_mode ? 146.0f : 196.0f);
          const float row_stride = card_h + gap;

          if (s_art_modal.scroll_dirty && s_art_modal.right_idx >= 0)
          {
            const int row = s_art_modal.right_idx / grid_cols;
            const float top = row * row_stride;
            const float bot = top + card_h;
            const float wh = ImGui::GetWindowHeight();
            const float max_s = ImGui::GetScrollMaxY();
            float target_s = std::clamp(s_art_modal.results_scroll, 0.0f, max_s);
            if (top < target_s) target_s = std::max(0.0f, top - LayoutScale(4.0f));
            else if (bot > target_s + wh) target_s = std::min(max_s, bot - wh + LayoutScale(4.0f));
            if (s_reduce_animations || std::abs(target_s - s_art_modal.results_scroll) < 1.0f)
            {
              s_art_modal.results_scroll = target_s;
              s_art_modal.scroll_dirty = false;
            }
            else
            {
              s_art_modal.results_scroll += (target_s - s_art_modal.results_scroll) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
            }
            ImGui::SetScrollY(std::clamp(s_art_modal.results_scroll, 0.0f, max_s));
          }
          else
          {
            s_art_modal.results_scroll = ImGui::GetScrollY();
          }

          for (int idx = 0; idx < static_cast<int>(s_art_modal.items.size()); idx++)
          {
            const auto& item = s_art_modal.items[idx];
            const int col = idx % grid_cols;
            if (col > 0) ImGui::SameLine(0, gap);
            ImGui::PushID(static_cast<int>(item.id));
            const ImVec2 ip = ImGui::GetCursorScreenPos();
            const ImVec2 isz(card_w, card_h);
            const bool f = (s_art_modal.right_idx == idx);
            const bool clicked = ImGui::InvisibleButton("##art", isz);
            const bool hovered = !IsGamepadInputSource() && !SwitchInputSource::IsTouchDragging() && ImGui::IsItemHovered();
            const bool hit = clicked || (f && pad_ok);

            rdl->AddRectFilled(ip, ip + isz, IM_COL32(16, 22, 36, 255), LayoutScale(10.0f));
            bool drew_img = false;
            if (auto tit = s_art_modal.thumb_paths.find(item.id); tit != s_art_modal.thumb_paths.end())
            {
              if (GPUTexture* t = GetCachedTextureAsync(tit->second.c_str()))
              {
                const auto fr = NXArtwork::FitRect(ip.x + LayoutScale(6.0f), ip.y + LayoutScale(6.0f),
                                                   isz.x - LayoutScale(12.0f), isz.y - LayoutScale(32.0f),
                                                   static_cast<float>(t->GetWidth()),
                                                   static_cast<float>(t->GetHeight()));
                rdl->AddImageRounded(t, ImVec2(fr.x, fr.y), ImVec2(fr.x + fr.w, fr.y + fr.h),
                                     ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), LayoutScale(6.0f));
                drew_img = true;
              }
            }
            if (!drew_img)
            {
              const char* msg = HasThumbId(s_art_modal.thumb_failed, item.id) ? "Preview N/A" : "Loading...";
              const ImVec2 ms = g_medium_font->CalcTextSizeA(LayoutScale(14.0f), FLT_MAX, 0.0f, msg);
              rdl->AddText(g_medium_font, LayoutScale(14.0f),
                           ImVec2(ip.x + (isz.x - ms.x) * 0.5f, ip.y + (isz.y - LayoutScale(24.0f) - ms.y) * 0.5f),
                           ImGui::GetColorU32(UIDisabledColor), msg);
            }

            if (f || hovered)
            {
              rdl->AddRect(ip - ImVec2(1.5f, 1.5f), ip + isz + ImVec2(1.5f, 1.5f),
                           ImGui::GetColorU32(ImGuiFullscreen::ModAlpha(UITextHighlightColor, 0.30f)),
                           LayoutScale(11.5f), 0, LayoutScale(3.0f));
              rdl->AddRect(ip, ip + isz, ImGui::GetColorU32(UITextHighlightColor), LayoutScale(10.0f), 0, LayoutScale(2.5f));
            }
            else
            {
              rdl->AddRect(ip, ip + isz, ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(10.0f), 0, LayoutScale(1.0f));
            }

            const std::string tag = fmt::format("{}x{}", item.width, item.height);
            const ImVec2 ts = g_medium_font->CalcTextSizeA(LayoutScale(12.5f), FLT_MAX, 0.0f, tag.c_str());
            rdl->AddRectFilled(ImVec2(ip.x + LayoutScale(8.0f), ip.y + isz.y - LayoutScale(26.0f)),
                               ImVec2(ip.x + ts.x + LayoutScale(20.0f), ip.y + isz.y - LayoutScale(6.0f)),
                               IM_COL32(0, 0, 0, 190), LayoutScale(5.0f));
            rdl->AddText(g_medium_font, LayoutScale(12.5f),
                         ImVec2(ip.x + LayoutScale(14.0f), ip.y + isz.y - LayoutScale(23.0f)),
                         IM_COL32(255, 255, 255, 255), tag.c_str());
            if (hit)
            {
              s_art_modal.right_idx = idx;
              const std::string cache_full = MakeSGDBCachePath(item.id, item.url);
              s_art_modal.sgdb_status = "Downloading full-resolution artwork...";
              GetArtworkClient().DownloadToFile(item.url, cache_full, [](bool dok, std::string local, std::string err) {
                if (!dok)
                {
                  SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
                  s_art_modal.sgdb_status = err.empty() ? "Download failed." : err;
                  return;
                }
                const std::string dest = MakeCoverSavePath(s_art_modal.path, s_art_modal.serial, s_art_modal.raw_title);
                OpenNXAdjustImageModal(local, false, s_art_modal.clean_title, dest, [](const std::string& saved) {
                  s_art_modal.current_cover = saved;
                });
              });
            }
            ImGui::PopID();
          }
        }
        else
        {
          const float row_h = LayoutScale(44.0f);
          const float row_stride = row_h + LayoutScale(6.0f);
          if (s_art_modal.scroll_dirty && s_art_modal.right_idx >= 0)
          {
            const float top = s_art_modal.right_idx * row_stride;
            const float bot = top + row_h;
            const float wh = ImGui::GetWindowHeight();
            const float max_s = ImGui::GetScrollMaxY();
            float target_s = std::clamp(s_art_modal.results_scroll, 0.0f, max_s);
            if (top < target_s) target_s = std::max(0.0f, top - LayoutScale(4.0f));
            else if (bot > target_s + wh) target_s = std::min(max_s, bot - wh + LayoutScale(4.0f));
            if (s_reduce_animations || std::abs(target_s - s_art_modal.results_scroll) < 1.0f)
            {
              s_art_modal.results_scroll = target_s;
              s_art_modal.scroll_dirty = false;
            }
            else
            {
              s_art_modal.results_scroll += (target_s - s_art_modal.results_scroll) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
            }
            ImGui::SetScrollY(std::clamp(s_art_modal.results_scroll, 0.0f, max_s));
          }
          else
          {
            s_art_modal.results_scroll = ImGui::GetScrollY();
          }
          for (int idx = 0; idx < static_cast<int>(s_art_modal.games.size()); idx++)
          {
            const auto& g = s_art_modal.games[idx];
            ImGui::PushID(static_cast<int>(g.id));
            const float rw = ImGui::GetWindowWidth() - LayoutScale(12.0f);
            const bool f = (s_art_modal.right_idx == idx);
            if (DrawModalBtn(rdl, fmt::format("{}##g", g.name).c_str(), ImVec2(rw, row_h), f, f && pad_ok))
            {
              s_art_modal.last_game_idx = idx;
              FetchArtworkSGDBMedia(g.id, s_art_modal.heroes_mode);
            }
            ImGui::PopID();
          }
        }
      }
      ImGui::EndChild();
      ImGui::PopStyleVar();
      ImGui::PopStyleColor();

      // Unified Kenney bottom prompt bar inside Manage Artwork modal
      const float fy = pos.y + sz.y - LayoutScale(24.0f);
      const ImU32 pfg = ImGui::GetColorU32(UIPrimaryTextColor);
      if (in_disc_browser)
      {
        std::array<NXUIAssets::PromptItem, 4> art_prompts = {{
          {NXUIAssets::PromptIcon::L, "Prev Folder"},
          {NXUIAssets::PromptIcon::R, "Next Folder"},
          {NXUIAssets::PromptIcon::B, "Back"},
          {NXUIAssets::PromptIcon::A, "Select"},
        }};
        NXUIAssets::DrawPromptBar(art_prompts, pos.x + sz.x - LayoutScale(24.0f), fy, 15.0f, 23.0f, false, pfg, pfg);
      }
      else
      {
        std::array<NXUIAssets::PromptItem, 5> art_prompts = {{
          {NXUIAssets::PromptIcon::L, "Covers"},
          {NXUIAssets::PromptIcon::R, "Heroes"},
          {NXUIAssets::PromptIcon::Y, "Search"},
          {NXUIAssets::PromptIcon::B, in_items ? "Matches" : "Close"},
          {NXUIAssets::PromptIcon::A, "Select"},
        }};
        NXUIAssets::DrawPromptBar(art_prompts, pos.x + sz.x - LayoutScale(24.0f), fy, 15.0f, 23.0f, false, pfg, pfg);
      }
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
    return;
  }

  // 3) HOME Forwarder Setup Modal
  if (s_fwd_modal.open)
  {
    const bool can_pad = !child_open && ImGui::GetFrameCount() > s_fwd_modal.open_frame;
    if (can_pad && WantsToCloseMenu())
    {
      s_fwd_modal.open = false;
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
      return;
    }
    const bool pad_up = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    const bool pad_down = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow));
    const bool pad_ok = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false));
    if (pad_up) { SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move); s_fwd_modal.focus_idx = std::max(0, s_fwd_modal.focus_idx - 1); }
    if (pad_down) { SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move); s_fwd_modal.focus_idx = std::min(4, s_fwd_modal.focus_idx + 1); }

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), display, IM_COL32(5, 8, 16, 198));
    const ImVec2 sz(LayoutScale(760.0f), LayoutScale(440.0f));
    const ImVec2 pos(std::floor((display.x - sz.x) * 0.5f), std::floor((display.y - sz.y) * 0.5f));
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(sz, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(LayoutScale(24.0f), LayoutScale(20.0f)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGuiFullscreen::UIPopupBackgroundColor);
    ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
    ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin("##nx-forwarder-modal", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav |
                       (child_open ? ImGuiWindowFlags_NoInputs : 0)))
    {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      ImGui::PushFont(g_large_font);
      ImGui::TextColored(UIPrimaryTextColor, ICON_FA_HOME "  HOME Forwarder Setup");
      ImGui::PopFont();
      ImGui::TextColored(UIDisabledColor, "%s  |  256x256 Switch HOME Icon Preview",
                         s_fwd_modal.serial.empty() ? "No Serial" : s_fwd_modal.serial.c_str());
      ImGui::Spacing();

      const ImVec2 ip = ImGui::GetCursorScreenPos();
      const float ic = LayoutScale(256.0f);
      dl->AddRectFilled(ip, ImVec2(ip.x + ic, ip.y + ic), IM_COL32(16, 22, 36, 255), LayoutScale(20.0f));
      GPUTexture* tex = !s_fwd_modal.cover.empty() ? GetCachedTextureAsync(s_fwd_modal.cover.c_str())
                                                   : s_app_icon_texture.get();
      if (tex)
        dl->AddImageRounded(tex, ip, ImVec2(ip.x + ic, ip.y + ic), ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32(255, 255, 255, 255), LayoutScale(20.0f));
      dl->AddRect(ip, ImVec2(ip.x + ic, ip.y + ic), ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(20.0f), 0,
                  LayoutScale(2.0f));

      ImGui::SetCursorScreenPos(ImVec2(ip.x + ic + LayoutScale(26.0f), ip.y));
      ImGui::BeginGroup();
      ImGui::TextColored(UIPrimaryTextColor, "%s", s_fwd_modal.title.c_str());
      ImGui::Spacing();
      const ImVec2 bsz(LayoutScale(420.0f), LayoutScale(42.0f));
      auto fbtn = [&](int idx, const char* label, bool primary = false) -> bool {
        const bool f = (s_fwd_modal.focus_idx == idx);
        const bool hit = DrawModalBtn(dl, label, bsz, f, f && pad_ok, primary);
        if (hit) s_fwd_modal.focus_idx = idx;
        return hit;
      };
      if (fbtn(0, ICON_FA_WRENCH "  Edit HOME Title"))
      {
        Host::ShowSwitchSoftwareKeyboard(
          "HOME shortcut title",
          "Changes the HOME name only; saves and game identity stay the same.",
          s_fwd_modal.title, 127u, false, false,
          [](bool ok, std::string next_title) {
            if (!ok)
            {
              ShowToast("Title Unchanged", "Keyboard cancelled.");
              return;
            }
            if (!SwitchShortcuts::ValidTitle(next_title))
            {
              ImGuiFullscreen::OpenInfoMessageDialog(
                "Title Error",
                "Use a non-empty title of at most 511 UTF-8 bytes, without control characters.");
              return;
            }
            s_fwd_modal.title = std::move(next_title);
          });
      }
      ImGui::Spacing();
      if (fbtn(1, ICON_FA_SLIDERS_H "  Adjust Current Icon (256x256)"))
      {
        if (s_fwd_modal.cover.empty())
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
          ShowToast("No Icon Assigned", "Use Import & Crop Local Icon... first.");
        }
        else
        {
          const std::string dest = MakeForwarderIconSavePath(s_fwd_modal.serial, s_fwd_modal.title);
          OpenNXAdjustImageModal(s_fwd_modal.cover, true, s_fwd_modal.title, dest, [](const std::string& saved) {
            s_fwd_modal.cover = saved;
          });
        }
      }
      ImGui::Spacing();
      if (fbtn(2, ICON_FA_UPLOAD "  Import & Crop Local Icon..."))
      {
        ImGuiFullscreen::FileSelectorFilters filters = {"*.png", "*.jpg", "*.jpeg", "*.webp"};
        OpenFileSelector(ICON_FA_IMAGE "  Choose Forwarder Icon", false, [](const std::string& p) {
          CloseFileSelector();
          if (p.empty()) return;
          const std::string dest = MakeForwarderIconSavePath(s_fwd_modal.serial, s_fwd_modal.title);
          OpenNXAdjustImageModal(p, true, s_fwd_modal.title, dest, [](const std::string& saved) {
            s_fwd_modal.cover = saved;
          });
        }, filters);
      }
      ImGui::Spacing();
      if (fbtn(3, ICON_FA_HOME "  Create / Update HOME Forwarder", true))
      {
        Error error;
        if (SwitchShortcuts::Create(s_fwd_modal.path, s_fwd_modal.serial, s_fwd_modal.title, s_fwd_modal.cover, &error))
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Success);
          ShowToast("HOME Forwarder Ready", s_fwd_modal.title);
        }
        else
        {
          SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
          ImGuiFullscreen::OpenInfoMessageDialog("Forwarder Failed", error.GetDescription());
        }
      }
      ImGui::Spacing();
      if (fbtn(4, ICON_FA_TIMES "  Close (B)"))
      {
        s_fwd_modal.open = false;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
      }
      ImGui::EndGroup();

      ImGui::SetCursorPosY(sz.y - LayoutScale(50.0f));
      ImGui::Separator();
      ImGui::TextColored(UIDisabledColor, "Saves and memory cards stay shared in DuckStation-NX.");
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    return;
  }

  // 4) HOME Forwarder Manager Modal
  if (s_fwd_mgr.open)
  {
    const bool can_pad = !child_open && ImGui::GetFrameCount() > s_fwd_mgr.open_frame;
    if (can_pad && WantsToCloseMenu())
    {
      s_fwd_mgr.open = false;
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
      return;
    }
    const int max_focus = static_cast<int>(s_fwd_mgr.records.size()) * 2;
    s_fwd_mgr.focus_idx = std::clamp(s_fwd_mgr.focus_idx, 0, max_focus);
    const bool pad_up = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    const bool pad_down = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow));
    const bool pad_left = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
    const bool pad_right = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) || ImGui::IsKeyPressed(ImGuiKey_RightArrow));
    const bool pad_ok = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false));
    if (pad_up && s_fwd_mgr.focus_idx > 0) { SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move); s_fwd_mgr.focus_idx = std::max(0, s_fwd_mgr.focus_idx - 2); }
    if (pad_down && s_fwd_mgr.focus_idx < max_focus) { SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move); s_fwd_mgr.focus_idx = std::min(max_focus, s_fwd_mgr.focus_idx == 0 ? 1 : s_fwd_mgr.focus_idx + 2); }
    if (pad_left && s_fwd_mgr.focus_idx > 1 && (s_fwd_mgr.focus_idx % 2 == 0)) { SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move); s_fwd_mgr.focus_idx--; }
    if (pad_right && s_fwd_mgr.focus_idx > 0 && (s_fwd_mgr.focus_idx % 2 == 1) && s_fwd_mgr.focus_idx + 1 <= max_focus) { SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move); s_fwd_mgr.focus_idx++; }

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), display, IM_COL32(5, 8, 16, 198));
    const ImVec2 sz(LayoutScale(880.0f), LayoutScale(540.0f));
    const ImVec2 pos(std::floor((display.x - sz.x) * 0.5f), std::floor((display.y - sz.y) * 0.5f));
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(sz, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(LayoutScale(22.0f), LayoutScale(18.0f)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGuiFullscreen::UIPopupBackgroundColor);
    ImGui::PushStyleColor(ImGuiCol_Border, UIPrimaryLineColor);
    ImGui::PushStyleColor(ImGuiCol_NavHighlight, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin("##nx-fwd-mgr", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav |
                       (child_open ? ImGuiWindowFlags_NoInputs : 0)))
    {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      ImGui::PushFont(g_large_font);
      ImGui::TextColored(UIPrimaryTextColor, ICON_FA_HOME "  Manage HOME Forwarders (%zu)", s_fwd_mgr.records.size());
      ImGui::PopFont();
      ImGui::TextColored(UIDisabledColor,
                         "Removing a record clears DuckStation-NX metadata only. Uninstall the HOME icon via Switch HOME + > Manage Software.");
      ImGui::Spacing();
      if (DrawModalBtn(dl, ICON_FA_TIMES "  Close (B)", ImVec2(LayoutScale(140.0f), LayoutScale(36.0f)),
                       s_fwd_mgr.focus_idx == 0, s_fwd_mgr.focus_idx == 0 && pad_ok))
      {
        s_fwd_mgr.open = false;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Close);
        ImGui::End();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        return;
      }
      ImGui::Separator();
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
      if (ImGui::BeginChild("nx-fwd-list", ImVec2(0, ImGui::GetContentRegionAvail().y - LayoutScale(12.0f)),
                            false, ImGuiWindowFlags_NoNav | (child_open ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0)))
      {
        if (s_fwd_mgr.records.empty())
        {
          ImGui::Spacing();
          ImGui::TextColored(UIDisabledColor,
                             "No HOME forwarder records found yet.\nCreate one from any game in Library > HOME Shortcut.");
        }
        else
        {
          for (size_t i = 0; i < s_fwd_mgr.records.size(); i++)
          {
            const auto& rec = s_fwd_mgr.records[i];
            const bool exists = FileSystem::FileExists(rec.path.c_str());
            const int edit_f = 1 + static_cast<int>(i) * 2;
            const int rem_f = edit_f + 1;
            ImGui::PushID(static_cast<int>(i));
            ImGui::TextColored(UIPrimaryTextColor, "%s   [%s]", rec.title.c_str(), exists ? "Ready" : "Missing ROM");
            ImGui::TextColored(UIDisabledColor, "%s  |  %s", rec.serial.empty() ? "No Serial" : rec.serial.c_str(),
                               rec.path.c_str());
            if (DrawModalBtn(dl, ICON_FA_WRENCH "  Edit / Recreate", ImVec2(LayoutScale(180.0f), LayoutScale(34.0f)),
                             s_fwd_mgr.focus_idx == edit_f, s_fwd_mgr.focus_idx == edit_f && pad_ok))
              OpenNXForwarderModal(rec.path, rec.serial, rec.title, rec.cover);
            ImGui::SameLine(0, LayoutScale(10.0f));
            if (DrawModalBtn(dl, ICON_FA_TRASH "  Remove Record", ImVec2(LayoutScale(170.0f), LayoutScale(34.0f)),
                             s_fwd_mgr.focus_idx == rem_f, s_fwd_mgr.focus_idx == rem_f && pad_ok))
            {
              const std::string key = rec.key;
              const std::string ttl = rec.title;
              OpenConfirmMessageDialog(
                "Remove Forwarder Record?",
                fmt::format("Remove saved record for \"{}\" from SD?\nYour game, saves, and memory cards stay safe.", ttl),
                [key](bool yes) {
                  if (!yes) return;
                  Error err;
                  if (SwitchShortcuts::RemoveRecord(key, &err))
                  {
                    s_fwd_mgr.records = SwitchShortcuts::List();
                    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
                  }
                  else
                  {
                    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
                    ImGuiFullscreen::OpenInfoMessageDialog("Remove Failed", err.GetDescription());
                  }
                });
            }
            ImGui::Separator();
            ImGui::PopID();
          }
        }
      }
      ImGui::EndChild();
      ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
  }
}

} // namespace FullscreenUI
