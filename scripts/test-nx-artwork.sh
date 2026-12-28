#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(mktemp -t nx-artwork-test.XXXXXX)"
trap 'rm -f "$OUT" "$OUT.exe"' EXIT

g++ -std=c++20 -O2 -Wall -Wextra -DNX_ARTWORK_CORE_ONLY \
  -I"$ROOT/src" \
  -I"$ROOT/dep/rapidjson/include" \
  "$ROOT/src/core/nx_artwork.cpp" \
  "$ROOT/tests/switch/artwork_tests.cpp" \
  -o "$OUT"
"$OUT"
