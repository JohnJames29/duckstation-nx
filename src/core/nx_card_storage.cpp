// SPDX-License-Identifier: GPL-3.0-or-later
#include "nx_card_storage.h"
#include "common/error.h"
#include "common/file_system.h"
#include "common/md5_digest.h"
#include "common/path.h"
#include "common/string_util.h"
#include <memory>
#include <mutex>

namespace NXCardStorage {
namespace {
std::mutex write_mutex;
std::string Fingerprint(const void* data,u32 size)
{
  MD5Digest md5;md5.Update(data,size);
  u8 bytes[16];md5.Final(bytes);
  return StringUtil::EncodeHex(bytes,sizeof(bytes));
}
}
bool Load(const std::string& path,Image* image,Error* error)
{
  if(MemoryCardImage::LoadFromFile(image,path.c_str()) && MemoryCardImage::IsValid(*image))return true;
  Error::SetStringView(error,"Select a readable 128 KiB PlayStation memory card.");
  return false;
}
std::string BackupFolder(const std::string& card,const std::string& root)
{
  return Path::Combine(root,Path::SanitizeFileName(Path::GetFileName(card))+"-"+Fingerprint(card.data(),static_cast<u32>(card.size())));
}
bool Backup(const std::string& card,const Image& image,const std::string& root,Error* error)
{
  const auto folder=BackupFolder(card,root);
  if(!FileSystem::EnsureDirectoryExists(folder.c_str(),true,error))return false;
  const auto target=Path::Combine(folder,Fingerprint(image.data(),image.size())+".mcd");
  if(!FileSystem::FileExists(target.c_str()) && !MemoryCardImage::SaveToFile(image,target.c_str())) {
    Error::SetStringView(error,"The recovery copy could not be saved.");return false;
  }
  auto check=std::make_unique<Image>();
  if(!Load(target,check.get(),error) || *check!=image) {
    Error::SetStringView(error,"Recovery copy verification failed.");return false;
  }
  return true;
}
bool Replace(const std::string& card,const Image& expected,const Image& next,const std::string& root,Error* error)
{
  std::lock_guard lock(write_mutex);
  auto current=std::make_unique<Image>();
  if(!Load(card,current.get(),error))return false;
  if(*current!=expected) {Error::SetStringView(error,"The card changed since it was opened. Reopen it before applying changes.");return false;}
  if (!MemoryCardImage::HasValidDirectory(next))
  {
    Error::SetStringView(error, "The replacement has an invalid card directory.");
    return false;
  }
  if(next==expected)return true;
  if(!Backup(card,expected,root,error))return false;
  if(!MemoryCardImage::SaveToFile(next,card.c_str())) {
    Error::SetStringView(error,"Card write failed. A verified recovery copy is available.");return false;
  }
  if(!Load(card,current.get(),error) || *current!=next) {Error::SetStringView(error,"Card verification failed. A recovery copy is available.");return false;}
  return true;
}
bool LoadBackup(const std::string& path, Image* image, Error* error)
{
  if (!Load(path, image, error))
    return false;
  if (Path::GetFileTitle(path) == Fingerprint(image->data(), image->size()) && MemoryCardImage::HasValidDirectory(*image))
    return true;
  Error::SetStringView(error, "This recovery copy failed its integrity check.");
  return false;
}
}
