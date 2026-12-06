#!/usr/bin/env bash
# Phase 5.3 benchmark: the full controller, baseline vs real-time scheduling,
# on an idle and on a fully loaded QNX target.
#
# Run on the Ubuntu VM with: the QNX target booted, port forwarding set up,
# and the AI worker on the Mac sending commands for the whole run.
# Results (logs + per-cycle CSVs) go to benchmarks/results/<timestamp>/.
set -euo pipefail
cd "$(dirname "$0")/../.."

DURATION="${DURATION:-30}"
[ -n "${QNX_HOST:-}" ] || source ~/qnx800/qnxsdp-env.sh > /dev/null
IP="${QNX_IP:-$(cd ~/qnxvm && mkqnximage --getip)}"
[ -n "$IP" ] || { echo "QNX target not found. Is it running?" >&2; exit 1; }

OUT="benchmarks/results/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"
scp -q build/qnx/qnx/controller/edgepilot_controller build/qnx/qnx/tools/cpu_hog "root@$IP:/tmp/"

# run NAME RT_PRIORITY LOAD(0|1)
run() {
  local name="$1" prio="$2" load="$3" hog=""
  echo "=== $name  (rt-priority=$prio, cpu load=$load, ${DURATION}s) ==="
  if [ "$load" = 1 ]; then
    hog="/tmp/cpu_hog --seconds $((DURATION + 3)) > /dev/null & sleep 1;"
  fi
  # Output goes to a file on QNX first, so a loaded CPU can't lose it.
  ssh "root@$IP" "$hog /tmp/edgepilot_controller --duration $DURATION --rt-priority $prio \
      --csv /tmp/$name.csv > /tmp/$name.log 2>&1; wait; cat /tmp/$name.log" > "$OUT/$name.log"
  grep '^\[sched\]' "$OUT/$name.log" || true
  sed -n '/--- summary ---/,$p' "$OUT/$name.log"
  scp -q "root@$IP:/tmp/$name.csv" "$OUT/"
  echo
  sleep 2
}

run 1-baseline-idle 0  0
run 2-realtime-idle 50 0
run 3-baseline-load 0  1
run 4-realtime-load 50 1

echo "Results saved in $OUT"
