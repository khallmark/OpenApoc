#!/usr/bin/env bash
# Pack prepare_battles.py with its own Python and Node, so that a player needs neither.
#
#   tools/downloads/kit.sh FOLDER
#
# Needs uv and node on the PATH. Run it on the system the kit is for.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
rm -rf "$1"
mkdir -p "$1/bin" "$1/tools"
kit="$(cd "$1" && pwd)"

UV_PYTHON_INSTALL_DIR="$kit/.python" uv python install --no-bin 3.12
# uv also leaves a link for the minor version. Take the real folder.
mv "$(find "$kit/.python" -maxdepth 1 -type d -name 'cpython-3.12.*')" "$kit/python"
rm -rf "$kit/.python"
python="$kit/python/bin/python3"
[[ -x "$python" ]] || python="$kit/python/python.exe"
uv pip install --python "$python" --break-system-packages 'numpy>=1.24' pillow 'pycdlib>=1.14'
cp "$(node -p process.execPath)" "$kit/bin/"

cp "$root/tools/downloads/prepare_battles.py" "$kit/"
cp "$root"/tools/bake_{battle3d,live3d}.py "$kit/tools/"
# The code of the ground viewer, and only the models that battles use. No pictures or maps.
cd "$root/tools/city-explorer"
git ls-files -- '*.js' '*.mjs' '*.py' '*.json' ':!scenes' ':!models/source' |
	while read -r file; do
		mkdir -p "$kit/tools/city-explorer/$(dirname "$file")"
		cp "$file" "$kit/tools/city-explorer/$file"
	done
mkdir -p "$kit/tools/city-explorer/models/glb"
node --input-type=module -e '
import {readdirSync} from "node:fs";
import {pathToFileURL} from "node:url";
const {modelsOf} = await import(pathToFileURL(process.cwd() + "/ground/props.js"));
const all = new Set(readdirSync("models/glb"));
const used = new Set(Array.from({length: 60}, (_, i) => String(i).padStart(2, "0")).flatMap(set => [...modelsOf(set)]));
for (const id of used) if (all.has(`${id}.glb`)) console.log(id);
' | tr -d '\r' | while read -r id; do cp "models/glb/$id.glb" "$kit/tools/city-explorer/models/glb/"; done
du -sh "$kit" "$kit"/*
