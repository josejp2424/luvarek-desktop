#!/usr/bin/env bash
set -euo pipefail
engine=${1:?engine}; fixture=${2:?fixture}; mode=${3:-drag}; sandbox=$(mktemp -d); log=$sandbox/compositor.log; pid=''
cleanup(){ if [[ -n $pid ]]; then kill -TERM "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi; if [[ -f $log ]]; then cat "$log"; fi; rm -rf -- "$sandbox"; }
trap cleanup EXIT
# Xvfb isolates the X server, not Qt's settings. The root-pixmap fixture must
# never pick up the real desktop wallpaper via ROX-Filer2-Qt QSettings.
# Preserve DISPLAY and the XAUTHORITY set by xvfb-run.
export HOME="$sandbox/home"
export XDG_CONFIG_HOME="$sandbox/config"
export XDG_CONFIG_DIRS="$sandbox/config-system"
mkdir -p "$HOME" "$XDG_CONFIG_HOME" "$XDG_CONFIG_DIRS"
args=(--backend opengl --orbit --orbit-duration 150); [[ $mode == off ]] || args+=(--orbit-drag)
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
