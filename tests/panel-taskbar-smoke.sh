#!/usr/bin/env bash
# Isolated Xvfb test: the test binary runs the WM engine and spawns the real panel.
set -euo pipefail
panel=$1; client=$2; data=$3; mode=${4:-separate}
work=$(mktemp -d)
trap 'pkill -P $$ 2>/dev/null || :; rm -rf "$work"' EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime"
chmod 700 "$work/runtime"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb \
       QT_SCALE_FACTOR=1 LUVAREK_MENU_DATA="$data" LUVAREK_PANEL_TRACE=1
cat > "$work/config/luvarek/panel.conf" <<'CONFIG'
[Panel]
IconSize=32
Height=48
MergeLaunchers=MERGE_VALUE
LaunchersJson="[{\"name\":\"Gamma\",\"command\":\"lvtest-gamma\",\"icon\":\"utilities-terminal\"}]"
CONFIG
if [[ $mode == merge ]]; then merge=true; export LUVAREK_TEST_MERGE=1; else merge=false; unset LUVAREK_TEST_MERGE; fi
sed -i "s/MERGE_VALUE/$merge/" "$work/config/luvarek/panel.conf"
exec "$client" "$panel"
