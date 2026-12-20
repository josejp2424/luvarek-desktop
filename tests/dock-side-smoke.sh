#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# dev18: side position, live reconfiguration and EWMH partial struts in X11.
set -euo pipefail
wm=$1; panel=$2; compositor=$3; data=$4
for tool in xdotool xwininfo xprop; do command -v "$tool" >/dev/null || { echo "SKIP: $tool missing"; exit 0; }; done
work=$(mktemp -d); pids=()
cleanup(){ for p in "${pids[@]}"; do kill "$p" 2>/dev/null || :; done; wait 2>/dev/null || :; rm -rf "$work"; }
trap cleanup EXIT
fail(){ cat "$work/panel.log" >&2 || :; echo "FAIL: $*" >&2; exit 1; }
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime" "$work/data/applications" "$work/empty"
chmod 700 "$work/runtime"
unset QT_SCREEN_SCALE_FACTORS QT_DEVICE_PIXEL_RATIO QT_AUTO_SCREEN_SCALE_FACTOR
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_DATA_DIRS="$work/empty" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" LUVAREK_PANEL_TRACE=1 LUVAREK_PANEL_SOCKET="$work/panel.sock"
config(){ cat > "$work/config/luvarek/panel.conf.tmp" <<CONF
[Panel]
Width=80
Height=48
AllScreens=false
[Dock]
Mode=dock
Presentation=modular
ModularEdge=$1
Locked=true
Animate=false
Names=false
TasksWhenEmpty=show
CONF
mv "$work/config/luvarek/panel.conf.tmp" "$work/config/luvarek/panel.conf"; }
module(){ xwininfo -root -children | awk -v n="Luvarek Dock Module $1\"" 'index($0,n){print $1; exit}'; }
strut(){ xprop -id "$1" _NET_WM_STRUT_PARTIAL | sed 's/.*= //' | cut -d, -f"$2" | tr -d ' '; }
config left
"$wm" > "$work/wm.log" 2>&1 & pids+=($!); sleep .7
"$compositor" --backend xrender > "$work/compositor.log" 2>&1 & pids+=($!); sleep .7
"$panel" > "$work/panel.log" 2>&1 & pids+=($!)
for _ in $(seq 1 100); do grep -q LUVAREK_PANEL_READY "$work/panel.log" && break; sleep .05; done
sleep 1
cat=$(module categories); [[ -n $cat ]] || fail 'missing categories module'
for id in system categories tasks tray; do
 w=$(module "$id"); [[ -n $w ]] || fail "missing $id"
 xwininfo -id "$w" | grep -q IsViewable || fail "$id unmapped"
 (( $(strut "$w" 1) > 0 )) || fail "$id lacks left strut"
 (( $(strut "$w" 2) == 0 )) || fail "$id unexpected right strut"
done
config right; "$panel" --reload; sleep 1.5
[[ $(module categories) == "$cat" ]] || fail 'module recreated on orientation change'
(( $(strut "$cat" 1) == 0 && $(strut "$cat" 2) > 0 )) || fail 'right strut incorrect'
config bottom; "$panel" --reload; sleep 1.5
(( $(strut "$cat" 1) == 0 && $(strut "$cat" 2) == 0 && $(strut "$cat" 4) > 0 )) || fail 'horizontal strut incorrect after switching back'
echo 'PASS: side and bottom docking, live orientation and partial struts'
