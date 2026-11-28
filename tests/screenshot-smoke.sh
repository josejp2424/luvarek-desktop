#!/usr/bin/env bash
# luvarek-screenshot: whole screen, active window (with its frame), and an area
# chosen by dragging. Needs Xvfb (xvfb-run -s "-screen 0 1024x768x24"), xterm,
# xdotool and ImageMagick's identify.
set -euo pipefail
shot=$1 wm=$2
tmp=$(mktemp -d)
export HOME=$tmp XDG_CONFIG_HOME=$tmp/c QT_QPA_PLATFORM=xcb
pids=()
cleanup() { kill "${pids[@]}" 2>/dev/null || :; rm -rf "$tmp"; }
trap cleanup EXIT
"$wm" >/dev/null 2>&1 & pids+=($!)
sleep 1
xterm -geometry 60x15+100+80 >/dev/null 2>&1 & pids+=($!)
for _ in $(seq 1 50); do xdotool search --class xterm >/dev/null 2>&1 && break; sleep .1; done
sleep .5
size() { identify -format '%wx%h' "$1"; }
"$shot" --full --output "$tmp/full.png" >/dev/null
[[ $(size "$tmp/full.png") == 1024x768 ]]
"$shot" --window --output "$tmp/window.png" >/dev/null
w=$(size "$tmp/window.png")
[[ $w != 1024x768 ]] || { echo "window shot is the whole screen"; exit 1; }
"$shot" --area --output "$tmp/area.png" >/dev/null & sp=$!
sleep 1.2
xdotool mousemove 200 200 mousedown 1 mousemove 300 250 mousemove 400 300 mouseup 1
wait $sp
[[ $(size "$tmp/area.png") == 200x100 ]] || { echo "area: $(size "$tmp/area.png")"; exit 1; }
echo "PASS: screenshots (full, window $w, area)"
