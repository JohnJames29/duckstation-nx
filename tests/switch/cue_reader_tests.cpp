// SPDX-License-Identifier: GPL-3.0-or-later
#include "util/cd_image.h"
#include "util/iso_reader.h"
#include "common/error.h"
#include "common/log.h"
#include <iostream>

// The test exercises file parsing/reading, not the application log sink.
void Log::Writef(const char*, const char*, LOGLEVEL, const char*, ...) {}
void Log::WriteFmtArgs(const char*, const char*, LOGLEVEL, fmt::string_view, fmt::format_args) {}
LOGLEVEL Log::GetLogLevel() { return LOGLEVEL_ERROR; }

int main(int argc, char** argv)
{
  if (argc != 2) return 2;
  Error error;
  auto image = CDImage::OpenCueSheetImage(argv[1], &error);
  if (!image) { std::cerr << error.GetDescription() << '\n'; return 1; }
  std::cout << "tracks=" << image->GetTrackCount() << " size=" << image->GetSizeOnDisk() << '\n';
  IsoReader iso;
  std::vector<u8> config;
  if (!iso.Open(image.get(), 1, &error) || !iso.ReadFile("SYSTEM.CNF", &config, &error))
  { std::cerr << error.GetDescription() << '\n'; return 1; }
  std::cout << "SYSTEM.CNF=" << std::string(config.begin(), config.end()) << '\n';
  std::array<u8, CDImage::RAW_SECTOR_SIZE> sector;
  for (u32 track = 1; track <= image->GetTrackCount(); track++)
  {
    if (!image->Seek(image->GetTrackStartPosition(static_cast<u8>(track))) || !image->ReadRawSector(sector.data(), nullptr))
    { std::cerr << "read failed track=" << track << '\n'; return 1; }
  }
  std::cout << "PASS production CUE parser, all track opens, ISO identification and first sector of every track\n";
}
