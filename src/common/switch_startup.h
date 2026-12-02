// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

// Available before C++ constructors. Uses libnx filesystem calls and fixed
// buffers; never changes settings, saves, games, or prior diagnostic files.
namespace SwitchStartup {
void Begin();
void End();
void Stage(const char* stage);
void Detail(const char* format, ...) __attribute__((format(printf,1,2)));
void InstallLogSink();
void FirstFrame();
void ReportClockRates();
bool HasPresentedFirstFrame();
const char* LogPath();
void SetFrontendTest(bool enabled);
bool IsFrontendTest();
void RecordFault(uint32_t reason, uint64_t pc, uint64_t lr, uint64_t sp,
                 uint64_t fp, uint64_t far, uint32_t esr);
}
