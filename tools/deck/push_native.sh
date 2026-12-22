#!/bin/bash
# Copy the native Linux package (dist/forza3-deck-linux, tools/wsl_build.sh) to the Deck's ~/forza3-native, under
# _shared/locks/deck.lock and only while no game runs there. The old binaries stay in prev/; the Deck's own forza3.toml,
# cache, saves and runs are left alone. Git Bash: bash tools/deck/push_native.sh
cd "$(dirname "$0")/../.." || exit 2
. tools/deck/deck.local
P=dist/forza3-deck-linux; DEST=forza3-native; D="/f/Xbox 360 Recomps/_shared/locks/deck.lock"
for i in $(seq 1 1440); do
  if ( set -o noclobber; echo "Forza3 copying a build, pid $$ $(date +%d_%H:%M), 2 min" > "$D" ) 2>/dev/null; then
    ssh -o BatchMode=yes "$DECK" 'ps -eo comm=' | grep -q -E '^(SuperOdyssey|fifastreet|forza3|topspin|knights|graw)' || break
    rm -f "$D"  # a game runs without the lock: wait for it
  fi
  [ "$i" -eq 1440 ] && { echo "the Deck stayed busy"; exit 75; }
  sleep 10
done
trap 'rm -f "$D"' EXIT INT TERM
set -e
ssh "$DECK" "mkdir -p ~/$DEST/new ~/$DEST/prev"
scp -q "$P/forza3" "$P"/*.so "$DECK:$DEST/new/"
scp -q "$P"/tools/deck/*.sh "$DECK:$DEST/tools/deck/"
scp -q -r "$P/tests/input" "$DECK:$DEST/tests/"
want=$(cd "$P" && sha256sum forza3 *.so | cut -c1-64 | sort | tr '\n' ' ')
got=$(ssh "$DECK" "cd ~/$DEST/new && sha256sum forza3 *.so | cut -c1-64 | sort | tr '\n' ' '")
[ "$want" = "$got" ] || { echo "the copy differs; the Deck keeps its old build"; exit 1; }
ssh "$DECK" "cd ~/$DEST && cp -p forza3 *.so prev/ && chmod +x new/* tools/deck/*.sh && mv new/* . && rmdir new"
echo "copied $(date +%T)"
