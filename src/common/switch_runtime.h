// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

// libnx's _start belongs to .text and receives the load-base relocation.
// __start__ is an absolute linker constant (zero), NOT a runtime address.
extern "C" unsigned char _start[];

namespace SwitchRuntime {
inline uintptr_t GetImageBase()
{
  return reinterpret_cast<uintptr_t>(_start);
}
}
