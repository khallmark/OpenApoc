@echo off
rem Play with the 3D view. In the game, G switches between 3D and Classic.
cd /d "%~dp0"
start "" OpenApoc.exe --Game.Mods=base:live3d --Game.TileRenderer=live3d --Config.Save=0 %*
