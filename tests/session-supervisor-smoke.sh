#!/usr/bin/env bash
# Synthetic children only; no real desktop, hardware, or authentication services.
set -euo pipefail
session=$(realpath "${1:?session binary required}")
tmp=$(mktemp -d)
launcher_pid=''
cleanup() {
    if [[ -n $launcher_pid ]]; then kill -TERM "$launcher_pid" 2>/dev/null || :; wait "$launcher_pid" 2>/dev/null || :; fi
    for f in "$tmp"/*.pid; do [[ -f $f ]] && kill -TERM "$(cat "$f")" 2>/dev/null || :; done
    rm -rf "$tmp"
}
trap cleanup EXIT
mkdir -p "$tmp/config/luvarek" "$tmp/home" "$tmp/bin"
cp "$session" "$tmp/bin/luvarek-session"
cat > "$tmp/bin/child" <<'CHILD'
#!/bin/sh
name=${0##*/}
# 0.1.6-dev9: the session applies the default theme once before starting anything.
[ "${1:-}" = --default-theme ] && { echo "already done"; exit 0; }
printf '%s\n' "$$" > "$TEST_ROOT/$name.pid"
printf '%s\n' "$name" >> "$TEST_ROOT/starts"
case "$name" in
  luvarek-wm) echo LUVAREK_WM_READY;;
  luvarek-panel) echo LUVAREK_PANEL_READY;;
esac
# exec avoids an orphan sleep subprocess on termination.
exec sleep 60
CHILD
chmod +x "$tmp/bin/child"
for n in luvarek-wm luvarek-panel rox-filer2-qt luvarek-notifications luvarek-menu luvarek-settingsd; do ln -s child "$tmp/bin/$n"; done
printf '[Desktop]\nExecutable=%s\n' "$tmp/bin/rox-filer2-qt" > "$tmp/config/luvarek/desktop.conf"
env DBUS_SESSION_BUS_ADDRESS="unix:path=$tmp/no-bus" TEST_ROOT="$tmp" HOME="$tmp/home" XDG_CONFIG_HOME="$tmp/config" DISPLAY=:luvarek-test LUVAREK_NO_AUTOSTART=1 LUVAREK_NO_POLKIT=1 "$tmp/bin/luvarek-session" > "$tmp/log" 2>&1 & launcher_pid=$!
await() { for _ in $(seq 1 120); do if "$@"; then return 0; fi; kill -0 "$launcher_pid" 2>/dev/null || break; sleep .1; done; cat "$tmp/log" >&2; return 1; }
started() { [[ -s "$tmp/$1.pid" ]]; }
restarted() { [[ -s "$tmp/$1.pid" && $(cat "$tmp/$1.pid") != "$2" ]]; }
for n in luvarek-wm luvarek-panel rox-filer2-qt luvarek-notifications luvarek-menu luvarek-settingsd; do await started "$n"; done
for n in luvarek-panel rox-filer2-qt luvarek-menu luvarek-settingsd; do old=$(cat "$tmp/$n.pid"); kill -TERM "$old"; await restarted "$n" "$old"; done
kill -0 "$launcher_pid"
kill -TERM "$launcher_pid"; wait "$launcher_pid"; launcher_pid=''
for n in luvarek-wm luvarek-panel rox-filer2-qt luvarek-notifications luvarek-menu luvarek-settingsd; do ! kill -0 "$(cat "$tmp/$n.pid")" 2>/dev/null || exit 1; done
