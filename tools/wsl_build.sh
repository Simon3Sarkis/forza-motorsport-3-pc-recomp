#!/bin/bash
# Linux build in WSL (/root/forza3) and the Deck package, under the same rules as _shared/light_build.sh: one build at a
# time (build.lock), not while a quiet lock or a timing run is up, 30 minutes of waiting behind an open FIFA Street 3 /
# Mario Odyssey, then 4 jobs at the lowest priority. Git Bash, in the background: bash tools/wsl_build.sh
cd "$(dirname "$0")/.." || exit 2
L="/f/Xbox 360 Recomps/_shared/locks"; B="$L/build.lock"; T0=$(date +%s)
busy() {
  ls "$L"/quiet-*.lock >/dev/null 2>&1 && return 0
  [ -e "$L/timing.lock" ] && return 0
  [ $(( $(date +%s) - T0 )) -gt 1800 ] && return 1
  tasklist //FO CSV //NH 2>/dev/null | grep -i -q -E '"(SuperOdysseyRecomp|fifastreet3)[^"]*\.exe"'
}
while :; do
  if ! busy && ( set -o noclobber; echo "Forza3 Linux $$ $(date +%d_%H:%M)" > "$B" ) 2>/dev/null; then break; fi
  [ $(( $(date +%s) - T0 )) -gt 5400 ] && { echo "gave up waiting"; exit 75; }
  sleep 20
done
trap 'rm -f "$B"' EXIT INT TERM
echo "build start $(date +%T)"
export MSYS_NO_PATHCONV=1
wsl -d Ubuntu-24.04 -u root -- bash -c 'set -e
  bash "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/tools/wsl_sync.sh"
  cd /root/forza3
  nice -n 19 cmake --build out/build/linux-amd64-relwithdebinfo --parallel 4
  bash tools/make_deck_package_linux.sh
  mkdir -p "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/dist/forza3-deck-linux"
  cp -r dist/forza3-deck-linux/. "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/dist/forza3-deck-linux/"'
rc=$?; echo "build end $(date +%T) rc=$rc"; exit $rc
