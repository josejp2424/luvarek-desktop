#!/usr/bin/env bash
# Isolated X server only. Partial composition and full-screen unredirection (XRender default).
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}; mode=${3:-damage}
log=$(mktemp); pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; cat "$log"; rm -f "$log"; }
trap cleanup EXIT
args=(); [[ $mode == unredirect ]] || args+=(--no-unredirect)
[[ $mode != frames ]] || args+=(--opacity 0.90)
"$engine" "${args[@]}" >"$log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$log" && break; kill -0 "$pid" || exit 1; sleep .05; done
grep -q '^LUVAREK_COMPOSITOR_BACKEND xrender$' "$log"
"$fixture" "$mode"
if [[ $mode == unredirect ]]; then
  # Two unredirections and at least two returns to composition ("! grep" never trips set -e).
  [[ $(grep -c '^LUVAREK_COMPOSITOR_UNREDIRECTED$' "$log") -ge 2 ]] || { echo "full-screen window was not unredirected twice" >&2; exit 1; }
  [[ $(grep -c '^LUVAREK_COMPOSITOR_REDIRECTED$' "$log") -ge 2 ]] || { echo "composition did not resume" >&2; exit 1; }
fi
kill -0 "$pid"
kill -TERM "$pid"; wait "$pid"; pid=''
