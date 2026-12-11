#!/bin/bash
# Cross-build the game for aarch64 against an OLD glibc using Zig's bundled toolchain
# (pip install ziglang). Output has no libstdc++ dependency (libc++ is linked statically).
# Usage: tools/build_arm_zig.sh <arm64-sysroot>/usr <output-binary>
#   <sysroot>/usr only needs SDL2 headers + libSDL2-2.0.so.0 (see docs/ROADMAP.md for the recipe).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SYS=${1:?arm64 sysroot usr dir}; OUT=${2:?output path}
GLIBC=${FF_GLIBC:-2.31}
ZIG=${ZIG:-"python3 -m ziglang"}
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
mkdir -p "$W/inc/SDL2" "$W/lib"
cp "$SYS"/include/SDL2/*.h "$W/inc/SDL2/"; cp "$SYS"/include/aarch64-linux-gnu/SDL2/*.h "$W/inc/SDL2/"
cp -L "$SYS"/lib/aarch64-linux-gnu/libSDL2-2.0.so.0 "$W/lib/"
$ZIG c++ -target aarch64-linux-gnu.$GLIBC -std=c++17 -O2 -DNDEBUG -Wall -Wextra \
  -I"$ROOT/src" -I"$W/inc" -I"$W/inc/SDL2" "$ROOT"/src/sim/*.cpp "$ROOT"/src/audio/*.cpp "$ROOT"/src/game/*.cpp \
  -o "$OUT" -L"$W/lib" -l:libSDL2-2.0.so.0 -Wl,--allow-shlib-undefined
aarch64-linux-gnu-strip "$OUT"
