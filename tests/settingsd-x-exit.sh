#!/usr/bin/env bash
# 0.1.4-41: luvarek-settingsd (started by D-Bus activation) must exit when its X server goes
# away instead of staying alive forever, one more per login.
# Usage (inside dbus-run-session): settingsd-x-exit.sh luvarek-settingsd
set -uo pipefail
settingsd=$1
work=$(mktemp -d)
cleanup() { pkill -P $$ 2>/dev/null; sleep 0.3; pkill -9 -P $$ 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime"; chmod 700 "$work/runtime"
for n in $(seq 150 199); do [[ -e /tmp/.X11-unix/X$n || -e /tmp/.X$n-lock ]] || break; done
Xvfb ":$n" -screen 0 800x600x24 -nolisten tcp >/dev/null 2>&1 & xvfb=$!
for _ in $(seq 50); do [[ -e /tmp/.X11-unix/X$n ]] && break; sleep 0.1; done
DISPLAY=":$n" HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_RUNTIME_DIR="$work/runtime" LANG=C \
    "$settingsd" > "$work/settingsd.log" 2>&1 & pid=$!
sleep 2
kill -0 "$pid" 2>/dev/null || { echo "FAIL: settingsd did not start"; cat "$work/settingsd.log"; exit 1; }
kill "$xvfb"; wait "$xvfb" 2>/dev/null
for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
if kill -0 "$pid" 2>/dev/null; then echo "FAIL: settingsd still running 5 s after the X server exited"; kill -9 "$pid"; exit 1; fi
echo "PASS: settingsd exits with its X server"
