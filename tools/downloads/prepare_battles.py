"""Prepare the 3D battles of a downloaded game from the player's own X-COM: Apocalypse disc.

  prepare_battles.py [cd.iso]

A download can't contain these files, because they hold art from the original game. They go to
the player's own settings folder, where live3d/battle.cpp looks for them. This takes a few
minutes and about 2 GB. Without a disc image as argument, it uses the one the game uses, or asks.
tools/downloads/kit.sh packs this script with Python, Node and everything it needs.
"""

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
NEEDS = 2 << 30


def settings() -> Path:
    """The folder that SDL_GetPrefPath("OpenApoc", "OpenApoc") returns."""
    if sys.platform == 'win32':
        base = Path(os.environ['APPDATA'])
    elif sys.platform == 'darwin':
        base = Path.home() / 'Library/Application Support'
    else:
        base = Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share')
    return base / 'OpenApoc/OpenApoc'


def used_by_game() -> Path | None:
    for folder in (Path.cwd(), HERE.parent, settings(), settings().parent):
        for file in folder.glob('OpenApoc_settings.conf'):
            found = re.search(r'^\s*(?:Framework\.)?CD\s*=\s*(.+?)\s*$', file.read_text(errors='replace'), re.M)
            if found and (folder / found[1]).is_file():
                return folder / found[1]
    return None


def ask() -> Path | None:
    try:
        from tkinter import Tk, filedialog
        root = Tk()
        root.withdraw()
        name = filedialog.askopenfilename(title='Choose your X-COM: Apocalypse disc image (cd.iso)')
        root.destroy()
    except Exception:  # No display, or no Tk on this system.
        return None
    return Path(name) if name else None


def main() -> int:
    cd = Path(sys.argv[1]) if len(sys.argv) > 1 else used_by_game() or ask()
    if not cd or not cd.is_file():
        print('No disc image. Run this again with the path of your cd.iso.')
        return 2
    out, fresh = settings() / 'live3d-battle', settings() / 'live3d-battle.new'
    out.parent.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(fresh, ignore_errors=True)
    if shutil.disk_usage(out.parent).free < NEEDS:
        print(f'This needs 2 GB of free space on the disk of {out.parent}.')
        return 3
    print(f'Preparing 3D battles from {cd}. This takes a few minutes.', flush=True)
    path = f"{HERE / 'bin'}{os.pathsep}{os.environ.get('PATH', '')}"
    try:
        subprocess.run([sys.executable, HERE / 'tools/bake_battle3d.py', cd.resolve(), fresh],
                       check=True, env={**os.environ, 'PATH': path, 'PYTHONUTF8': '1', 'PYTHONDONTWRITEBYTECODE': '1'})
    except subprocess.CalledProcessError:
        shutil.rmtree(fresh, ignore_errors=True)
        print('That did not work. Is this an image of the X-COM: Apocalypse disc? 3D battles stay off.')
        return 1
    shutil.rmtree(out, ignore_errors=True)
    fresh.rename(out)
    print(f'Done. 3D battles are ready in {out}.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
