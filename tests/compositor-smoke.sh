#!/usr/bin/env bash
# Requires xvfb-run; never run on the real user display.
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}
tmp=$(mktemp -d); pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; rm -rf "$tmp"; }
trap cleanup EXIT
"$engine" > "$tmp/log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$tmp/log" && break; kill -0 "$pid" || { cat "$tmp/log"; exit 1; }; sleep .05; done
grep -q LUVAREK_COMPOSITOR_READY "$tmp/log"
"$fixture"
rc=0; "$engine" || rc=$?; [[ $rc == 2 ]]
kill -TERM "$pid"; wait "$pid"; pid=''
"$engine" --no-shadow > "$tmp/log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$tmp/log" && break; kill -0 "$pid" || exit 1; sleep .05; done
grep -q LUVAREK_COMPOSITOR_READY "$tmp/log"
kill -TERM "$pid"; wait "$pid"; pid=''
