#!/usr/bin/env bash
# Isolated X server only.
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}; mode=${3:-orbit}
log=$(mktemp); pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; cat "$log"; rm -f "$log"; }
trap cleanup EXIT
args=(--backend opengl); [[ $mode == off ]] || args+=(--orbit --orbit-duration 700)
# The fixture's workspaces are solid full-screen windows and it reads the overlay:
# keep them composited in the modes without Orbit (Orbit itself never unredirects).
[[ $mode != off && $mode != fallback ]] || args+=(--no-unredirect)
[[ $mode != both ]] || args+=(--orbit-drag)
"$engine" "${args[@]}" >"$log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$log" && break; kill -0 "$pid" || exit 1; sleep .05; done
grep -q LUVAREK_COMPOSITOR_READY "$log"
if [[ $mode == fallback ]]; then grep -q '^LUVAREK_COMPOSITOR_BACKEND xrender$' "$log"; "$fixture" plain
else
  if grep -q '^OpenGL unavailable;' "$log"; then exit 77; fi
  grep -q '^LUVAREK_COMPOSITOR_BACKEND opengl$' "$log"
  if [[ $mode == off ]]; then "$fixture" plain; else "$fixture"; fi
  if grep -q 'falling back to XRender' "$log"; then exit 1; fi  # "! grep" never trips set -e
fi
kill -TERM "$pid"; wait "$pid"; pid=''
