#!/bin/bash
# Build the aarch64 binary and assemble dist/factoryfrontier.zip (PortMaster layout).
# Usage: tools/package_portmaster.sh <arm64-sysroot>/usr    (see docs/ROADMAP.md for sysroot recipe)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SYSROOT=${1:?need arm64 sysroot usr dir}
cmake -S "$ROOT" -B "$ROOT/build-arm" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/aarch64.cmake" \
  -DFF_ARM64_SYSROOT="$SYSROOT" -DCMAKE_PREFIX_PATH="$SYSROOT" >/dev/null
cmake --build "$ROOT/build-arm" -j4 --target factoryfrontier
STAGE="$ROOT/dist/stage"; rm -rf "$STAGE" "$ROOT/dist/factoryfrontier.zip"; mkdir -p "$STAGE"
cp -a "$ROOT/portmaster/factoryfrontier/." "$STAGE/"
aarch64-linux-gnu-strip -o "$STAGE/factoryfrontier/factoryfrontier.aarch64" "$ROOT/build-arm/factoryfrontier"
# Bundle the C++ runtime the binary was built against (device firmware may have an older libstdc++).
mkdir -p "$STAGE/factoryfrontier/libs.aarch64"
L="$SYSROOT/lib/aarch64-linux-gnu"
cp -L $(ls "$L"/libstdc++.so.6.0.* | grep -v '\.py$' | sort -V | tail -1) "$STAGE/factoryfrontier/libs.aarch64/libstdc++.so.6"
cp -L "$L/libgcc_s.so.1" "$STAGE/factoryfrontier/libs.aarch64/libgcc_s.so.1"
# Screenshot (host build under Xvfb), 640x480 as required by PortMaster.
if [ -f "$ROOT/portmaster/screenshot.png" ]; then cp "$ROOT/portmaster/screenshot.png" "$STAGE/screenshot.png"; fi
[ -f "$STAGE/screenshot.png" ] && cp "$STAGE/screenshot.png" "$STAGE/factoryfrontier/screenshot.png"
chmod +x "$STAGE/Factory Frontier.sh" "$STAGE/factoryfrontier/factoryfrontier.aarch64"
(cd "$STAGE" && zip -qr "$ROOT/dist/factoryfrontier.zip" .)
unzip -l "$ROOT/dist/factoryfrontier.zip"
