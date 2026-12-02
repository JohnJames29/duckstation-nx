// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nx_card_storage.h"
#include "common/log.h"
#include "common/error.h"
#include <filesystem>
#include <stdexcept>
#include <fstream>
#include <iostream>

std::string switch_program_path;
LOGLEVEL Log::GetLogLevel() { return LOGLEVEL_NONE; }
void Log::Writef(const char*, const char*, LOGLEVEL, const char*, ...) {}
void Log::WriteFmtArgs(const char*, const char*, LOGLEVEL, fmt::string_view, fmt::format_args) {}
void Log::Write(const char*, const char*, LOGLEVEL, std::string_view) {}
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); } while(0)
int main(int argc,char** argv)
{
  CHECK(argc==2);
  const std::filesystem::path root=argv[1];
  const auto path=(root/"test.mcd").string(),backup=(root/"recovery").string();
  NXCardStorage::Image original,changed,read;
  MemoryCardImage::Format(&original);CHECK(MemoryCardImage::SaveToFile(original,path.c_str()));
  changed=original;Error error;
  std::vector<u8> payload(MemoryCardImage::BLOCK_SIZE);
  payload[0]='S';payload[1]='C';payload[2]=0x12;
  CHECK(MemoryCardImage::WriteFile(&changed,"TEST-SAVE",payload,&error));
  CHECK(NXCardStorage::Replace(path,original,changed,backup,&error));
  CHECK(NXCardStorage::Load(path,&read,&error) && read==changed);
  auto files=MemoryCardImage::EnumerateFiles(read,false);
  CHECK(files.size()==1 && files[0].filename=="TEST-SAVE" && files[0].icon_frames.size()==2);
  CHECK(MemoryCardImage::GetFreeBlockCount(read)==14);
  CHECK(MemoryCardImage::HasValidDirectory(changed));
  CHECK(!MemoryCardImage::WriteFile(&read, "TEST-SAVE", payload, &error) && read == changed);
  auto edit_frame = [](auto& card, unsigned block, unsigned offset, u8 value) {
    auto* frame = card.data() + block * MemoryCardImage::FRAME_SIZE;
    frame[127] ^= frame[offset] ^ value;
    frame[offset] = value;
  };
  auto malformed = changed;
  malformed[128 + 127] ^= 1;
  CHECK(!MemoryCardImage::HasValidDirectory(malformed));
  malformed = changed;
  edit_frame(malformed, 1, 8, 0);
  edit_frame(malformed, 1, 9, 0);
  CHECK(!MemoryCardImage::HasValidDirectory(malformed));
  malformed = changed;
  edit_frame(malformed, 2, 0, 0x53);
  CHECK(!MemoryCardImage::HasValidDirectory(malformed));
  malformed = original;
  // The broken-sector table and reserved frames are never game-save blocks.
  edit_frame(malformed, 16, 0, 0xA0);
  CHECK(MemoryCardImage::GetFreeBlockCount(malformed) == 15);
  payload.resize(MemoryCardImage::BLOCK_SIZE + 7, 0xC9);
  auto multi = original;
  CHECK(MemoryCardImage::WriteFile(&multi, "TWO-BLOCKS", payload, &error));
  CHECK(MemoryCardImage::HasValidDirectory(multi));
  auto multi_files = MemoryCardImage::EnumerateFiles(multi, false);
  CHECK(multi_files.size() == 1 && multi_files[0].num_blocks == 2);
  const auto exported = (root / "save.mcs").string();
  CHECK(MemoryCardImage::ExportSave(&multi, multi_files.front(), exported.c_str(), &error));
  auto imported = original;
  CHECK(MemoryCardImage::ImportSave(&imported, exported.c_str(), &error) && imported == multi);
  CHECK(!MemoryCardImage::ImportSave(&imported, exported.c_str(), &error) && imported == multi);
  auto unknown_icon = multi;
  unknown_icon[MemoryCardImage::BLOCK_SIZE + 2] = 0;
  auto unknown_files = MemoryCardImage::EnumerateFiles(unknown_icon, false);
  CHECK(unknown_files.size() == 1 && unknown_files.front().icon_frames.empty());
  CHECK(!MemoryCardImage::ImportSave(&unknown_icon, exported.c_str(), &error));
  CHECK(MemoryCardImage::DeleteFile(&imported, multi_files.front(), true));
  CHECK(MemoryCardImage::HasValidDirectory(imported) && MemoryCardImage::GetFreeBlockCount(imported) == 15);
  CHECK(!NXCardStorage::Replace(path,original,original,backup,&error));
  CHECK(NXCardStorage::Load(path,&read,&error) && read==changed);
  auto folder=NXCardStorage::BackupFolder(path,backup);
  auto first=std::filesystem::directory_iterator(folder)->path().string();
  CHECK(NXCardStorage::Load(first,&read,&error) && read==original);
  CHECK(NXCardStorage::LoadBackup(first, &read, &error));
  CHECK(NXCardStorage::Replace(path,changed,read,backup,&error));
  CHECK(NXCardStorage::Load(path,&read,&error) && read==original);
  auto invalid=original;invalid[0]=0;CHECK(!NXCardStorage::Replace(path,original,invalid,backup,&error));
  // A readable, well-formed replacement still fails the content-addressed recovery check.
  CHECK(MemoryCardImage::SaveToFile(multi, first.c_str()));
  CHECK(!NXCardStorage::LoadBackup(first, &read, &error));
  CHECK(!NXCardStorage::Replace(path,original,changed,backup,&error));
  CHECK(NXCardStorage::Load(path,&read,&error) && read==original);
  std::cout<<"PASS card save, multi-block import/export, duplicate names, icons, directory integrity, stale writes, backup and restore\n";
}
