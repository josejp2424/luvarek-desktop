#!/usr/bin/env bash
set -euo pipefail
server=$1
export QT_QPA_PLATFORM=offscreen
export XDG_CONFIG_HOME=$(mktemp -d)
"$server" & pid=$!
trap 'kill "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; rm -rf "$XDG_CONFIG_HOME"' EXIT
# gdbus requires the method and parameters as separate arguments.
call() { local method=$1; shift; gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications --method "org.freedesktop.Notifications.$method" "$@"; }
ready=0
for _ in $(seq 1 40); do if call GetCapabilities >/dev/null 2>&1; then ready=1; break; fi; sleep .1; done
[[ $ready == 1 ]]
call GetServerInformation | grep -q 'Luvarek Notifications'
reply=$(call Notify Test 0 '' Title Body '[]' '{}' 0)
id=$(sed -n 's/^(uint32 \([0-9]*\),)$/\1/p' <<<"$reply")
[[ -n $id && $id != 0 ]]
[[ $(call Notify Test "$id" '' Replacement Body '[]' '{}' 0) == "$reply" ]]
call CloseNotification "$id" >/dev/null
# dev25: history and Do Not Disturb for the panel applet.
hist() { local method=$1; shift; gdbus call --session --dest org.freedesktop.Notifications --object-path /org/luvarek/NotificationHistory --method "org.luvarek.NotificationHistory.$method" "$@"; }
h=$(hist History)
grep -q 'Replacement' <<<"$h"
! grep -q '"summary":"Title"' <<<"$h"   # replaced, not duplicated
[[ $(grep -o '"id"' <<<"$h" | wc -l) == 1 ]]
hist SetDoNotDisturb true >/dev/null
[[ $(hist DoNotDisturb) == '(true,)' ]]
call Notify Quiet 0 '' Silenced Body '[]' '{}' 0 >/dev/null
grep -q 'Silenced' <<<"$(hist History)"
grep -q 'DoNotDisturb=true' "$XDG_CONFIG_HOME/luvarek/notifications.conf"
hist SetDoNotDisturb false >/dev/null
hist Clear >/dev/null
[[ $(hist History) == "('[]',)" ]]
echo "PASS: notifications, history and Do Not Disturb"
