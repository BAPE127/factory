#!/bin/bash
# Build the aarch64 binary (old-glibc, via Zig) and assemble dist/factoryfrontier.zip (PortMaster layout).
# Usage: tools/package_portmaster.sh <arm64-sysroot>/usr     (env ZIG="python3 -m ziglang" if needed)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SYSROOT=${1:?need arm64 sysroot usr dir}
STAGE="$ROOT/dist/stage"; rm -rf "$STAGE" "$ROOT/dist/factoryfrontier.zip"; mkdir -p "$STAGE"
cp -a "$ROOT/portmaster/factoryfrontier/." "$STAGE/"
"$ROOT/tools/build_arm_zig.sh" "$SYSROOT" "$STAGE/factoryfrontier/factoryfrontier.aarch64"
cp "$ROOT/portmaster/screenshot.png" "$STAGE/screenshot.png"
cp "$ROOT/portmaster/screenshot.png" "$STAGE/factoryfrontier/screenshot.png"
mkdir -p "$STAGE/factoryfrontier/libs.aarch64"; touch "$STAGE/factoryfrontier/libs.aarch64/.keep"
chmod +x "$STAGE/Factory Frontier.sh" "$STAGE/factoryfrontier/factoryfrontier.aarch64"
(cd "$STAGE" && zip -qr "$ROOT/dist/factoryfrontier.zip" .)
unzip -l "$ROOT/dist/factoryfrontier.zip"
