#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 0.1.6-dev16: the Modular Dock and the free layout in a real X session (luvarek-wm,
# luvarek-compositor with XRender, the real panel), driven with xdotool like a person.
#   dock-modules-smoke.sh <luvarek-wm> <luvarek-panel> <luvarek-compositor> <menu data>
set -euo pipefail
wm=$1; panel=$2; compositor=$3; data=$4
for tool in xdotool xwininfo xprop; do command -v "$tool" >/dev/null || { echo "SKIP: $tool missing"; exit 0; }; done
work=$(mktemp -d); pids=()
cleanup(){ for p in "${pids[@]}"; do kill "$p" 2>/dev/null || :; done; wait 2>/dev/null || :; rm -rf "$work"; }
trap cleanup EXIT
fail(){ echo "--- panel log"; cat "$work/panel.log" 2>/dev/null || :; echo "FAIL: $*" >&2; exit 1; }
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime" "$work/data/applications" "$work/empty"
chmod 700 "$work/runtime"
unset QT_SCREEN_SCALE_FACTORS QT_DEVICE_PIXEL_RATIO QT_AUTO_SCREEN_SCALE_FACTOR
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_DATA_DIRS="$work/empty" \
       XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" \
       LUVAREK_PANEL_TRACE=1 LUVAREK_PANEL_SOCKET="$work/panel.sock"
for name in Alpha Beta Gamma; do
    printf '[Desktop Entry]\nType=Application\nName=%s\nExec=touch %s/launched-%s\nIcon=utilities-terminal\nCategories=Utility;\n' \
        "$name" "$work" "$name" > "$work/data/applications/${name,,}.desktop"
done
config(){ # presentation locked animate
    cat > "$work/config/luvarek/panel.conf.tmp" <<CONF
[Panel]
Width=80
Height=48
AllScreens=false
[Dock]
Mode=dock
Presentation=$1
Locked=$2
Layout=fan
Animate=$3
Zoom=100
Names=false
CONF
    mv -f "$work/config/luvarek/panel.conf.tmp" "$work/config/luvarek/panel.conf"
}
start_panel(){
    "$panel" >> "$work/panel.log" 2>&1 & pids+=($!); ppid=$!
    for _ in $(seq 1 100); do grep -q LUVAREK_PANEL_READY "$work/panel.log" && break; sleep .05; done
    sleep 1.2
}
stop_panel(){ kill "$ppid"; wait "$ppid" 2>/dev/null || :; sleep .3; }
module(){ xwininfo -root -children | awk -v n="Luvarek Dock Module $1\"" 'index($0,n){print $1; exit}'; }
geom(){ xwininfo -id "$1" | awk '/Absolute upper-left X/{x=$4}/Absolute upper-left Y/{y=$4}/Width:/{w=$2}/Height:/{h=$2}END{print x,y,w,h}'; }
viewable(){ xwininfo -id "$1" | grep -q IsViewable; }

"$wm" > "$work/wm.log" 2>&1 & pids+=($!)
sleep .7

# --- 1. Free layout, unlocked -----------------------------------------------------------
config free false false
start_panel
for id in system categories tray; do
    w=$(module "$id"); [[ -n $w ]] || fail "no $id module window"
    viewable "$w" || fail "$id module not mapped"
    xprop -id "$w" _NET_WM_WINDOW_TYPE | grep -q _NET_WM_WINDOW_TYPE_DOCK || fail "$id module is not a dock window"
done
grep -q 'LUVAREK_PANEL_TASKS panel=0 primary=1 groups=0' "$work/panel.log" || fail 'the dock lists itself as an open application'
area=$(xprop -root _NET_WORKAREA | sed 's/.*= //' | cut -d, -f4 | tr -d ' ')
(( area < 768 )) || fail "no space reserved for the dock: work area height $area"
# The empty XEmbed host must not be mapped (it was the 1 px "separator" of dev15).
tray=$(module tray)
for child in $(xwininfo -id "$tray" -tree | awk '$0 ~ / 1x[0-9]+\+/ {print $1}'); do
    viewable "$child" && fail "a 1 px window is visible in the tray module ($child)"
