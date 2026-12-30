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

struct ArtworkModalState
{
  bool open = false;
  int open_frame = 0;
  int focus_idx = 0; // 0..5 left action buttons
  int right_idx = -1; // >=0 when navigating right SteamGridDB pane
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
};
ArtworkModalState s_art_modal;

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
  if (query.empty())
    return;
  s_art_modal.sgdb_busy = true;
  s_art_modal.sgdb_status = fmt::format("Searching SteamGridDB for \"{}\"...", query);
  s_art_modal.games.clear();
  s_art_modal.items.clear();
  s_art_modal.right_idx = -1;
  GetArtworkClient().SearchGames(query, [](bool ok, std::vector<NXArtwork::SearchGame> games, std::string err) {
    s_art_modal.sgdb_busy = false;
    if (!ok)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Invalid);
      s_art_modal.sgdb_status = err.empty() ? "SteamGridDB search failed." : err;
      return;
    }
    if (games.empty())
    {
      s_art_modal.sgdb_status = "No matching games found on SteamGridDB.";
      return;
    }
    s_art_modal.games = std::move(games);
    s_art_modal.sgdb_status = fmt::format("Found {} match(es). Press Right to pick.", s_art_modal.games.size());
    SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Confirm);
  });
}

void FetchArtworkSGDBMedia(u32 game_id, bool heroes)
{
  s_art_modal.sgdb_busy = true;
  s_art_modal.sgdb_status = heroes ? "Fetching hero banners..." : "Fetching covers...";
  s_art_modal.items.clear();
  s_art_modal.right_idx = -1;
  auto cb = [](bool ok, std::vector<NXArtwork::MediaItem> items, std::string err) {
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
    s_art_modal.sgdb_status = s_art_modal.items.empty()
                                ? "No artwork found for this entry."
                                : fmt::format("Loaded {} artwork option(s).", s_art_modal.items.size());
    for (const auto& it : s_art_modal.items)
    {
      const std::string tp = MakeSGDBCachePath(it.id, it.thumb);
      if (FileSystem::FileExists(tp.c_str()))
      {
        s_art_modal.thumb_paths[it.id] = tp;
        continue;
      }
      const u32 id = it.id;
      GetArtworkClient().DownloadToFile(it.thumb, tp, [id](bool dok, std::string local, std::string) {
        if (dok)
          s_art_modal.thumb_paths[id] = std::move(local);
      });
    }
  };
  if (heroes)
    GetArtworkClient().FetchHeroes(game_id, std::move(cb));
  else
    GetArtworkClient().FetchGrids(game_id, std::move(cb));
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
      const float pan_step = 1.15f * dt;
      if (ImGui::IsKeyDown(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyDown(ImGuiKey_GamepadLStickLeft) || ImGui::IsKeyDown(ImGuiKey_LeftArrow))
      { s_adjust_img.params.pan_x -= pan_step; changed = true; }
      if (ImGui::IsKeyDown(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyDown(ImGuiKey_GamepadLStickRight) || ImGui::IsKeyDown(ImGuiKey_RightArrow))
      { s_adjust_img.params.pan_x += pan_step; changed = true; }
      if (ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyDown(ImGuiKey_GamepadLStickUp) || ImGui::IsKeyDown(ImGuiKey_UpArrow))
      { s_adjust_img.params.pan_y -= pan_step; changed = true; }
      if (ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyDown(ImGuiKey_GamepadLStickDown) || ImGui::IsKeyDown(ImGuiKey_DownArrow))
      { s_adjust_img.params.pan_y += pan_step; changed = true; }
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
      const ImVec2 bsz(LayoutScale(390.0f), LayoutScale(42.0f));
      if (DrawModalBtn(dl, s_adjust_img.params.fill_mode ? ICON_FA_CHECK "  Mode: Fill (X to toggle)"
                                                         : ICON_FA_IMAGE "  Mode: Fit (X to toggle)",
                       bsz, false, false))
      {
        s_adjust_img.params.fill_mode = !s_adjust_img.params.fill_mode;
        s_adjust_img.preview_dirty = true;
        SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::ToggleOn);
      }
      ImGui::Spacing();
      ImGui::TextColored(UIPrimaryTextColor, "Zoom: %.2fx   |   Pan: %.2f, %.2f",
                         s_adjust_img.params.zoom, s_adjust_img.params.pan_x, s_adjust_img.params.pan_y);
      const ImVec2 half_sz(LayoutScale(188.0f), LayoutScale(40.0f));
      if (DrawModalBtn(dl, ICON_FA_SEARCH_PLUS "  Zoom In (R)", half_sz, false, false))
      {
        s_adjust_img.params.zoom = std::min(3.0f, s_adjust_img.params.zoom + 0.15f);
        s_adjust_img.preview_dirty = true;
      }
      ImGui::SameLine(0, LayoutScale(14.0f));
      if (DrawModalBtn(dl, "-  Zoom Out (L)", half_sz, false, false))
      {
        s_adjust_img.params.zoom = std::max(1.0f, s_adjust_img.params.zoom - 0.15f);
        s_adjust_img.preview_dirty = true;
      }
      ImGui::Spacing();
      if (DrawModalBtn(dl, ICON_FA_UNDO "  Reset Crop (Y)", bsz, false, false))
      {
        s_adjust_img.params = {true, 1.0f, 0.0f, 0.0f, 0xFF101624u};
        s_adjust_img.preview_dirty = true;
      }
      ImGui::Spacing();
      ImGui::Spacing();
      if (DrawModalBtn(dl, s_adjust_img.forwarder_icon ? ICON_FA_SAVE "  Save 256x256 HOME Icon (A)"
                                                       : ICON_FA_SAVE "  Save 512x512 Cover (A)",
                       bsz, true, pad_ok, true))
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
      if (DrawModalBtn(dl, ICON_FA_TIMES "  Cancel (B)", bsz, false, false))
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
        {NXUIAssets::PromptIcon::DPad, "Pan"},
        {NXUIAssets::PromptIcon::L, "Out"},
        {NXUIAssets::PromptIcon::R, "In"},
        {NXUIAssets::PromptIcon::X, "Fit/Fill"},
        {NXUIAssets::PromptIcon::Y, "Reset"},
        {NXUIAssets::PromptIcon::A, "Save"},
        {NXUIAssets::PromptIcon::B, "Cancel"},
      }};
      NXUIAssets::DrawPromptBar(adj_prompts, pos.x + sz.x - LayoutScale(24.0f), fy, 14.5f, 22.0f, false, pfg, pfg);
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    return;
  }

  // 2) Artwork Manager Modal
  if (s_art_modal.open)
  {
    const bool can_pad = !child_open && ImGui::GetFrameCount() > s_art_modal.open_frame;
    if (can_pad && WantsToCloseMenu())
    {
      CloseNXArtworkModal();
      return;
    }

    const int n_right = !s_art_modal.items.empty() ? static_cast<int>(s_art_modal.items.size())
                                                   : static_cast<int>(s_art_modal.games.size());
    const bool pad_up = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    const bool pad_down = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow));
    const bool pad_left = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
    const bool pad_right = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) || ImGui::IsKeyPressed(ImGuiKey_RightArrow));
    const bool pad_ok = can_pad && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false));

    if (pad_up)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      if (s_art_modal.right_idx >= 0) s_art_modal.right_idx = std::max(0, s_art_modal.right_idx - 1);
      else s_art_modal.focus_idx = std::max(0, s_art_modal.focus_idx - 1);
    }
    else if (pad_down)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      if (s_art_modal.right_idx >= 0) s_art_modal.right_idx = std::min(std::max(0, n_right - 1), s_art_modal.right_idx + 1);
      else s_art_modal.focus_idx = std::min(6, s_art_modal.focus_idx + 1);
    }
    else if (pad_right && s_art_modal.right_idx < 0 && n_right > 0)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      s_art_modal.right_idx = 0;
    }
    else if (pad_left && s_art_modal.right_idx >= 0)
    {
      SwitchUIAudio::PlaySfx(SwitchUIAudio::Sfx::Move);
      s_art_modal.right_idx = -1;
    }

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), display, IM_COL32(5, 8, 16, 198));
    const ImVec2 sz(LayoutScale(940.0f), LayoutScale(580.0f));
    const ImVec2 pos(std::floor((display.x - sz.x) * 0.5f), std::floor((display.y - sz.y) * 0.5f));
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(sz, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, LayoutScale(14.0f));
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
      ImGui::TextColored(UIPrimaryTextColor, ICON_FA_IMAGE "  Manage Artwork - %s", s_art_modal.clean_title.c_str());
      ImGui::PopFont();
      ImGui::TextColored(UIDisabledColor, "%s  |  %s",
                         s_art_modal.serial.empty() ? "No Serial" : s_art_modal.serial.c_str(),
                         s_art_modal.sgdb_status.c_str());
      ImGui::Spacing();

      const ImVec2 lp = ImGui::GetCursorScreenPos();
      const float cov_sz = LayoutScale(210.0f);
      dl->AddRectFilled(lp, ImVec2(lp.x + cov_sz, lp.y + cov_sz), IM_COL32(16, 22, 36, 255), LayoutScale(10.0f));
      if (GPUTexture* cur_tex = !s_art_modal.current_cover.empty()
                                  ? GetCachedTextureAsync(s_art_modal.current_cover.c_str())
                                  : nullptr)
        dl->AddImageRounded(cur_tex, lp, ImVec2(lp.x + cov_sz, lp.y + cov_sz), ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32(255, 255, 255, 255), LayoutScale(10.0f));
      dl->AddRect(lp, ImVec2(lp.x + cov_sz, lp.y + cov_sz), ImGui::GetColorU32(UIPrimaryLineColor), LayoutScale(10.0f));

      ImGui::SetCursorScreenPos(ImVec2(lp.x, lp.y + cov_sz + LayoutScale(14.0f)));
      ImGui::BeginGroup();
      const ImVec2 absz(cov_sz, LayoutScale(34.0f));
      const bool left_active = (s_art_modal.right_idx < 0);
      auto abtn = [&](int idx, const char* label) -> bool {
        const bool f = left_active && s_art_modal.focus_idx == idx;
        const bool hit = DrawModalBtn(dl, label, absz, f, f && pad_ok);
        if (hit) { s_art_modal.right_idx = -1; s_art_modal.focus_idx = idx; }
        return hit;
      };
      if (abtn(0, ICON_FA_UPLOAD "  Import Local..."))
      {
        ImGuiFullscreen::FileSelectorFilters filters = {".png", ".jpg", ".jpeg", ".webp"};
        OpenFileSelector(ICON_FA_IMAGE "  Choose Image", false, [](const std::string& p) {
          CloseFileSelector();
          if (p.empty()) return;
          const std::string dest = MakeCoverSavePath(s_art_modal.path, s_art_modal.serial, s_art_modal.raw_title);
          OpenNXAdjustImageModal(p, false, s_art_modal.clean_title, dest, [](const std::string& saved) {
            s_art_modal.current_cover = saved;
          });
        }, filters);
      }
      if (abtn(1, ICON_FA_COMPACT_DISC "  Import Disc Art..."))
      {
        ImGuiFullscreen::FileSelectorFilters filters = {".png", ".jpg", ".jpeg", ".webp"};
        OpenFileSelector(ICON_FA_COMPACT_DISC "  Choose Disc Art", false, [](const std::string& p) {
          CloseFileSelector();
          if (p.empty()) return;
          const std::string dest = MakeDiscArtSavePath(s_art_modal.raw_title);
          OpenNXAdjustImageModal(p, false, s_art_modal.clean_title, dest, [](const std::string&) {
            ResetDashboardMedia();
          }, true);
        }, filters);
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
      if (abtn(6, ICON_FA_TIMES "  Close (B)"))
      {
        CloseNXArtworkModal();
        ImGui::EndGroup();
        ImGui::End();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        return;
      }
      ImGui::EndGroup();

      // Right column with transparent background (matches modal cleanly)
      ImGui::SetCursorScreenPos(ImVec2(lp.x + cov_sz + LayoutScale(24.0f), lp.y));
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
      if (ImGui::BeginChild("nx-sgdb-results", ImVec2(sz.x - cov_sz - LayoutScale(72.0f), sz.y - LayoutScale(125.0f)),
                            false, ImGuiWindowFlags_NoNav | (child_open ? (ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollWithMouse) : 0)))
      {
        if (s_art_modal.games.empty() && s_art_modal.items.empty())
        {
          ImGui::TextColored(UIPrimaryTextColor, "Local Artwork & SteamGridDB");
          ImGui::Spacing();
          ImGui::TextColored(UIDisabledColor,
                             "- Use \"Import Local...\" to pick any PNG, JPG, or WebP from SD.\n"
                             "- Use \"Adjust Current\" to crop (Fill/Fit), zoom, and pan.\n"
                             "- Use \"SteamGridDB...\" with your own API key to browse covers.\n\n"
                             "Existing custom artwork is never overwritten automatically.");
        }
        else if (!s_art_modal.items.empty())
        {
          if (ImGui::Button(ICON_FA_UNDO "  Back to Game Matches", ImVec2(LayoutScale(220.0f), LayoutScale(34.0f))))
          {
            s_art_modal.items.clear();
            s_art_modal.right_idx = -1;
          }
          ImGui::Spacing();
          int col = 0;
          for (int idx = 0; idx < static_cast<int>(s_art_modal.items.size()); idx++)
          {
            const auto& item = s_art_modal.items[idx];
            if (col > 0 && col < 3) ImGui::SameLine(0, LayoutScale(12.0f));
            if (col == 3) col = 0;
            ImGui::PushID(static_cast<int>(item.id));
            const ImVec2 ip = ImGui::GetCursorScreenPos();
            const ImVec2 isz(LayoutScale(195.0f), LayoutScale(135.0f));
            const bool f = (s_art_modal.right_idx == idx);
            const bool hit = ImGui::Button("##art", isz) || (f && pad_ok);
            ImDrawList* rdl = ImGui::GetWindowDrawList();
            rdl->AddRectFilled(ip, ip + isz, IM_COL32(20, 28, 46, 255), LayoutScale(8.0f));
            if (auto tit = s_art_modal.thumb_paths.find(item.id); tit != s_art_modal.thumb_paths.end())
            {
              if (GPUTexture* t = GetCachedTextureAsync(tit->second.c_str()))
                rdl->AddImageRounded(t, ip, ip + isz, ImVec2(0, 0), ImVec2(1, 1),
                                     IM_COL32(255, 255, 255, 255), LayoutScale(8.0f));
            }
            if (f || ImGui::IsItemHovered())
              rdl->AddRect(ip, ip + isz, ImGui::GetColorU32(UITextHighlightColor), LayoutScale(8.0f), 0, LayoutScale(2.6f));
            const std::string tag = fmt::format("{}x{}", item.width, item.height);
            rdl->AddRectFilled(ImVec2(ip.x + 6, ip.y + isz.y - LayoutScale(24.0f)),
                               ImVec2(ip.x + LayoutScale(86.0f), ip.y + isz.y - 6), IM_COL32(0, 0, 0, 185), LayoutScale(4.0f));
            rdl->AddText(g_medium_font, LayoutScale(12.5f),
                         ImVec2(ip.x + 12, ip.y + isz.y - LayoutScale(21.0f)), IM_COL32(255, 255, 255, 255), tag.c_str());
            if (hit)
            {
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
            col++;
          }
        }
        else
        {
          ImGui::TextColored(UIPrimaryTextColor, "SteamGridDB Matches");
          ImGui::Spacing();
          for (int idx = 0; idx < static_cast<int>(s_art_modal.games.size()); idx++)
          {
            const auto& g = s_art_modal.games[idx];
            ImGui::PushID(static_cast<int>(g.id));
            const float rw = ImGui::GetContentRegionAvail().x;
            const bool f = (s_art_modal.right_idx == idx);
            if (DrawModalBtn(dl, fmt::format("{}##g", g.name).c_str(),
                             ImVec2(rw - LayoutScale(120.0f), LayoutScale(40.0f)), f, f && pad_ok))
              FetchArtworkSGDBMedia(g.id, false);
            ImGui::SameLine(0, LayoutScale(8.0f));
            if (ImGui::Button("Heroes", ImVec2(LayoutScale(106.0f), LayoutScale(40.0f))))
              FetchArtworkSGDBMedia(g.id, true);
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
        ImGuiFullscreen::FileSelectorFilters filters = {".png", ".jpg", ".jpeg", ".webp"};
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
