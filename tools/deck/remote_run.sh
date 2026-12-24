#!/bin/bash
# Run a test script on the Steam Deck from the PC and fetch its log and snaps (Git Bash).
# Usage: tools/deck/remote_run.sh <name> <script.txt> [extra --flags...]
#   SAVE=1 starts from the package's save_fresh_profile folder (copy of work/saves/fresh_profile).
#   RUN=run_native.sh DEST=forza3-native runs the native Linux build instead of Proton (the
#   native package uses the Proton package's save_fresh_profile and game/).
#   WAIT_TRIES=1 doesn't wait for a busy Deck (else up to 30 minutes, a look every 15 s).
#   MAX_SECONDS=600 the longest a run may take: the Deck itself stops it then ("TIME LIMIT": no result).
#   Lines "OVERLAP <time> <program>": another game or build ran meanwhile, no result. "IN USE": somebody started a game from
#   Steam (its starter is called reaper) or Twisted Metal, so ours was ended at once.
# The run is a transient user service (systemd-run --user), so it survives the SSH session ending
# (setsid nohup does not). Results land in work/runs/<name>.log and work/snaps/<name>/.
set -eu
cd "$(dirname "$0")/../.."
[ -f tools/deck/deck.local ] && . tools/deck/deck.local
DECK="${DECK:-deck@steamdeck}"
DEST="${DEST:-forza3}"
MAX_SECONDS="${MAX_SECONDS:-600}"
WAIT_TRIES="${WAIT_TRIES:-121}"
# A lost connection is noticed within 15 s instead of hanging.
ssh() { command ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 "$@"; }
scp() { command scp -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 "$@"; }
NAME="$1"; SCRIPT="$2"; shift 2
EXTRA=$(printf ' %q' "$@")
SAVE_ENV=""
[ "${SAVE:-}" = "1" ] && SAVE_ENV="-E SAVE=\$HOME/forza3/save_fresh_profile"
case "${SAVE:-}" in /*) SAVE_ENV="-E SAVE=$SAVE";; esac  # or a folder on the Deck
# Before every run: nobody else's game or build on the Deck, and no forza3 either (it may be the owner's). Two games
# at once ran it out of graphics memory (2026-12-21). Waits up to 30 minutes, then gives up (75). By program name
# (15 characters at most), not by command line: a helper script that only mentions a game isn't one.
OTHERS='SuperOdyssey|fifastreet|topspin|knights|graw|[Tt]wisted|reaper|clang|cc1plus|ld[.]lld'
for i in $(seq 1 "$WAIT_TRIES"); do
  running=$(ssh "$DECK" 'ps -eo comm=') || { echo "the Deck can't be asked what runs on it: no run"; exit 75; }
  other=$(echo "$running" | grep -E "^($OTHERS|forza3([.]exe)?\$)" | sort -u | tr '\n' ' ' || true)
  [ -z "$other" ] && break
  case "$other" in *reaper*|*wisted*) echo "THE DECK IS IN USE: no run ($other)"; exit 75;; esac
  [ "$i" -eq "$WAIT_TRIES" ] && { echo "the Deck is busy: $other"; exit 75; }
  [ "$i" -eq 1 ] && echo "waiting for the Deck: $other"
  sleep 15
done
# Leftover wineserver/winedevice/xalia from the previous run in our own prefix keep ~50% of a core busy
# and skew benchmarks: kill only processes whose environment names our prefix (forza3-proton).
ssh "$DECK" 'for p in $(pgrep -u "$(id -u)"); do tr "\0" "\n" 2>/dev/null < /proc/$p/environ | grep -q "^STEAM_COMPAT_DATA_PATH=.*forza3-proton" && kill -9 $p 2>/dev/null; done; sleep 2' || true
rc=0
ssh "$DECK" "trap '' PIPE; t0=\$(date +%s); cd ~/$DEST && rm -rf userdata-$NAME snaps/$NAME && \
  systemd-run --user --unit=fs3-$NAME --collect -p RuntimeMaxSec=$MAX_SECONDS -p TimeoutStopSec=10 --working-directory=\$HOME/$DEST \
    -E DISPLAY=:0 -E XDG_RUNTIME_DIR=/run/user/\$(id -u) $SAVE_ENV ${CACHE_ROOT:+-E CACHE_ROOT=$CACHE_ROOT} ${RUN_ENV:+-E $RUN_ENV} \
    bash -c 'tools/deck/${RUN:-run.sh} $NAME $SCRIPT$EXTRA > runs/$NAME.out 2>&1' >/dev/null && \
  for i in \$(seq 1 $((MAX_SECONDS / 2 + 20))); do systemctl --user is-active -q fs3-$NAME || break; \
    o=\$(ps -eo comm= | grep -E '^($OTHERS)' | sort -u | tr '\\n' ' '); \
    case \"\$o\" in *reaper*|*wisted*) systemctl --user stop fs3-$NAME; echo 'THE DECK IS IN USE: run ended, no result'; break;; esac; \
    [ -n \"\$o\" ] && echo \"OVERLAP \$(date +%T) \$o\"; sleep 2; done; \
  [ \$((\$(date +%s) - t0)) -ge $MAX_SECONDS ] && echo 'TIME LIMIT: stopped after $MAX_SECONDS s, no result'; \
  systemctl --user stop fs3-$NAME 2>/dev/null; \
  cat runs/$NAME.out" || rc=$?
[ "$rc" -eq 255 ] && { echo "the connection to the Deck is lost: no result"; sleep 10; ssh "$DECK" "systemctl --user stop fs3-$NAME"; exit 255; }
mkdir -p work/runs "work/snaps/$NAME"
scp -q "$DECK:$DEST/runs/$NAME.log" "work/runs/$NAME.log" || true
scp -q "$DECK:$DEST/runs/$NAME.mon.txt" "work/runs/$NAME.mon.txt" 2>/dev/null || true
scp -q -r "$DECK:$DEST/snaps/$NAME/." "work/snaps/$NAME/" 2>/dev/null || true
python -c "import glob,os;from PIL import Image;fs=glob.glob('work/snaps/$NAME/*.bmp');[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs];print(f'snaps: {len(fs)}')"
