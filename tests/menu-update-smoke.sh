#!/usr/bin/env bash
# "luvarek-menu --update" rebuilds the running menu without opening it, and the stamp
# touched by the APT hook does the same. Needs Xvfb (xvfb-run) and xdotool.
set -euo pipefail
menu=$1 resources=$2
tmp=$(mktemp -d)
export HOME=$tmp XDG_CONFIG_HOME=$tmp/c XDG_CACHE_HOME=$tmp/k XDG_DATA_HOME=$tmp/d LUVAREK_MENU_DATA=$resources
export LUVAREK_MENU_SOCKET=$tmp/menu.sock LUVAREK_MENU_STAMP=$tmp/menu-update QT_QPA_PLATFORM=xcb
pids=(); cleanup() { kill "${pids[@]}" 2>/dev/null || :; rm -rf "$tmp"; }; trap cleanup EXIT
# Outside a session (APT runs as root without LUVAREK_MENU_SOCKET) it only touches the stamp.
LUVAREK_MENU_SOCKET= "$menu" --update
[[ -s $tmp/menu-update ]]
xml=$tmp/k/luvarek/essora-menu.xml
"$menu" --service >/dev/null 2>&1 & pids+=($!)
for _ in $(seq 1 50); do [[ -s $xml ]] && break; sleep .1; done
[[ -s $xml ]]
stamp() { stat -c %Y.%N "$xml" 2>/dev/null || stat -c %Y "$xml"; }
# Inside the session: rebuild now, no window.
mkdir -p "$tmp/d/applications"
before=$(stamp); sleep 1.1
"$menu" --update
for _ in $(seq 1 30); do [[ $(stamp) != "$before" ]] && break; sleep .1; done
[[ $(stamp) != "$before" ]] || { echo "--update did not rebuild"; exit 1; }
! xdotool search --onlyvisible --class luvarek-menu >/dev/null 2>&1 || { echo "--update opened the menu"; exit 1; }
# The APT hook's stamp (root, no session): the running menu rebuilds too.
before=$(stamp); sleep 1.1
LUVAREK_MENU_SOCKET= "$menu" --update
for _ in $(seq 1 40); do [[ $(stamp) != "$before" ]] && break; sleep .1; done
[[ $(stamp) != "$before" ]] || { echo "stamp did not rebuild"; exit 1; }
echo "PASS: menu --update and the APT stamp rebuild without opening the menu"
