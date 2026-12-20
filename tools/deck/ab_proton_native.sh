#!/bin/bash
# Proton (A) vs native (B) on the Deck, route deck_e21.txt: one warm-up each, then A B A B.
cd "/i/Xbox 360 Recomp/Forza Motorsport 3"
S=tests/input/deck_e21.txt; F="--debug_log_frame_timing=100000"
SAVE=1 bash tools/deck/remote_run.sh dkab_pw $S $F > work/dkab_pw.out 2>&1
SAVE=1 RUN=run_native.sh DEST=forza3-native bash tools/deck/remote_run.sh dkab_nw $S $F > work/dkab_nw.out 2>&1
for i in 1 2; do
  SAVE=1 bash tools/deck/remote_run.sh dkab_a$i $S $F > work/dkab_a$i.out 2>&1
  SAVE=1 RUN=run_native.sh DEST=forza3-native bash tools/deck/remote_run.sh dkab_b$i $S $F > work/dkab_b$i.out 2>&1
done
echo done
