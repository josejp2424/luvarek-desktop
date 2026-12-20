#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Real panel/WM/compositor; synthetic XEmbed clients, not real desktop applets.
set -euo pipefail
wm=$1; panel=$2; compositor=$3; client=$4; data=$5
work=$(mktemp -d); pids=()
cleanup(){ for p in "${pids[@]}"; do kill "$p" 2>/dev/null || :; done; wait 2>/dev/null || :; rm -rf "$work"; }
trap cleanup EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime"; chmod 700 "$work/runtime"
unset QT_SCREEN_SCALE_FACTORS QT_DEVICE_PIXEL_RATIO QT_AUTO_SCREEN_SCALE_FACTOR
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" LUVAREK_PANEL_SOCKET="$work/panel.sock"
config(){ cat > "$work/config/luvarek/panel.conf.tmp" <<CONF
[Panel]
IconSize=32
Height=48
AllScreens=false
[Dock]
Mode=$1
Presentation=$2
Animate=false
Appearance\\tray\\Spacing=6
CONF
mv "$work/config/luvarek/panel.conf.tmp" "$work/config/luvarek/panel.conf"; }
owner(){ for _ in $(seq 1 60); do if id=$("$client" --owner) && [[ $id != "${1:-}" ]]; then echo "$id"; return 0; fi; sleep .1; done; cat "$work/panel.log" >&2; return 1; }
config panel complete
"$wm" > "$work/wm.log" 2>&1 & pids+=($!); sleep .5
"$compositor" > "$work/compositor.log" 2>&1 & pids+=($!); sleep .5
"$panel" > "$work/panel.log" 2>&1 & pids+=($!)
a=$(owner); "$client"
config dock modular; "$panel" --reload
b=$(owner "$a"); [[ $a != "$b" ]]; sleep .4; "$client"
config panel complete; "$panel" --reload
c=$(owner "$b"); [[ $b != "$c" ]]; sleep .4; "$client"
echo 'PASS: ARGB selection host replaced on both transitions; synthetic clients dock after each change'
