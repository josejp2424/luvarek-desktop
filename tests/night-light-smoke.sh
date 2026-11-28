#!/bin/bash
# dev29: night light changes the gamma ramps and 6500 K puts them back. (under xvfb-run)
set -u
settingsd=$1
command -v xrandr >/dev/null || { echo "SKIP: no xrandr"; exit 0; }
gamma() { xrandr --verbose | grep -m1 -i 'gamma:' | awk '{print $2}'; }
before=$(gamma)
"$settingsd" --night-light 3500 || { echo "FAIL: could not set 3500 K"; exit 1; }
warm=$(gamma)
[ "$warm" != "$before" ] || { echo "FAIL: gamma unchanged ($warm)"; exit 1; }
"$settingsd" --night-light 6500
[ "$(gamma)" = "1.0:1.0:1.0" ] || { echo "FAIL: not neutral again: $(gamma)"; exit 1; }
echo "night light: $before -> $warm -> $(gamma)"
