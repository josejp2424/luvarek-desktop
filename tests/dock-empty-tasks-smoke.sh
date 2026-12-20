#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Closing the last task must unmap its module, without moving categories or tray.
set -euo pipefail
wm=$1; panel=$2; compositor=$3; data=$4
for tool in xdotool xwininfo xprop xmessage; do command -v "$tool" >/dev/null || { echo "SKIP: $tool missing"; exit 77; }; done
work=$(mktemp -d); pids=()
cleanup(){ for p in "${pids[@]}"; do kill "$p" 2>/dev/null || :; done; wait 2>/dev/null || :; rm -rf "$work"; }
trap cleanup EXIT
fail(){ cat "$work/panel.log" >&2 || :; echo "FAIL: $*" >&2; exit 1; }
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime" "$work/data/applications" "$work/empty"
chmod 700 "$work/runtime"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_DATA_DIRS="$work/empty" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" LUVAREK_PANEL_TRACE=1 LUVAREK_PANEL_SOCKET="$work/panel.sock"
config(){ cat > "$work/config/luvarek/panel.conf.tmp" <<CONF
[Panel]
Height=40
IconSize=24
MenuMode=icon
MenuIconSize=36
AllScreens=false
[Dock]
Mode=dock
Presentation=$1
Locked=true
Animate=false
Genesis=false
TasksWhenEmpty=hide
CONF
mv "$work/config/luvarek/panel.conf.tmp" "$work/config/luvarek/panel.conf"; }
module(){ xwininfo -root -children | awk -v n="Luvarek Dock Module $1\"" 'index($0,n){print $1; exit}'; }
viewable(){ [[ -n ${1:-} ]] && xwininfo -id "$1" 2>/dev/null | grep -q IsViewable; }
geom(){ xwininfo -id "$1" | awk '/Absolute upper-left X/{x=$4}/Absolute upper-left Y/{y=$4}/Width:/{w=$2}/Height:/{h=$2}END{print x,y,w,h}'; }
config modular
"$wm" > "$work/wm.log" 2>&1 & pids+=($!); sleep .7
"$compositor" --backend xrender > "$work/compositor.log" 2>&1 & pids+=($!); sleep .7
"$panel" > "$work/panel.log" 2>&1 & pids+=($!)
for _ in $(seq 1 100); do grep -q LUVAREK_PANEL_READY "$work/panel.log" && break; sleep .05; done
for mode in modular free; do
 config "$mode"; "$panel" --reload; sleep 1.5
 categories=$(module categories); tray=$(module tray); [[ -n $categories && -n $tray ]] || fail "missing modules"
 before="$(geom "$categories")|$(geom "$tray")"
 if viewable "$(module tasks)"; then fail "$mode empty tasks mapped"; fi
 xmessage -title 'Dev20 task lifetime test' -buttons OK 'Test task' > "$work/client.log" 2>&1 & client=$!; pids+=($client)
 for _ in $(seq 1 80); do viewable "$(module tasks)" && break; sleep .1; done
 viewable "$(module tasks)" || fail "$mode did not show opened task"
 kill "$client"; wait "$client" 2>/dev/null || :
 for _ in $(seq 1 80); do if ! viewable "$(module tasks)"; then break; fi; sleep .1; done
 if viewable "$(module tasks)"; then fail "$mode kept the closed task visible"; fi
 [[ $(grep 'LUVAREK_PANEL_TASKS panel=0' "$work/panel.log" | tail -1) == *'groups=0 windows=0'* ]] || fail "$mode model retained closed window"
 [[ "$before" == "$(geom "$categories")|$(geom "$tray")" ]] || fail "$mode moved other slots after closing task"
done
echo 'PASS: empty task module unmapped in both layouts; other slots stable'
