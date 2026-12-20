#!/usr/bin/env bash
# dev30: task previews (pictures + playback buttons) and the overview, in a real session:
# luvarek-wm + luvarek-panel + three test players, under Xvfb and a private session bus.
# Usage (inside xvfb-run and dbus-run-session): overview-smoke.sh luvarek-wm luvarek-panel luvarek-test-player
set -uo pipefail
wm=$1 panel=$2 player=$3
work=$(mktemp -d)
cleanup() { pkill -P $$ 2>/dev/null; sleep 0.3; pkill -9 -P $$ 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime"
chmod 700 "$work/runtime"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/home/.local/share" \
       XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LANG=C
fail() { echo "FAIL: $*" >&2; echo "--- panel log"; tail -30 "$work/panel.log" >&2; exit 1; }
wait_for() { # file pattern [tenths]
    for _ in $(seq "${3:-80}"); do grep -q -- "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done
    return 1
}
count() { grep -c -- "$2" "$1" 2>/dev/null || true; }

"$wm" > "$work/wm.log" 2>&1 &
wait_for "$work/wm.log" LUVAREK_WM_READY || fail "window manager did not start"
LUVAREK_PANEL_TRACE=1 "$panel" > "$work/panel.log" 2>&1 &
wait_for "$work/panel.log" LUVAREK_PANEL_READY || fail "panel did not start"
"$player" Uno '#b03030' > "$work/uno.log" 2>&1 &
sleep 0.6
"$player" Dos '#3050b0' > "$work/dos.log" 2>&1 &
sleep 0.6
"$player" Tres '#30a050' > "$work/tres.log" 2>&1 &
for f in uno dos tres; do wait_for "$work/$f.log" LUVAREK_TEST_PLAYER_READY || fail "player $f"; done
sleep 1.5
id_of() { xdotool search --name "^$1\$" | head -1; }
uno=$(id_of Uno) dos=$(id_of Dos) tres=$(id_of Tres)
[[ -n $uno && -n $dos && -n $tres ]] || fail "test windows not found"

# 1. Task preview: rest the pointer on the taskbar until one opens; it has a picture of the
#    group (three windows of the same program) and the player's buttons.
xdotool mousemove 500 300
sleep 0.3
read -r sw sh < <(xdotool getdisplaygeometry)
for x in $(seq 200 40 900); do
    xdotool mousemove "$x" $((sh - 18))
    sleep 0.8
    grep -q LUVAREK_PREVIEW "$work/panel.log" && break
done
grep -q "LUVAREK_PREVIEW windows=3 player=1" "$work/panel.log" || fail "no preview with three windows and a player"
play=$(grep -o 'play=[0-9]*,[0-9]*' "$work/panel.log" | tail -1 | cut -d= -f2)
xdotool mousemove "${play%,*}" "${play#*,}"
sleep 0.4
xdotool click 1
sleep 0.8
grep -q "LUVAREK_TEST_PLAYER PlayPause Paused" "$work/uno.log" "$work/dos.log" "$work/tres.log" ||
    fail "the play/pause button did not reach the player"
xdotool mousemove 500 300
sleep 0.8

# 2. Overview from the command line (what Super and Super+W run): three windows.
"$panel" --overview || fail "--overview could not reach the panel"
wait_for "$work/panel.log" "LUVAREK_OVERVIEW open 3" || fail "overview did not open with 3 windows"
wait_for "$work/panel.log" "LUVAREK_OVERVIEW desktop 1" || fail "no desktops row"
# Typing filters; Enter goes to the one left.
sleep 0.5
xdotool type --delay 60 "dos"
sleep 0.4
xdotool key Return
wait_for "$work/panel.log" "LUVAREK_OVERVIEW closed" || fail "Enter did not close the overview"
sleep 0.5
active=$(xprop -root _NET_ACTIVE_WINDOW | awk '{print $NF}')
[[ $((active)) == $((dos)) ]] || fail "Enter did not activate Dos (active $active, Dos $dos)"

# 3. Super alone opens it (XInput 2 raw events in the window manager); Esc closes it.
xdotool key super
for _ in $(seq 30); do [[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -ge 2 ]] && break; sleep 0.1; done
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -ge 2 ]] || fail "Super alone did not open the overview"
sleep 0.6
xdotool key Escape
for _ in $(seq 30); do [[ $(count "$work/panel.log" "LUVAREK_OVERVIEW closed") -ge 2 ]] && break; sleep 0.1; done
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW closed") -ge 2 ]] || fail "Esc did not close it"
sleep 0.4

