#!/bin/bash
# Static checks of dist/factoryfrontier.zip. Cannot prove the game runs on a device; it catches packaging mistakes.
set -u
ZIP=${1:-$(dirname "$0")/../dist/factoryfrontier.zip}
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
fail=0; ok() { echo "ok:   $1"; }; bad() { echo "FAIL: $1"; fail=1; }
unzip -tq "$ZIP" >/dev/null && ok "zip integrity" || bad "zip integrity"
unzip -q "$ZIP" -d "$D"
for f in "Factory Frontier.sh" gameinfo.xml screenshot.png port.json README.md factoryfrontier/factoryfrontier.aarch64 factoryfrontier/libs.aarch64; do
  [ -e "$D/$f" ] && ok "has $f" || bad "missing $f"; done
python3 -I -c "import json,sys; j=json.load(open(sys.argv[1])); assert j['attr']['arch']==['aarch64']; assert all(i for i in j['items'])" "$D/port.json" && ok "port.json parses, arch aarch64" || bad "port.json"
for i in $(python3 -I -c "import json,sys; print('\n'.join(json.load(open(sys.argv[1]))['items']))" "$D/port.json" | tr ' ' '#'); do
  n=${i//#/ }; [ -e "$D/$n" ] || [ -e "$D/factoryfrontier/../$n" ] && ok "port.json item exists: $n" || bad "port.json item missing: $n"; done
bash -n "$D/Factory Frontier.sh" && ok "launcher syntax" || bad "launcher syntax"
[ -x "$D/Factory Frontier.sh" ] && ok "launcher executable" || bad "launcher not executable"
B="$D/factoryfrontier/factoryfrontier.aarch64"
file "$B" | grep -q "ARM aarch64" && ok "binary is aarch64 ELF" || bad "binary arch"
file "$B" | grep -q ", stripped" && ok "binary stripped" || bad "binary not stripped"
mx=$(readelf -V "$B" | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -1); [ "$(printf '%s\n' GLIBC_2.27 "$mx" | sort -V | tail -1)" = GLIBC_2.27 ] && ok "max glibc symbol $mx (<= 2.27)" || bad "needs $mx"
echo "needed libs: $(readelf -d "$B" | grep NEEDED | sed 's/.*\[\(.*\)\]/\1/' | tr '\n' ' ')"
grep -q 'FF_SAVE_DIR' "$D/Factory Frontier.sh" && ok "launcher sets FF_SAVE_DIR" || bad "FF_SAVE_DIR"
grep -qE '^\$GPTOKEYB|^[^#]*\$GPTOKEYB' "$D/Factory Frontier.sh" && bad "launcher still starts gptokeyb" || ok "launcher does not start gptokeyb"
grep -q -- '--demo' "$D/Factory Frontier.sh" && bad "launcher passes --demo" || ok "launcher starts the real game"
echo "size: $(stat -c %s "$ZIP") bytes"
[ $fail = 0 ] && echo "PACKAGE CHECKS PASSED" || echo "PACKAGE CHECKS FAILED"; exit $fail
