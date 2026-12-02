#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
out="$(dirname "$repo")/build-tests/nx-cards"
mkdir -p "$out"
g++ -std=c++20 -O1 -DFMT_HEADER_ONLY -D__SWITCH__ -D_POSIX_C_SOURCE=200809L \
  -include stdlib.h -include strings.h -include unistd.h -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -I"$repo/src" -I"$repo/dep/fmt/include" -I"$repo/dep/fast_float/include" \
  "$repo/tests/switch/card_storage_tests.cpp" "$repo/src/core/nx_card_storage.cpp" "$repo/src/core/memory_card_image.cpp" \
  "$repo/src/util/shiftjis.cpp" "$repo/src/common/"{assert,byte_stream,md5_digest,error,file_system,small_string,string_util}.cpp \
  -o "$out/test"
"$out/test" "$(mktemp -d "$out/run-XXXXXX")"
