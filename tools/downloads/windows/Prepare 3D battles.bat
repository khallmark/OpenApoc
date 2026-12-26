@echo off
rem Once, before the first 3D battle. Asks for your disc image if the game has none yet.
cd /d "%~dp0"
prepare-battles\python\python.exe prepare-battles\prepare_battles.py %*
pause
