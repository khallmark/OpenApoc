#!/bin/sh
# Play with the 3D view. In the game, G switches between 3D and Classic.
cd "$(dirname "$0")" && exec OpenApoc.app/Contents/MacOS/OpenApoc --Game.Mods=base:live3d --Game.TileRenderer=live3d --Config.Save=0 "$@"
