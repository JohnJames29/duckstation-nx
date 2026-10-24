// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <string_view>
class Error;
namespace SwitchShortcuts {
inline constexpr const char* InstallationPath="sdmc:/switch/duckstation/duckstation.nro";
bool Create(const std::string& path,const std::string& serial,const std::string& title,
            const std::string& cover,Error* error);
bool Resolve(std::string_view key,std::string* path,Error* error);
}
