#!/bin/sh
# Once, before the first 3D battle. Asks for your disc image if the game has none yet.
cd "$(dirname "$0")/OpenApoc.app/Contents/Resources/prepare-battles" && exec python/bin/python3 -B prepare_battles.py "$@"
