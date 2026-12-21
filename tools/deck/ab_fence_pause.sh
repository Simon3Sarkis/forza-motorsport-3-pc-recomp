#!/bin/bash
# Deck A/B of forza3_fence_wait_pause_us (the render thread's GPU wait) on the shipped defaults: stock spin (-1),
# yield (0), sleep 100 us and 150 us. Two rounds, the second in reverse order, so heat and draws even out.
# The native package on the Deck (~/forza3-native, final3 or later) has the switch: no new build needed.
# Take the shared deck.lock first; about 8 x 4 minutes. Usage: bash tools/deck/ab_fence_pause.sh [name prefix]
#
# Read: same FPS and share of seconds at 60 as stock, fewer watts -> make it the Linux default. Top Spin 3's own
# wait saved 2 W at 100 us and lost frames at 250 us. One earlier pair here (fp1, 50 us) showed no change.
# Before quoting a number, look at each run's snaps: the race must be on screen, not a menu.
cd "$(dirname "$0")/../.." || exit 1
P="${1:-fpause}"
RUNS=()
one() {  # <label> <microseconds>
  SAVE=1 RUN=run_native.sh DEST=forza3-native bash tools/deck/remote_run.sh "$P"_$1 tests/input/deck_e21.txt \
    --debug_log_frame_timing=100000 --forza3_fence_wait_pause_us=$2 > "work/${P}_$1.out" 2>&1 || echo "$1 failed: work/${P}_$1.out"
  RUNS+=("${P}_$1")
}
one spin1 -1; one yield1 0; one s100_1 100; one s150_1 150
one s150_2 150; one s100_2 100; one yield2 0; one spin2 -1
python tools/deck/race_stats.py "${RUNS[@]}"
