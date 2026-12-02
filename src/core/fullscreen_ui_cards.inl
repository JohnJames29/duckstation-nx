// SPDX-License-Identifier: GPL-3.0-or-later
namespace FullscreenUI {
namespace {
struct NXCardView {
  std::string path;
  NXCardStorage::Image original{};
  bool directory_valid = false;
  std::vector<MemoryCardImage::FileInfo> saves;
  std::vector<std::vector<std::unique_ptr<GPUTexture>>> icons;
};
std::shared_ptr<NXCardView> s_nx_card;
std::string NXBackupRoot() {return Path::Combine(EmuFolders::MemoryCards,"backups");}

void OpenNXCard(std::string path)
{
  if(System::IsValidOrInitializing() || path.empty())return;
  auto view=std::make_shared<NXCardView>();
  Error error;
  if(!NXCardStorage::Load(path,&view->original,&error)) {
    ImGuiFullscreen::OpenInfoMessageDialog("Memory card",error.GetDescription());return;
  }
  view->path=std::move(path);
  view->directory_valid = MemoryCardImage::HasValidDirectory(view->original);
  if (view->directory_valid)
    view->saves = MemoryCardImage::EnumerateFiles(view->original, false);
  else
    ImGuiFullscreen::OpenInfoMessageDialog("Memory card", "The directory is damaged. You can back it up or restore a verified copy.");
  for(const auto& save:view->saves) {
    auto& icons=view->icons.emplace_back();
    for(const auto& frame:save.icon_frames) {
      icons.emplace_back(g_gpu_device->CreateTexture(16,16,1,1,1,GPUTexture::Type::Texture,
        GPUTexture::Format::RGBA8,frame.pixels,16*sizeof(u32)));
    }
  }
  s_nx_card=std::move(view);
  QueueResetFocus();
}

void ChooseNXCard()
{
  OpenFileSelector("Select memory card",false,[](const std::string& path) {
    const std::string selected=path;CloseFileSelector();OpenNXCard(selected);
  },{"*.mcd","*.mcr"},EmuFolders::MemoryCards);
}

void CommitNXCard(const std::shared_ptr<NXCardView>& view,const NXCardStorage::Image& next)
{
  if(System::IsValidOrInitializing())return;
  Error error;
  if(!NXCardStorage::Replace(view->path,view->original,next,NXBackupRoot(),&error))
    ImGuiFullscreen::OpenInfoMessageDialog("Memory card",error.GetDescription());
  else { OpenNXCard(view->path);ShowToast("Memory card","Saved and verified."); }
}

void NXSaveOptions(std::shared_ptr<NXCardView> view,size_t index)
{
  const auto& save=view->saves[index];
  OpenChoiceDialog(save.title,false,{{"Copy to another card",false},{"Export save",false},{"Delete save",false}},
    [view,index](s32 i,const std::string&,bool) {
      CloseChoiceDialog();
      if(i<0 || System::IsValidOrInitializing())return;
      const auto& save=view->saves[index];
      if(i==0) {
        OpenFileSelector("Copy to memory card",false,[view,index](const std::string& path) {
          const std::string card=path;CloseFileSelector();
          if(card.empty() || System::IsValidOrInitializing())return;
          const auto& src=view->saves[index];
          auto before=std::make_unique<NXCardStorage::Image>();Error error;
          if(!NXCardStorage::Load(card,before.get(),&error)) {ImGuiFullscreen::OpenInfoMessageDialog("Copy save",error.GetDescription());return;}
          if (!MemoryCardImage::HasValidDirectory(*before)) {
            ImGuiFullscreen::OpenInfoMessageDialog("Copy save", "The destination card directory is damaged.");return;
          }
          auto next=std::make_unique<NXCardStorage::Image>(*before);
          std::vector<u8> bytes;
          if (!MemoryCardImage::ReadFile(view->original, src, &bytes, &error)) {
            ImGuiFullscreen::OpenInfoMessageDialog("Copy save", error.GetDescription());return;
          }
          bytes.resize(src.size);
          if(!MemoryCardImage::WriteFile(next.get(),src.filename,bytes,&error) ||
             !NXCardStorage::Replace(card,*before,*next,NXBackupRoot(),&error))
            ImGuiFullscreen::OpenInfoMessageDialog("Copy save",error.GetDescription());
          else ShowToast("Copy save","Save copied and verified.");
        },{"*.mcd","*.mcr"},EmuFolders::MemoryCards);
      } else if(i==1) {
        const auto dir=Path::Combine(EmuFolders::MemoryCards,"exports");
        const auto path=Path::Combine(dir,Path::SanitizeFileName(save.filename)+"-"+std::to_string(armGetSystemTick())+".mcs");
        Error error;
        if(!FileSystem::EnsureDirectoryExists(dir.c_str(),true,&error) || FileSystem::FileExists(path.c_str()) ||
           !MemoryCardImage::ExportSave(&view->original,save,path.c_str(),&error))
          ImGuiFullscreen::OpenInfoMessageDialog("Export save",error.GetDescription());
        else ImGuiFullscreen::OpenInfoMessageDialog("Save exported",path);
      } else if(i==2) {
        ImGuiFullscreen::OpenConfirmMessageDialog("Delete save",save.title+"\nA recovery copy will be stored before deletion.",
          [view,index](bool yes) {
            if(!yes || System::IsValidOrInitializing())return;
            auto next=std::make_unique<NXCardStorage::Image>(view->original);
            if(MemoryCardImage::DeleteFile(next.get(),view->saves[index],true)) CommitNXCard(view,*next);
          });
      }
    });
}
}
static void CloseNXCard() {s_nx_card.reset();}
static bool DrawNXCardManager()
{
  if(System::IsValidOrInitializing()) {CloseNXCard();return false;}
  if(!s_nx_card) {
    if(MenuButton("Memory card manager","View saves, copy or export entries, and restore card backups."))ChooseNXCard();
    return false;
  }
  const auto view=s_nx_card;
  const auto free=MemoryCardImage::GetFreeBlockCount(view->original);
  MenuHeading(fmt::format("{}    {} of 15 blocks used",Path::GetFileName(view->path),15-free).c_str());
  if(MenuButton("Back to save settings",nullptr))CloseNXCard();
  if(MenuButton("Choose another card",nullptr))ChooseNXCard();
  if(MenuButton("Create backup","Verify a recovery copy of this card.")) {
    Error error;
    if(!NXCardStorage::Backup(view->path,view->original,NXBackupRoot(),&error))
      ImGuiFullscreen::OpenInfoMessageDialog("Backup",error.GetDescription());
    else ShowToast("Backup","Recovery copy verified.");
  }
  if(MenuButton("Restore backup","Choose a previous image for this card.")) {
    const auto dir=NXCardStorage::BackupFolder(view->path,NXBackupRoot());
    FileSystem::FindResultsArray backups;
    FileSystem::FindFiles(dir.c_str(),"*.mcd",FILESYSTEM_FIND_FILES,&backups);
    if(backups.empty())ImGuiFullscreen::OpenInfoMessageDialog("Restore backup","No recovery copies are available for this card.");
    else {
      ImGuiFullscreen::ChoiceDialogOptions options;
      for(const auto& file:backups) { SmallString date;TimeToPrintableString(&date,file.ModificationTime);
        options.emplace_back(fmt::format("{}   {}",date,Path::GetFileTitle(file.FileName)),false); }
      OpenChoiceDialog("Restore backup",false,std::move(options),[view,backups=std::move(backups)](s32 i,const std::string&,bool) {
        CloseChoiceDialog();
        if(i<0 || static_cast<size_t>(i)>=backups.size())return;
        ImGuiFullscreen::OpenConfirmMessageDialog("Restore backup","Replace this card with the selected recovery copy? Its current contents will be backed up.",
          [view,path=backups[i].FileName](bool yes) {
            if(!yes || System::IsValidOrInitializing())return;
            auto next=std::make_unique<NXCardStorage::Image>();Error error;
            if(NXCardStorage::LoadBackup(path,next.get(),&error))CommitNXCard(view,*next);
            else ImGuiFullscreen::OpenInfoMessageDialog("Restore backup",error.GetDescription());
          });
      });
    }
  }
  if(MenuButton("Import save","Import a PlayStation .mcs save to this card.", view->directory_valid)) {
    OpenFileSelector("Import save",false,[view](const std::string& path) {
      const std::string selected=path;CloseFileSelector();
      if(selected.empty() || System::IsValidOrInitializing())return;
      auto next=std::make_unique<NXCardStorage::Image>(view->original);Error error;
      if(MemoryCardImage::ImportSave(next.get(),selected.c_str(),&error))CommitNXCard(view,*next);
      else ImGuiFullscreen::OpenInfoMessageDialog("Import save",error.GetDescription());
    },{"*.mcs"},EmuFolders::MemoryCards);
  }
  for(size_t i=0;i<view->saves.size();i++) {
    const auto& save=view->saves[i];const auto& frames=view->icons[i];
    GPUTexture* icon=frames.empty()?nullptr:frames[static_cast<size_t>(ImGui::GetTime()*4)%frames.size()].get();
    const auto title=fmt::format("{}##save{}",save.title,i);
    const auto info=fmt::format("{}   {} blocks",save.filename,save.num_blocks);
    const bool selected = icon ? MenuImageButton(title.c_str(),info.c_str(),icon,LayoutScale(48,48))
                               : MenuButton(title.c_str(),info.c_str());
    if(selected)NXSaveOptions(view,i);
  }
  return true;
}
}
