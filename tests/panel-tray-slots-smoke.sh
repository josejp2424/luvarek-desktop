#!/usr/bin/env bash
# Isolated Xvfb test. Never starts a real desktop or touches its config.
set -euo pipefail
panel=$1; client=$2; data=$3
work=$(mktemp -d); pid=''
cleanup(){ if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; rm -rf "$work"; }
trap cleanup EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime"
chmod 700 "$work/runtime"
unset QT_SCREEN_SCALE_FACTORS QT_DEVICE_PIXEL_RATIO QT_AUTO_SCREEN_SCALE_FACTOR
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data"
cat > "$work/config/luvarek/panel.conf" <<'CONFIG'
[Panel]
IconSize=32
Height=48
CONFIG
"$panel" > "$work/log" 2>&1 & pid=$!
for _ in $(seq 1 100); do grep -q LUVAREK_PANEL_READY "$work/log" && break; kill -0 "$pid" || { cat "$work/log"; exit 1; }; sleep .05; done
grep -q LUVAREK_PANEL_READY "$work/log" || { cat "$work/log"; exit 1; }
"$client" || { result=$?; cat "$work/log"; exit "$result"; }
# 0.1.6-dev8: a native child (the tray box around the XEmbed host) with another depth than
# the ARGB panel is never painted and shows as a black box. Every visible child must match.
if command -v xwininfo >/dev/null; then
    panel_win=$(xwininfo -root -tree | awk '/"Luvarek Panel"/{print $1; exit}')
    [[ -n $panel_win ]] || { echo "FAIL: panel window not found"; cat "$work/log"; exit 1; }
    panel_depth=$(xwininfo -id "$panel_win" | awk '/Depth:/{print $2}')
    for child in $(xwininfo -children -id "$panel_win" | awk '/^ +0x/{print $1}'); do
        info=$(xwininfo -id "$child")
        grep -q 'Map State: IsViewable' <<<"$info" || continue
        w=$(awk '/Width:/{print $2}' <<<"$info"); h=$(awk '/Height:/{print $2}' <<<"$info")
        d=$(awk '/Depth:/{print $2}' <<<"$info")
        (( w > 4 && h > 4 )) || continue
        [[ $d == "$panel_depth" ]] || { echo "FAIL: native child $child ${w}x${h} has depth $d inside a depth $panel_depth panel (drawn black)"; exit 1; }
    done
else
    echo "NOTICE: xwininfo (x11-utils) not installed; tray depth check skipped"
fi
kill -0 "$pid"
