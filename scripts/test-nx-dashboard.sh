#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
out="$(dirname "$repo")/build-tests/nx-dashboard"
gui="$repo/dep/imgui"
mkdir -p "$out/include"
# Host tests use the bundled stb font builder. Switch builds use FreeType.
cp -u "$gui"/include/*.h "$out/include/"
sed '/^#define IMGUI_ENABLE_FREETYPE[[:space:]]*$/d' "$gui/include/imconfig.h" > "$out/include/imconfig.h"
g++ -std=c++20 -O1 -I"$out/include" -I"$gui/src" -I"$repo/src" \
  "$repo/tests/switch/dashboard_navigation_tests.cpp" "$gui/src/"{imgui,imgui_draw,imgui_widgets,imgui_tables}.cpp \
  -o "$out/navigation"
"$out/navigation"
