#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
menu=$(realpath "${1:?menu binary required}")
data=$(realpath "${2:?menu data required}")
tmp=$(mktemp -d); pid=''
cleanup(){ if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; rm -rf "$tmp"; }
trap cleanup EXIT
mkdir -p "$tmp/home" "$tmp/data/applications" "$tmp/config/luvarek" "$tmp/cache" "$tmp/system/applications" "$tmp/runtime"
chmod 700 "$tmp/runtime"
export HOME="$tmp/home" XDG_DATA_HOME="$tmp/data" XDG_DATA_DIRS="$tmp/system" XDG_CONFIG_HOME="$tmp/config" XDG_CACHE_HOME="$tmp/cache" XDG_RUNTIME_DIR="$tmp/runtime" QT_QPA_PLATFORM=offscreen LUVAREK_MENU_SOCKET="$tmp/menu" LUVAREK_MENU_DATA="$data"
cat > "$tmp/data/applications/test.desktop" <<'ENTRY'
[Desktop Entry]
Type=Application
Name=Luvarek Resident Test One
Exec=/bin/true
Categories=Utility;
ENTRY
"$menu" --service > "$tmp/log" 2>&1 & pid=$!
for _ in $(seq 1 100); do grep -q LUVAREK_MENU_READY "$tmp/log" && break; kill -0 "$pid"; sleep .1; done
grep -q LUVAREK_MENU_READY "$tmp/log" || { cat "$tmp/log"; exit 1; }
xml="$tmp/cache/luvarek/essora-menu.xml"
grep -q 'Resident Test One' "$xml"
original=$(stat -c '%i:%y' "$xml")
# Four normal opens/toggles: the server must not rewrite the XDG catalog.
for _ in 1 2 3 4; do "$menu" --at 20 20; sleep .15; done
[[ $(stat -c '%i:%y' "$xml") == "$original" ]]
kill -0 "$pid"
sed -i 's/Resident Test One/Resident Test Two/' "$tmp/data/applications/test.desktop"
# Even if a platform does not support popup toggling, a subsequent request must pick up the dirty catalog.
for _ in $(seq 1 30); do
  if grep -q 'Resident Test Two' "$xml"; then exit 0; fi
  sleep .2
  "$menu" --at 20 20
 done
cat "$tmp/log"; exit 1
