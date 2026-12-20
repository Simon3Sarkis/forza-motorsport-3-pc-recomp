#!/bin/bash
# On the Deck: profile the running native game with perf for a while once its newest log shows
# "phase: <phase>" (no ptrace needed: perf_event_paranoid 2 allows user-space sampling of your own process).
#   tools/deck/perf_phase.sh <out.perf> [phase] [seconds] [delay_s]
OUT="$1"; PH="${2:-race}"; SECS="${3:-20}"; DELAY="${4:-5}"
cd "$(dirname "$0")/../.." || exit 1
START=$(date +%s)
for i in $(seq 1 400); do
  L=$(ls -1t logs/*.log 2>/dev/null | head -1)
  [ -n "$L" ] && [ "$(stat -c %Y "$L")" -ge "$START" ] && grep -q "phase: $PH" "$L" && break
  sleep 1
done
sleep "$DELAY"
P=$(pgrep -x forza3 | head -1)
[ -n "$P" ] || { echo "game not running"; exit 1; }
perf record -q -F 999 -g -p "$P" -o "$OUT" -- sleep "$SECS" 2>&1 | tail -2
echo "perf: $OUT"
