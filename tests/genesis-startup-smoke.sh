#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Startup retry with a late compositor; manual preview on the three layouts.
set -euo pipefail
wm=$1; panel=$2; compositor=$3; data=$4
work=$(mktemp -d); pids=()
cleanup(){ for p in "${pids[@]}"; do kill "$p" 2>/dev/null || :; done; wait 2>/dev/null || :; rm -rf "$work"; }
trap cleanup EXIT
fail(){ cat "$work/panel.log" >&2 || :; echo "FAIL: $*" >&2; exit 1; }
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime" "$work/data/applications" "$work/empty"
chmod 700 "$work/runtime"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_DATA_DIRS="$work/empty" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" LUVAREK_PANEL_TRACE=1 LUVAREK_PANEL_SOCKET="$work/panel.sock"
cat > "$work/data/applications/genesis-test.desktop" <<CONF
[Desktop Entry]
Type=Application
Name=Genesis test
Exec=true
Icon=application-x-executable
Categories=Utility;
CONF
config(){ cat > "$work/config/luvarek/panel.conf.tmp" <<CONF
[Panel]
Width=80
Height=48
AllScreens=false
[Dock]
Mode=dock
Presentation=$1
ModularEdge=$2
Locked=true
Animate=true
Genesis=true
GenesisDuration=2
Names=false
Workspaces=true
TasksWhenEmpty=show
CONF
mv "$work/config/luvarek/panel.conf.tmp" "$work/config/luvarek/panel.conf"; }
config modular left
"$wm" > "$work/wm.log" 2>&1 & pids+=($!); sleep .7
"$panel" > "$work/panel.log" 2>&1 & pids+=($!)
for _ in $(seq 1 100); do grep -q LUVAREK_PANEL_READY "$work/panel.log" && break; sleep .05; done
grep -q LUVAREK_PANEL_READY "$work/panel.log" || fail 'panel did not become ready'
sleep 2
[[ ! -e "$LUVAREK_PANEL_SOCKET.genesis" ]] || fail 'marker consumed before compositor'
"$compositor" --backend xrender > "$work/compositor.log" 2>&1 & pids+=($!)
for _ in $(seq 1 100); do grep -Eq 'LUVAREK_GENESIS .*preview=0 surfaces=[1-9][0-9]* icons=[1-9][0-9]*' "$work/panel.log" && break; sleep .1; done
grep -Eq 'LUVAREK_GENESIS .*preview=0 surfaces=[1-9][0-9]* icons=[1-9][0-9]*' "$work/panel.log" || fail 'startup did not capture both layers'
[[ -e "$LUVAREK_PANEL_SOCKET.genesis" ]] || fail 'startup marker missing'
sleep 2.5
for layout in complete free modular; do
 config "$layout" bottom; "$panel" --reload; sleep 1.5
 n=$(grep -Ec 'LUVAREK_GENESIS .*preview=1 surfaces=[1-9][0-9]* icons=[1-9][0-9]*' "$work/panel.log" || :)
 "$panel" --genesis-preview
 for _ in $(seq 1 40); do
  now=$(grep -Ec 'LUVAREK_GENESIS .*preview=1 surfaces=[1-9][0-9]* icons=[1-9][0-9]*' "$work/panel.log" || :)
  (( now > n )) && break; sleep .1
 done
 (( now > n )) || fail "preview has no independent buttons in $layout"
 sleep 2.5
done
[[ $(grep -c 'LUVAREK_GENESIS .*preview=0' "$work/panel.log") == 1 ]] || fail 'startup repeated'
echo 'PASS: late compositor, independent layers and manual preview in all dock layouts'
