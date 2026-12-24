#!/bin/bash
# Instead of the game when tools/deck/turn.py tries its stops: does nothing for two minutes.
cd "$(dirname "$0")/../.." || exit 1
echo "idle $1: $(date +%T)"
sleep 120
echo "exit 0 at $(date +%T)"
