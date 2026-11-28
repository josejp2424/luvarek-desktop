#!/usr/bin/env bash
# luvarek-settingsd: xss-lock with the locker, X screensaver timeout, keyboard
# layouts from session.conf, org.freedesktop.ScreenSaver inhibition, --lock.
# Needs Xvfb (run by xvfb-run), dbus-launch, xss-lock, i3lock, setxkbmap, xset.
set -euo pipefail
daemon=$1
tmp=$(mktemp -d)
export HOME=$tmp XDG_CONFIG_HOME=$tmp/c
mkdir -p "$XDG_CONFIG_HOME/luvarek"
printf '[Lock]\nEnabled=true\nMinutes=7\n' > "$XDG_CONFIG_HOME/luvarek/session.conf"
eval "$(dbus-launch --sh-syntax)"
pids=()
cleanup() { kill "${pids[@]}" 2>/dev/null || :; pkill -f "i3lock --nofork" 2>/dev/null || :; kill "$DBUS_SESSION_BUS_PID" 2>/dev/null || :; rm -rf "$tmp"; }
trap cleanup EXIT
"$daemon" > "$tmp/d.log" 2>&1 & pids+=($!)
for _ in $(seq 1 50); do "$daemon" --status >/dev/null 2>&1 && break; sleep .1; done
sleep .5
status=$("$daemon" --status)
echo "$status"
grep -q 'locker=i3lock' <<<"$status"
grep -q 'xss-lock=running' <<<"$status"
pgrep -f 'xss-lock -- .*--run-locker' >/dev/null
xset q | grep -q 'timeout:  420'
# A second instance exits at once.
timeout 5 "$daemon"
# Keyboard layouts are applied when session.conf changes.
printf '[Lock]\nEnabled=true\nMinutes=7\n[Keyboard]\nLayouts=es,us\nSwitch=grp:alt_shift_toggle\n' > "$XDG_CONFIG_HOME/luvarek/session.conf"
for _ in $(seq 1 30); do setxkbmap -query | grep -q 'layout: *es,us' && break; sleep .1; done
setxkbmap -query | grep -q 'layout: *es,us'
setxkbmap -query | grep -q 'grp:alt_shift_toggle'
# Inhibition lasts while the caller is connected: gdbus exits at once, so it is dropped.
gdbus call --session --dest org.freedesktop.ScreenSaver --object-path /org/freedesktop/ScreenSaver \
  --method org.freedesktop.ScreenSaver.Inhibit test video >/dev/null
sleep .5
grep -q 'inhibitors=0' <<<"$("$daemon" --status)"
# --lock: xss-lock starts the locker.
"$daemon" --lock
for _ in $(seq 1 30); do pgrep -f 'i3lock --nofork' >/dev/null && break; sleep .1; done
pgrep -f 'i3lock --nofork' >/dev/null
echo "PASS: settingsd lock, keyboard and inhibition"
