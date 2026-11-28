#!/bin/bash
# dev28: a saved screen profile is applied by luvarek-settingsd on a real (nested) X server
# with RandR modes and rotation. Usage: display-xephyr-smoke.sh luvarek-settingsd  (under xvfb-run)
set -u
settingsd=$1
command -v Xephyr >/dev/null && command -v xrandr >/dev/null || { echo "SKIP: Xephyr or xrandr missing"; exit 0; }
tmp=$(mktemp -d)
export HOME=$tmp XDG_CONFIG_HOME=$tmp/.config XDG_RUNTIME_DIR=$tmp
fail() { echo "FAIL: $*" >&2; kill "$xp" 2>/dev/null; rm -rf "$tmp"; exit 1; }
for n in $(seq 70 99); do [ -e /tmp/.X11-unix/X$n ] || { disp=:$n; break; }; done
Xephyr "$disp" -screen 1024x768 >"$tmp/xephyr.log" 2>&1 & xp=$!
for i in $(seq 50); do DISPLAY=$disp xrandr >/dev/null 2>&1 && break; sleep 0.1; done
export DISPLAY=$disp
list=$("$settingsd" --list-displays 2>/dev/null) || fail "--list-displays"
key=$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["key"])' "$list")
out=$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["outputs"][0]["name"])' "$list")
[ -n "$key" ] && [ -n "$out" ] || fail "no screens listed: $list"
mkdir -p "$XDG_CONFIG_HOME/luvarek"
cat > "$XDG_CONFIG_HOME/luvarek/displays.json" <<JSON
{"version":1,"profiles":{"$key":{"outputs":[{"name":"$out","id":"","enabled":true,"primary":true,
 "width":800,"height":600,"refresh":0,"x":0,"y":0,"rotation":"left"}]}}}
JSON
what=$("$settingsd" --apply-displays 2>&1) || fail "--apply-displays: $what"
case $what in "profile $key"*) ;; *) fail "profile not applied: $what" ;; esac
state=$(xrandr | grep "^$out connected")
case $state in *600x800+0+0*left*) ;; *) fail "xrandr shows: $state" ;; esac
again=$("$settingsd" --apply-displays 2>&1)
[ "$again" = "nothing to change" ] || fail "second run changed something: $again"
kill "$xp"; wait "$xp" 2>/dev/null; rm -rf "$tmp"
echo "display profile applied on Xephyr: $state"
