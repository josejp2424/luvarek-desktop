#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Compare X11 compositors on an isolated Xvfb server: CPU time of the compositor process
# and of the X server (XRender work is executed by the server, so both matter).
#
# Usage: tools/compositor-benchmark.sh <bench-client> <seconds> <label>=<command> [...]
# Example:
#   tools/compositor-benchmark.sh build/luvarek-compositor-bench-client 10 \
#     luvarek="build/luvarek-compositor" picom="picom --backend xrender --config /dev/null"
# Never run this on your real display.
set -euo pipefail
client=${1:?bench client}; seconds=${2:?seconds}; shift 2
ticks=$(getconf CLK_TCK)
cpu(){ awk '{print $14+$15}' "/proc/$1/stat"; }
run_one(){ # label command scenario
  local label=$1 cmd=$2 scenario=$3 display=:$((90 + RANDOM % 9))
  Xvfb "$display" -screen 0 1920x1080x24 -nolisten tcp >/dev/null 2>&1 & local xpid=$!
  sleep 0.6
  DISPLAY=$display bash -c "exec $cmd" >/dev/null 2>&1 & local cpid=$!
  sleep 1.2
  DISPLAY=$display "$client" "$scenario" "$seconds" > /tmp/bench.$$ &
  local bpid=$!
  for _ in $(seq 100); do grep -q BENCH_START /tmp/bench.$$ && break; sleep .05; done
  local c0 x0; c0=$(cpu $cpid); x0=$(cpu $xpid)
  wait $bpid
  local c1 x1; c1=$(cpu $cpid); x1=$(cpu $xpid)
  kill $cpid 2>/dev/null; wait $cpid 2>/dev/null || :; kill $xpid; wait $xpid 2>/dev/null || :
  awk -v l="$label" -v s="$scenario" -v c=$((c1-c0)) -v x=$((x1-x0)) -v t="$ticks" -v sec="$seconds" \
    'BEGIN{printf "%-10s %-7s compositor %6.1f%%  X server %6.1f%%  total %6.1f%%\n", l, s, 100*c/t/sec, 100*x/t/sec, 100*(c+x)/t/sec}'
  rm -f /tmp/bench.$$
}
for scenario in idle typing video drag; do
  for spec in "$@"; do run_one "${spec%%=*}" "${spec#*=}" "$scenario"; done
done
