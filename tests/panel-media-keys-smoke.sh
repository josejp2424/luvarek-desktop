#!/usr/bin/env bash
# The panel grabs the volume keys and changes the default sink's volume through
# pactl. Needs Xvfb (run by xvfb-run), pulseaudio, pactl, xdotool and dbus-launch.
set -euo pipefail
panel=$1 menu=$2
tmp=$(mktemp -d)
export HOME=$tmp XDG_CONFIG_HOME=$tmp/c XDG_CACHE_HOME=$tmp/k XDG_RUNTIME_DIR=$tmp/r LUVAREK_MENU_DATA=$menu LUVAREK_PANEL_TRACE=1
mkdir -p "$XDG_CONFIG_HOME/luvarek" "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
eval "$(dbus-launch --sh-syntax)"
pids=()
cleanup() { kill "${pids[@]}" 2>/dev/null || :; kill "$DBUS_SESSION_BUS_PID" 2>/dev/null || :; rm -rf "$tmp"; }
trap cleanup EXIT
pulseaudio -n --daemonize=no --exit-idle-time=-1 --load="module-null-sink sink_name=test" --load=module-native-protocol-unix >/dev/null 2>&1 & pids+=($!)
for _ in $(seq 1 50); do pactl info >/dev/null 2>&1 && break; sleep .1; done
pactl set-default-sink test
pactl set-sink-volume test 40%
"$panel" > "$tmp/panel.log" 2>&1 & pids+=($!)
for _ in $(seq 1 50); do grep -q LUVAREK_PANEL_MEDIA_KEYS "$tmp/panel.log" && break; sleep .1; done
grep -q 'LUVAREK_PANEL_MEDIA_KEYS [1-9]' "$tmp/panel.log"
sleep 1 # the volume applet's first pactl query
vol() { pactl get-sink-volume test | grep -o '[0-9]*%' | head -1; }
xdotool key XF86AudioRaiseVolume; sleep .6
[[ $(vol) == 45% ]] || { echo "after raise: $(vol)"; exit 1; }
xdotool key XF86AudioLowerVolume XF86AudioLowerVolume; sleep .6
[[ $(vol) == 35% ]] || { echo "after lower: $(vol)"; exit 1; }
xdotool key XF86AudioMute; sleep .6
pactl get-sink-mute test | grep -q yes
# dev26: the mouse wheel over the volume icon raises and lowers it too.
xdotool key XF86AudioMute; sleep .6   # unmute
pactl set-sink-volume test 50%; sleep 1
at=$(grep LUVAREK_PANEL_VOLUME_AT "$tmp/panel.log" | tail -1 | cut -d' ' -f2-)
[[ -n $at ]] || { echo "no volume applet position"; exit 1; }
xdotool mousemove $at click 4; sleep .6
[[ $(vol) == 55% ]] || { echo "after wheel up: $(vol)"; exit 1; }
xdotool click 5 click 5; sleep .6
[[ $(vol) == 45% ]] || { echo "after wheel down: $(vol)"; exit 1; }
# Fast consecutive steps must not be lost to stale asynchronous pactl queries.
xdotool click --repeat 6 --delay 10 4; sleep .8
[[ $(vol) == 75% ]] || { echo "after rapid wheel up: $(vol)"; exit 1; }
xdotool click --repeat 6 --delay 10 5; sleep .8
[[ $(vol) == 45% ]] || { echo "after rapid wheel down: $(vol)"; exit 1; }
# dev26: keyboard layout indicator follows setxkbmap and XKB group changes.
setxkbmap -layout es,us -option grp:alt_shift_toggle; sleep .8
grep -q 'LUVAREK_PANEL_KEYBOARD es,us 0' "$tmp/panel.log"
xdotool key ISO_Next_Group; sleep .6
grep -q 'LUVAREK_PANEL_KEYBOARD es,us 1' "$tmp/panel.log"
echo "PASS: media keys, mouse wheel and keyboard layout indicator"