done
# Drag the categories module from its centre (over the category buttons).
cat=$(module categories); read -r x y w h < <(geom "$cat")
xdotool mousemove $((x + w / 2)) $((y + h / 2)) mousedown 1
for _ in $(seq 1 15); do xdotool mousemove_relative -- 0 -20; sleep .03; done
xdotool mouseup 1; sleep .6
read -r x2 y2 _ _ < <(geom "$cat")
(( y2 < y - 200 )) || fail "categories module did not follow the pointer: $y -> $y2"
xprop -id "$cat" _LUVAREK_DESKLET | grep -q '= 1' || fail 'a module left in the middle is not a desktop widget'
# Resize the tray module from its top side: thicker, and its contents scale.
read -r tx ty tw th < <(geom "$tray")
xdotool mousemove $((tx + tw / 2)) $((ty + 2)) mousedown 1
for _ in $(seq 1 6); do xdotool mousemove_relative -- 0 -5; sleep .05; done
sleep .3; xdotool mouseup 1; sleep .8
read -r tx2 ty2 tw2 th2 < <(geom "$tray")
(( th2 >= th + 20 )) || fail "tray module did not get thicker: $th -> $th2"
(( tw2 > tw )) || fail "tray contents did not scale with the module: width $tw -> $tw2"
# Positions survive a restart.
stop_panel; start_panel
cat=$(module categories); tray=$(module tray)
read -r x3 y3 _ _ < <(geom "$cat"); read -r _ _ _ th3 < <(geom "$tray")
(( x3 == x2 && y3 == y2 )) || fail "categories module moved after restart: $x2,$y2 -> $x3,$y3"
(( th3 == th2 )) || fail "tray thickness lost after restart: $th2 -> $th3"
stop_panel

# --- 2. Modular Dock, locked, animated: category popups ----------------------------------
"$compositor" > "$work/compositor.log" 2>&1 & pids+=($!)
sleep 1
config modular true true
start_panel
cat=$(module categories); read -r x y w h < <(geom "$cat")
# The reference layout can leave spare room around the centred category strip.
# Use the actual last button centre, not the edge of its module window.
last=$(grep 'LUVAREK_DOCK_CATEGORY_LAST panel=0 ' "$work/panel.log" | tail -1)
all=$(sed -n 's/.* x=\([-0-9]*\) y=.*/\1/p' <<< "$last")
row=$(sed -n 's/.* y=\([-0-9]*\).*/\1/p' <<< "$last")
[[ -n $all && -n $row ]] || fail 'missing last category geometry' 
popup(){ xwininfo -root -children | awk '/"luvarek": \("luvarek-panel"/{print $1}' | while read -r p; do viewable "$p" && { echo "$p"; break; }; done; }
xdotool mousemove "$all" "$row"; sleep .5; xdotool click 1
p=''; for _ in $(seq 1 20); do p=$(popup); [[ -n $p ]] && break; sleep .01; done
[[ -n $p ]] || fail 'the All category did not open'
read -r px py pw ph < <(geom "$p")
# Click where the nearest application will rest, while it is still flying in.
xdotool mousemove $((px + pw - 60)) $((py + ph - 32)) click 1
sleep .6
ls "$work"/launched-* >/dev/null 2>&1 || fail 'a click during the entrance animation did not launch the application'
grep -q 'LUVAREK_DOCK_POPUP_CLOSE reason=launch' "$work/panel.log" || fail 'the popup did not close because of the launch'
# A gap inside the popup does not close it; a second click on the category does.
xdotool mousemove "$all" "$row"; sleep .3; xdotool click 1; sleep .6
p=$(popup); [[ -n $p ]] || fail 'the All category did not open again'
read -r px py pw ph < <(geom "$p")
xdotool mousemove $((px + 6)) $((py + 6)) click 1; sleep .4
[[ -n $(popup) ]] || fail 'a click on an empty part of the popup closed it'
xdotool mousemove "$all" "$row" click 1; sleep .5
[[ -z $(popup) ]] || fail 'clicking the category again did not close its popup'
echo 'PASS: dock modules are real dock windows, move, resize, persist, and category popups behave'
