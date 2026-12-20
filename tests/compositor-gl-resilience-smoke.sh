#!/usr/bin/env bash
# Run only on an isolated X server. Client-caused X errors must not cost the GL
# renderer: no XRender fallback, Orbit enabled throughout.
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}
log=$(mktemp); pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; cat "$log"; rm -f "$log"; }
trap cleanup EXIT
"$engine" --backend opengl --orbit --orbit-drag >"$log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$log" && break; kill -0 "$pid" || exit 1; sleep .05; done
grep -q LUVAREK_COMPOSITOR_READY "$log"
if grep -q '^OpenGL unavailable;' "$log"; then exit 77; fi
grep -q '^LUVAREK_COMPOSITOR_BACKEND opengl$' "$log"
"$fixture"
# Note: "! cmd" never trips set -e in bash, so failures are explicit.
if grep -q 'falling back to XRender' "$log"; then echo "GL renderer was lost" >&2; exit 1; fi
if grep -q 'Orbit.*disabled' "$log"; then echo "Orbit was disabled" >&2; exit 1; fi
kill -0 "$pid"
kill -TERM "$pid"; wait "$pid"; pid=''
