#!/bin/bash
# Usage (from Windows): wsl -d Ubuntu-24.04 -u root -- bash "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/tools/wsl_sync.sh"
# No disc images, game files, work, builds or dist are copied.
# Sync the Forza 3 checkout into the WSL build tree (no game files, work, builds or dist).
# BY_CONTENT=1: compare contents, not times, and give changed files the time of now, so that a build that was cut off compiles them again.
set -eu
SRC="$(cd "$(dirname "$0")/.." && pwd)/"
DST=/root/forza3/
mkdir -p "$DST"
rsync $([ -n "${BY_CONTENT:-}" ] && echo "-rlpgoD --checksum" || echo -a) --delete --exclude '/game' --exclude '/work/' --exclude '/out/' --exclude '/dist/' \
  --exclude '/third_party/rexglue-sdk/out/' --exclude '*.xlsx' --exclude '*.iso' --exclude '/disc2/' --exclude '/Xenia Canary/' --exclude '.git/' "$SRC" "$DST"
df -h /root | tail -1
du -sh "$DST"