# 4. Drag a window onto desktop 2.
before=$(count "$work/panel.log" "LUVAREK_OVERVIEW open")
"$panel" --overview
for _ in $(seq 30); do [[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -gt $before ]] && break; sleep 0.1; done
sleep 0.6
card=$(grep "LUVAREK_OVERVIEW card $((uno)) " "$work/panel.log" | tail -1 | awk '{print $4}')
desk=$(grep "LUVAREK_OVERVIEW desktop 1 " "$work/panel.log" | tail -1 | awk '{print $4}')
[[ -n $card && -n $desk ]] || fail "no positions for the drag"
x0=${card%,*} y0=${card#*,} x1=${desk%,*} y1=${desk#*,}
xdotool mousemove "$x0" "$y0"
sleep 0.2
xdotool mousedown 1
for i in 1 2 3 4 5 6 7 8; do
    xdotool mousemove $((x0 + (x1 - x0) * i / 8)) $((y0 + (y1 - y0) * i / 8))
    sleep 0.05
done
sleep 0.3
xdotool mouseup 1
sleep 0.8
xprop -id "$uno" _NET_WM_DESKTOP | grep -q "= 1" || fail "drag did not move Uno to desktop 2"
xdotool key Escape
sleep 0.5

# 5. The top-left corner opens it; the pointer must leave before it acts again.
before=$(count "$work/panel.log" "LUVAREK_OVERVIEW open")
xdotool mousemove 0 0
sleep 0.7
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -eq $((before + 1)) ]] || fail "the hot corner did not open the overview"
sleep 0.5
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -eq $((before + 1)) ]] || fail "the corner fired again without leaving"
xdotool key Escape
sleep 0.4
# Turned off in panel.conf: nothing happens.
printf '[Panel]\nHotCorner=false\n' > "$work/config/luvarek/panel.conf"
sleep 1
xdotool mousemove 300 300
sleep 0.3
xdotool mousemove 0 0
sleep 0.7
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -eq $((before + 1)) ]] || fail "the corner works while turned off"
# 6. Panorama: use the actual Super+W shortcut, not the panel CLI.
# The window moved to workspace 2 must be shown without switching.
printf '[Compositor]\nPanorama=true\nPanoramaDuration=100\n' > "$work/config/luvarek/desktop.conf"
xdotool mousemove 500 300
before=$(count "$work/panel.log" "LUVAREK_OVERVIEW open")
xdotool keydown Super_L keydown w
sleep 0.25
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -eq $before ]] || fail "Panorama opened before release"
xdotool keyup w keyup Super_L
for _ in $(seq 30); do [[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -gt $before ]] && break; sleep 0.1; done
[[ $(count "$work/panel.log" "LUVAREK_OVERVIEW open") -eq $((before + 1)) ]] || fail "Super+W did not open Panorama exactly once"
[[ $(grep 'LUVAREK_OVERVIEW open' "$work/panel.log" | tail -1) == *'open 3' ]] || fail "Panorama did not show all workspaces"
sleep 0.6
card=$(grep "LUVAREK_OVERVIEW card $((uno)) " "$work/panel.log" | tail -1 | awk '{print $4}')
desk=$(grep "LUVAREK_OVERVIEW desktop 0 " "$work/panel.log" | tail -1 | awk '{print $4}')
[[ -n $card && -n $desk ]] || fail "Panorama missing card or workspace"
x0=${card%,*} y0=${card#*,} x1=${desk%,*} y1=${desk#*,}
xdotool mousemove "$x0" "$y0"; sleep 0.2; xdotool mousedown 1
for i in 1 2 3 4 5 6 7 8; do
    xdotool mousemove $((x0 + (x1 - x0) * i / 8)) $((y0 + (y1 - y0) * i / 8))
    sleep 0.05
done
sleep 0.3; xdotool mouseup 1; sleep 0.8
xprop -id "$uno" _NET_WM_DESKTOP | grep -q '= 0' || fail "Panorama cross-workspace drag failed"
xdotool key Escape; sleep 0.4
# Restore classic mode and verify that the existing path still opens.
printf '[Compositor]\nPanorama=false\n' > "$work/config/luvarek/desktop.conf"
"$panel" --overview; sleep 0.6
[[ $(grep 'LUVAREK_OVERVIEW open' "$work/panel.log" | tail -1) == *'open 3' ]] || fail "classic overview did not return"
xdotool key Escape
echo "overview and Panorama smoke OK"
