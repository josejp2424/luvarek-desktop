#!/usr/bin/env bash
# The old CLI must open the configuration GUI, not the structural editor.
set -euo pipefail
panel=$1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$panel" "$work/luvarek-panel"
export LUVAREK_ROUTE_RESULT="$work/args"
cat > "$work/luvarek-config" <<'MOCK'
#!/bin/sh
printf '%s\n' "$@" > "$LUVAREK_ROUTE_RESULT"
MOCK
chmod +x "$work/luvarek-config"
QT_QPA_PLATFORM=offscreen "$work/luvarek-panel" --edit
for _ in $(seq 1 50); do [[ -f "$work/args" ]] && break; sleep .1; done
[[ $(cat "$work/args") == $'--page\npanel' ]]
echo 'PASS: old panel edit invocation routes to Config'
