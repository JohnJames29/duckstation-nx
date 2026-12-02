// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "memory_card_image.h"

namespace NXCardStorage {
using Image = MemoryCardImage::DataArray;
bool Load(const std::string& path, Image* image, Error* error);
std::string BackupFolder(const std::string& card, const std::string& backup_root);
bool Backup(const std::string& card, const Image& image, const std::string& backup_root, Error* error);
bool LoadBackup(const std::string& path, Image* image, Error* error);
bool Replace(const std::string& card, const Image& expected, const Image& next, const std::string& backup_root, Error* error);
}
