#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(mktemp -t nx-audio-test.XXXXXX)"
trap 'rm -f "$OUT" "$OUT.exe"' EXIT

g++ -std=c++20 -O2 -Wall -Wextra -I"$ROOT/src" \
  "$ROOT/src/util/switch_ui_audio.cpp" \
  "$ROOT/tests/switch/ui_audio_tests.cpp" \
  -o "$OUT"
"$OUT"
