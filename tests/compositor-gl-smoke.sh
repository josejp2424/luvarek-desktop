#!/usr/bin/env bash
# Run only on an isolated X server. Verify the actual backend, not just pixels.
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}; expected=${3:?backend}; mode=${4:-normal}
log=$(mktemp); pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; cat "$log"; rm -f "$log"; }
trap cleanup EXIT
args=(--backend opengl); [[ $mode != motion ]] || args+=(--animations --duration 500)
if [[ $mode == elastic || $mode == elastic-off ]]; then
  args+=(--no-shadow --radius 0 --no-unredirect)
  [[ $mode != elastic ]] || args+=(--elastic --elastic-strength 150)
fi
if [[ $mode == aura || $mode == aura-off ]]; then
  args+=(--no-shadow --radius 0 --no-unredirect)
  [[ $mode != aura ]] || args+=(--aura --aura-strength 100)
fi
if [[ $mode == frost || $mode == frost-off ]]; then
  args+=(--no-shadow --radius 0 --no-unredirect)
  [[ $mode != frost ]] || args+=(--frost --frost-radius 16 --frost-strength 100 --frost-opacity 100 --frost-shell-opacity 80)
fi
if [[ $mode == dust-* ]]; then
  args+=(--no-shadow --radius 0 --no-unredirect)
  [[ $mode == dust-off ]] || args+=(--dust --dust-style "${mode#dust-}" --dust-duration 1000)
fi
"$engine" "${args[@]}" >"$log" 2>&1 & pid=$!
for i in $(seq 1 100); do grep -q LUVAREK_COMPOSITOR_READY "$log" && break; kill -0 "$pid" || exit 1; sleep .05; done
grep -q LUVAREK_COMPOSITOR_READY "$log"
if [[ $expected == opengl ]] && grep -q '^LUVAREK_COMPOSITOR_BACKEND xrender$' "$log"; then
  # Lack of GLX capability is an environmental limitation, not a passed GL test.
  if grep -q '^OpenGL unavailable;' "$log"; then exit 77; fi
fi
grep -q "^LUVAREK_COMPOSITOR_BACKEND $expected$" "$log"
if [[ $mode == shader ]]; then
  grep -q '^LUVAREK_GL_PIPELINE glsl$' "$log"
  "$fixture" --shader
elif [[ $mode == elastic || $mode == elastic-off || $mode == aura || $mode == aura-off || $mode == dust-* || $mode == frost || $mode == frost-off ]]; then
  grep -q '^LUVAREK_GL_PIPELINE glsl$' "$log" || exit 77
  "$fixture" "--$mode"
elif [[ $mode == fixed ]]; then
  grep -q '^LUVAREK_GL_PIPELINE fixed$' "$log"
  "$fixture"
else
  "$fixture"
fi
# "! grep" never trips set -e in bash; fail explicitly.
if [[ $expected == opengl ]] && grep -q 'falling back to XRender' "$log"; then exit 1; fi
kill -TERM "$pid"; wait "$pid"; pid=''
