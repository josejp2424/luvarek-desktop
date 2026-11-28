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
kill -0 "$pid"
