#!/bin/bash
# Linux build in WSL (/root/forza3) and the Deck package, under the same rules as _shared/light_build.sh: one build at a
# time (build.lock), not while a quiet lock or a timing run is up, 30 minutes of waiting behind an open FIFA Street 3 /
# Mario Odyssey, then 4 jobs at the lowest priority.
# game_run.ps1 -Timing can't see compilers inside WSL, so the build is frozen while timing.lock is there. Git Bash, in the background: bash tools/wsl_build.sh
cd "$(dirname "$0")/.." || exit 2
L="/f/Xbox 360 Recomps/_shared/locks"; B="$L/build.lock"; T0=$(date +%s)
busy() {
  bash "/f/Xbox 360 Recomps/_shared/quiet.sh" "Forza Motorsport 3" && return 0  # as light_build.sh: a quiet lock, but for a build window
  [ -e "$L/timing.lock" ] && return 0
  [ $(( $(date +%s) - T0 )) -gt 1800 ] && return 1
  tasklist //FO CSV //NH 2>/dev/null | grep -i -q -E '"(SuperOdysseyRecomp|fifastreet3)[^"]*\.exe"' &&
    powershell -NoProfile -ExecutionPolicy Bypass -File "F:\\Xbox 360 Recomps\\_shared\\other_game.ps1" >/dev/null  # 0 = one really runs
}
while :; do
  if ! busy && ( set -o noclobber; echo "Forza3 Linux $$ $(date +%d_%H:%M)" > "$B" ) 2>/dev/null; then break; fi
  [ $(( $(date +%s) - T0 )) -gt ${MAXWAIT:-5400} ] && { echo "gave up waiting"; exit 75; }
  sleep 20
done
trap 'rm -f "$B"' EXIT INT TERM
echo "build start $(date +%T)"
export MSYS_NO_PATHCONV=1
in_wsl() { wsl -d Ubuntu-24.04 -u root --exec bash -c "$1" < /dev/null; }
# A session of its own, so that only this build's processes are frozen (signals go to that session id).
wsl -d Ubuntu-24.04 -u root --exec setsid --wait bash -c 'set -e
  echo $$ > /run/forza3_build.sid
  bash "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/tools/wsl_sync.sh"
  cd /root/forza3
  nice -n 19 cmake --build out/build/linux-amd64-relwithdebinfo --parallel 4
  bash tools/make_deck_package_linux.sh
  mkdir -p "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/dist/forza3-deck-linux"
  cp -r dist/forza3-deck-linux/. "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/dist/forza3-deck-linux/"' < /dev/null &
W=$!; frozen=""
trap 'in_wsl "pkill -KILL -s \$(cat /run/forza3_build.sid)"; rm -f "$B"; exit 130' INT TERM
while kill -0 $W 2>/dev/null; do
  if [ -e "$L/timing.lock" ]; then
    [ -z "$frozen" ] && in_wsl 'pkill -STOP -s $(cat /run/forza3_build.sid)' && frozen=1 && echo "$(date +%T) frozen: a timing run"
  elif [ -n "$frozen" ]; then
    in_wsl 'pkill -CONT -s $(cat /run/forza3_build.sid)' && frozen="" && echo "$(date +%T) goes on"
  fi
  sleep 3
done
wait $W; rc=$?; echo "build end $(date +%T) rc=$rc"; exit $rc
