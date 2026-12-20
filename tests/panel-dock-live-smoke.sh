#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Exercise the real panel through its normal settings file and private control socket.
set -euo pipefail
panel=$1; data=$2; xwininfo=$3
work=$(mktemp -d); pid=''
cleanup(){ if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; rm -rf "$work"; }
trap cleanup EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime" "$work/data"
chmod 700 "$work/runtime"
unset QT_SCREEN_SCALE_FACTORS QT_DEVICE_PIXEL_RATIO QT_AUTO_SCREEN_SCALE_FACTOR
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" LUVAREK_PANEL_TRACE=1 LUVAREK_PANEL_SOCKET="$work/panel.sock"
settings="$XDG_CONFIG_HOME/luvarek/panel.conf"
write_config(){
    cat > "$settings.tmp" <<CONFIG
[Panel]
Width=80
Height=48
AllScreens=false
[Dock]
Mode=$1
Layout=$2
Overflow=$3
Animate=false
CONFIG
    mv -f "$settings.tmp" "$settings"
}
windows(){ "$xwininfo" -root -tree | awk -v title="\"$1\"" 'index($0,title) {print $1}'; }
fail(){ cat "$work/log"; echo "FAIL: $*" >&2; exit 1; }
await_state(){
    local mode=$1 layout=$2 overflow=$3 cats=$4 extra=$5 marker
    marker="LUVAREK_DOCK_CONFIG panel=0 mode=$mode layout=$layout overflow=$overflow categories=$cats extra=$extra"
    for _ in $(seq 1 100); do
        kill -0 "$pid" 2>/dev/null || fail 'panel process exited'
        if [[ $(grep 'LUVAREK_DOCK_CONFIG panel=0' "$work/log" | tail -1 || :) == "$marker" ]]; then
            local panels docks
            panels=$(windows 'Luvarek Panel'); docks=$(windows 'Luvarek Dock')
            case "$mode" in
                panel) [[ $panels == "$original" && -z $docks ]] && return 0 ;;
                dock) [[ -z $panels && $docks == "$original" ]] && { local width; width=$(grep "LUVAREK_DOCK_WIDTH panel=0" "$work/log" | tail -1 | sed "s/.*width=//"); [[ $width =~ ^[0-9]+$ ]] && (( width >= 80 )) || fail "category dock collapsed: $width"; return 0; } ;;
                both) [[ $panels == "$original" && -n $docks && $docks != "$original" && $docks != *$'\n'* ]] && return 0 ;;
            esac
        fi
        sleep .05
    done
    fail "$marker; native panel or dock did not match"
}
write_config panel grid carousel
"$panel" > "$work/log" 2>&1 & pid=$!
for _ in $(seq 1 100); do
    kill -0 "$pid" 2>/dev/null || fail 'startup failed'
    if grep -q LUVAREK_PANEL_READY "$work/log" && [[ -S $LUVAREK_PANEL_SOCKET ]]; then break; fi
    sleep .05
done
[[ -S $LUVAREK_PANEL_SOCKET ]] || fail 'panel socket not ready'
original=$(windows 'Luvarek Panel')
[[ -n $original && $original != *$'\n'* ]] || fail 'missing primary window'
await_state panel grid carousel 0 0
# Explicit IPC, same process and same X11 window. Then exercise file watcher alone.
write_config dock grid carousel
"$panel" --reload || fail 'reload request failed'
await_state dock grid carousel 1 0
write_config dock fan carousel
"$panel" --reload || fail 'fan reload request failed'
await_state dock fan carousel 1 0
write_config dock arc nova
await_state dock arc nova 1 0
write_config both stack expand
"$panel" --reload || fail 'combined mode reload failed'
await_state both stack expand 0 1
write_config dock fan expand
await_state dock fan expand 1 0
write_config panel fan expand
"$panel" --reload || fail 'panel-only reload failed'
await_state panel fan expand 0 0
write_config dock fan carousel
await_state dock fan carousel 1 0
kill -0 "$pid"
echo 'PASS: live mode and layout transitions preserve the native panel window'
