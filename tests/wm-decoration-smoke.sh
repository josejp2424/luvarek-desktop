#!/usr/bin/env bash
# 0.1.4-44: window decorations in the real window manager, under Xvfb, without a compositor.
# Each decoration has its own button order, width and margin: a click must reach the button
# that is drawn there; changing Windows/Decoration repaints live; a missing decoration falls
# back to the built-in title bar.
# Usage (inside xvfb-run): wm-decoration-smoke.sh luvarek-wm luvarek-test-player SOURCE_DIR
set -uo pipefail
wm=$1 player=$2 src=$3
work=$(mktemp -d)
cleanup() { pkill -P $$ 2>/dev/null; sleep 0.3; pkill -9 -P $$ 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
mkdir -p "$work/config/luvarek" "$work/home" "$work/runtime"
chmod 700 "$work/runtime"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/home/.local/share" \
       XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LANG=C \
       LUVAREK_DECORATIONS_DIR="$src/themes/decorations"
conf=$work/config/luvarek/desktop.conf
fail() { echo "FAIL: $*" >&2; echo "--- wm log" >&2; tail -20 "$work/wm.log" >&2; exit 1; }
wait_for() { for _ in $(seq "${3:-80}"); do grep -q -- "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
set_decoration() { # id (empty = built-in)
    printf '[Windows]\nButtonsLeft=true\nTitleHeight=36\nBorder=2\n%s\n[Compositor]\nEnabled=false\n' \
        "${1:+Decoration=$1}" > "$conf"
}
set_decoration aquarelle
"$wm" > "$work/wm.log" 2>&1 &
wait_for "$work/wm.log" LUVAREK_WM_READY || fail "window manager did not start"
"$player" Uno '#b03030' > "$work/uno.log" 2>&1 &
wait_for "$work/uno.log" LUVAREK_TEST_PLAYER_READY || fail "test window"
sleep 1
win=$(xdotool search --name '^Uno$' | head -1)
[[ -n $win ]] || fail "test window not found"
frame=$(xwininfo -id "$win" -tree | awk '/Parent window id/ {print $4}')
[[ -n $frame ]] || fail "no frame"
origin() { xwininfo -id "$frame" | awk '/Absolute upper-left X/ {x=$4} /Absolute upper-left Y/ {y=$4} END {print x, y}'; }
title() { read -r fx fy < <(origin); import -window root -crop "300x36+$fx+$fy" png:- 2>/dev/null | md5sum | cut -c1-32; }
state() { xprop -id "$win" _NET_WM_STATE 2>/dev/null; }
click() { # x inside the title bar, from the frame's left edge
    read -r fx fy < <(origin)
    xdotool mousemove $((fx + $1)) $((fy + 18)); sleep 0.2; xdotool click 1; sleep 0.6
}
maximized() { state | grep -q _NET_WM_STATE_MAXIMIZED_HORZ; }

# 1. Aquarelle: "CNX:T:", buttons 26 px wide, 6 px margin, on the left: close at 19,
#    minimize at 45, maximize at 71. With the built-in geometry (32 px slots), 71 would be
#    minimize: the window would disappear instead of filling the screen.
aquarelle=$(title)
click 71
maximized || fail "Aquarelle: the third slot must maximize (got: $(state))"
click 71
maximized && fail "Aquarelle: the restore button did not restore"

# 2. Live change to Ned (":T:NXC" mirrored to the left, 28 px, 2 px margin): close at 16,
#    maximize at 44, minimize at 72 — no restart.
set_decoration ned
sleep 1.6
ned=$(title)
[[ $ned != "$aquarelle" ]] || fail "Ned was not painted after Windows/Decoration changed"
click 44
maximized || fail "Ned: the second slot must maximize (got: $(state))"
click 44
maximized && fail "Ned: restore"

# 3. A decoration that is not installed: the built-in title bar and geometry (32 px slots:
#    close, maximize, minimize from the left), and a message, never a broken frame.
set_decoration no-such-decoration
sleep 1.6
wait_for "$work/wm.log" 'no-such-decoration' 20 || fail "a missing decoration is not reported"
builtin=$(title)
[[ $builtin != "$ned" && $builtin != "$aquarelle" ]] || fail "the built-in title bar was not painted"
click 48
maximized || fail "built-in: the second slot must maximize (got: $(state))"
click 48
click 80
state | grep -q _NET_WM_STATE_HIDDEN || xprop -id "$win" WM_STATE | grep -qi iconic ||
    fail "built-in: the third slot must minimize (got: $(state))"
grep -q 'using the built-in decoration' "$work/wm.log" || fail "fallback message"
echo "PASS: decorations in the window manager (hit regions, live change, fallback)"
