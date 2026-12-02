#!/usr/bin/env bash
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$(dirname "$REPO")"
OUT="$ROOT/build-tests/offline-achievements"
mkdir -p "$OUT/obj"
RC="$REPO/dep/rcheevos"
OBJECTS=()
for source in "$RC"/src/rapi/*.c "$RC"/src/rcheevos/*.c "$RC"/src/rhash/*.c "$RC"/src/rurl/*.c "$RC"/src/rc_client.c "$RC"/src/rc_compat.c "$RC"/src/rc_util.c; do
  object="$OUT/obj/$(basename "$source").o"
  if [ ! -f "$object" ] || [ "$source" -nt "$object" ]; then
    gcc -O2 -DRC_DISABLE_LUA=1 -DRCHEEVOS_URL_SSL=1 -ffunction-sections -fdata-sections -I"$RC/include" -c "$source" -o "$object"
  fi
  OBJECTS+=("$object")
done
g++ -std=c++20 -O1 -D_GLIBCXX_ASSERTIONS -DFMT_HEADER_ONLY -D__SWITCH__ \
  -D_POSIX_C_SOURCE=200809L -include stdlib.h -include strings.h -include unistd.h \
  -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -I"$REPO/src" -I"$RC/include" -I"$REPO/dep/fmt/include" -I"$REPO/dep/fast_float/include" -I"$REPO/dep/rapidjson/include" \
  -I"$REPO/dep/simpleini/include" "$REPO/dep/simpleini/src/ConvertUTF.c" \
  "$REPO/src/core/nx_trophies.cpp" "$REPO/src/util/ini_settings_interface.cpp" \
  "$REPO/tests/switch/offline_achievements_tests.cpp" "$REPO/src/core/offline_achievements.cpp" \
  "$REPO/src/common/byte_stream.cpp" "$REPO/src/common/file_system.cpp" \
  "$REPO/src/common/error.cpp" "$REPO/src/common/string_util.cpp" \
  "$REPO/src/common/small_string.cpp" "$REPO/src/common/assert.cpp" \
  "${OBJECTS[@]}" -o "$OUT/offline-tests"
RUN="$(mktemp -d "$OUT/run-XXXXXX")"
"$OUT/offline-tests" "$RUN"
CRYPTO_LIB=(-lcrypto)
if [[ -f /usr/bin/msys-crypto-3.dll ]]; then CRYPTO_LIB=(/usr/bin/msys-crypto-3.dll); fi
g++ -std=c++20 -O2 -flto -D_GLIBCXX_ASSERTIONS -DFMT_HEADER_ONLY -D__SWITCH__ \
  -D_POSIX_C_SOURCE=200809L -include stdlib.h -include strings.h -include unistd.h \
  -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -I"$REPO/src" -I"$RC/include" -I"$REPO/dep/fmt/include" -I"$REPO/dep/fast_float/include" -I"$REPO/dep/rapidjson/include" \
  "$REPO/tests/switch/offline_download_tests.cpp" \
  "$REPO/src/core/achievements_offline_download.cpp" "$REPO/src/core/offline_achievements.cpp" "$REPO/src/core/achievement_support.cpp" \
  "$REPO/src/core/nx_compatibility_trace.cpp" "$REPO/src/core/nx_compatibility.cpp" "$REPO/src/core/game_list.cpp" "$REPO/src/util/http_downloader.cpp" \
  "$REPO/src/util/cd_image.cpp" "$REPO/src/util/cd_image_cue.cpp" \
  "$REPO/src/util/cue_parser.cpp" "$REPO/src/util/cd_subchannel_replacement.cpp" \
  "$REPO/src/util/iso_reader.cpp" "$REPO/src/common/byte_stream.cpp" \
  "$REPO/src/common/file_system.cpp" "$REPO/src/common/progress_callback.cpp" \
  "$REPO/src/common/error.cpp" "$REPO/src/common/string_util.cpp" \
  "$REPO/src/common/small_string.cpp" "$REPO/src/common/assert.cpp" \
  "${OBJECTS[@]}" "${CRYPTO_LIB[@]}" -o "$OUT/download-tests"
RUN="$(mktemp -d "$OUT/download-XXXXXX")"
"$OUT/download-tests" "${1:-$ROOT/build-tests/cue-fixture/Library fixture.cue}" "$RUN"
