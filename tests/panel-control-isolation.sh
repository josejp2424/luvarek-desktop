#!/usr/bin/env bash
# 0.1.4-41: `luvarek-panel --overview` (Super+W) and --clipboard reach only the panel of their
# own session. Two displays, one panel each, same user: before 0.1.4-41 the second panel took
# over the shared /tmp/luvarek-panel-<uid> socket and both shortcuts acted on the other display.
# Usage: panel-control-isolation.sh luvarek-panel   (needs Xvfb; starts its own two servers)
set -uo pipefail
panel=$1
work=$(mktemp -d)
cleanup() { pkill -P $$ 2>/dev/null; sleep 0.3; pkill -9 -P $$ 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
fail() { echo "FAIL: $*" >&2; for f in a b; do echo "--- panel $f"; tail -15 "$work/$f.log" >&2; done; exit 1; }
wait_for() { for _ in $(seq "${3:-80}"); do grep -q -- "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
free_display() { for n in $(seq 140 199); do [[ -e /tmp/.X11-unix/X$n || -e /tmp/.X$n-lock ]] || { echo $n; return; }; done; }
start() { # name display
    mkdir -p "$work/$1/config/luvarek" "$work/$1/home" "$work/$1/runtime"; chmod 700 "$work/$1/runtime"
    Xvfb ":$2" -screen 0 1024x700x24 -nolisten tcp >/dev/null 2>&1 &
    for _ in $(seq 50); do [[ -e /tmp/.X11-unix/X$2 ]] && break; sleep 0.1; done
    env -u LUVAREK_PANEL_SOCKET DISPLAY=":$2" HOME="$work/$1/home" XDG_CONFIG_HOME="$work/$1/config" XDG_RUNTIME_DIR="$work/$1/runtime" \
        QT_QPA_PLATFORM=xcb LANG=C LUVAREK_PANEL_TRACE=1 "$panel" > "$work/$1.log" 2>&1 &
    wait_for "$work/$1.log" LUVAREK_PANEL_READY || fail "panel $1 did not start"
}
da=$(free_display); start a "$da"
db=$(free_display); start b "$db"
sleep 0.5
env -u LUVAREK_PANEL_SOCKET DISPLAY=":$da" "$panel" --overview || fail "no panel answered on display A"
wait_for "$work/a.log" "LUVAREK_OVERVIEW open" 40 || fail "overview did not open on display A"
grep -q "LUVAREK_OVERVIEW open" "$work/b.log" && fail "display A's shortcut opened the overview on display B"
env -u LUVAREK_PANEL_SOCKET DISPLAY=":$db" "$panel" --overview || fail "no panel answered on display B"
wait_for "$work/b.log" "LUVAREK_OVERVIEW open" 40 || fail "overview did not open on display B"
# A private session directory, when the session provides one, wins over the fallback name.
mkdir -m 700 "$work/s"
env LUVAREK_PANEL_SOCKET="$work/s/panel" DISPLAY=":$da" "$panel" --overview 2>/dev/null && fail "fallback name answered for a session socket"
echo "PASS: panel control commands stay within their own display"
