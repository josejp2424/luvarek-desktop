#!/usr/bin/env bash
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}
log=$(mktemp); pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; rm -f "$log"; }
trap cleanup EXIT
"$engine" --animations --duration 500 >"$log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$log" && break; kill -0 "$pid" || { cat "$log"; exit 1; }; sleep .05; done
grep -q LUVAREK_COMPOSITOR_READY "$log"
"$fixture"
kill -TERM "$pid"; wait "$pid"; pid=''
