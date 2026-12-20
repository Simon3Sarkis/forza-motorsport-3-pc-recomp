#!/bin/bash
cd "/i/Xbox 360 Recomp/Forza Motorsport 3"
S=tests/input/deck_e21.txt; F="--debug_log_frame_timing=100000"
for i in 1 2; do
  SAVE=1 RUN=run_native.sh DEST=forza3-native bash tools/deck/remote_run.sh t0_a$i $S $F --gpu_batch_type0_writes=false > work/t0_a$i.out 2>&1
  SAVE=1 RUN=run_native.sh DEST=forza3-native bash tools/deck/remote_run.sh t0_b$i $S $F --gpu_batch_type0_writes=true > work/t0_b$i.out 2>&1
done
echo done
