# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy>=1.24", "pillow", "pycdlib>=1.14"]
# ///
"""Bake the private tileset packs of the live 3D battle from the original CD.

  uv run tools/bake_battle3d.py cd.iso MOD_FOLDER/battle

The ground explorer packs only the parts its authored layouts use. A running battle can
also show damaged and replacement parts, so these packs hold every part of a tileset and
the rules that join parts, but no layout. The first parts keep the explorer's numbers,
which its lamp, pane and floor tables refer to. The output comes from the CD: keep it
private.

After its text a pack holds what ../materials says each texel is made of, and new paint for the
panes that this names glass. The game draws a pack without them in the old way.

Each pack also holds the model library's props of its tileset, placed by the web viewer's own
code. props.dat holds their pictures: a uint32 length, that much JSON with the offset and side
of each model's pictures, and the data the offsets count into. A model has two RGBA pictures,
made as decode() in ground/library.js makes them: colour with roughness, then the bumps with
metal and the shade of the corners. They have half the side of the library's, as the web viewer
draws them on phones.
"""

import argparse
import base64
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GROUND = ROOT / 'tools/city-explorer/ground'
sys.path.insert(0, str(GROUND))

import assemble  # noqa: E402
import numpy as np  # noqa: E402
import pycdlib  # noqa: E402
from bake_live3d import LIBRARY, Glb, maps  # noqa: E402
from PIL import Image  # noqa: E402


def records(cd, name, layer):
    table, sheet = assemble.PARTS[layer]
    prefix = f'MAPS/{name}/MAPUNITS/'
    parts = len(assemble.read(cd, prefix + table + 'MAP.DAT')) // 86
    # The last offset ends the sheet.
    return min(parts, len(assemble.read(cd, prefix + sheet + '.TAB')) // 4)


def spare(cd, name, pack):
    """The parts no sector uses, one per row and layer; zero where a layer has none left."""
    columns = []
    for layer in range(4):
        every = range(1, min(256, records(cd, name, layer)))
        columns.append([i for i in every if layer * 256 + i not in pack['parts']])
    cells = np.zeros((max(1, *map(len, columns)), 4), np.uint8)
    for layer, ids in enumerate(columns):
        cells[:len(ids), layer] = ids
    return cells


def join(pack, more):
    """Append parts without renumbering the ones already there."""
    size = 49 * 65
    art = base64.b64decode(pack['art'])
    first, shapes = len(art) // size, {key: i for i, key in enumerate(pack['shapes'])}
    for part, (sprite, shape, *rest) in more['parts'].items():
        key = more['shapes'][shape]
        pack['parts'][part] = [first + sprite, shapes.setdefault(key, len(shapes)), *rest]
    pack['shapes'] = list(shapes)
    pack['art'] = base64.b64encode(art + base64.b64decode(more['art'])).decode('ascii')


def props(pack):
    """The models whose pictures a finished tileset pack places on its layers."""
    data = pack.read_bytes()
    _, floats, width, height, size = struct.unpack_from('<5I', data)
    start = 20 + floats * 4 + floats // 2 + width * height * 4
    return [row[0] for row in json.loads(data[start:start + size])['props']['pictures']]


def pictures(names, out):
    places, blob = {}, bytearray()
    for name in sorted(names):
        found = maps(Glb(LIBRARY / f'{name}.glb'))
        side = found['color'].width // 2
        color, surface, bumps = (np.asarray(found[key].resize((side, side), Image.Resampling.BOX))
                                 for key in ('color', 'surface', 'normal'))
        places[name] = [len(blob), side]
        blob += np.dstack([color, surface[..., 1]]).tobytes()
        blob += np.dstack([bumps[..., :2], surface[..., 2], surface[..., 0]]).tobytes()
    text = json.dumps(places, separators=(',', ':')).encode()
    text += b' ' * (-len(text) % 4)
    out.write_bytes(struct.pack('<I', len(text)) + text + blob)
    print(len(places), 'prop pictures,', len(blob) >> 20, 'MB')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('iso')
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    assemble.ROOT = ROOT
    cd = pycdlib.PyCdlib()
    cd.open(args.iso)
    args.out.mkdir(parents=True, exist_ok=True)
    masks = assemble.loftemps(cd)
    rgb = np.frombuffer(assemble.read(cd, 'TACDATA/TACTICAL.PAL'), np.uint8)
    palette = ((rgb << 2) | (rgb >> 4)).tolist()
    glow = (8 * 16 * 5 + 255 * 3) // 8
    palette[251*3:] = [0, glow, (255*5 - 8*16)//8, glow, glow, 0, glow, 0, 0,
                       glow, 0, glow, 0, glow, glow]
    packs, originals = {}, {}
    # Every tileset first: scenery.js knows a part by its first use in a sector.
    for name in sorted(next(cd.walk(iso_path='/XCOM3/MAPS'))[1]):
        path = f'MAPS/{name}'
        _, dirs, files = next(cd.walk(iso_path='/XCOM3/' + path))
        if 'MAPUNITS' not in dirs or 'BUILDING.DAT;1' not in files:
            continue
        chunk = np.frombuffer(assemble.read(cd, path + '/BUILDING.DAT'), '<u4', 3).tolist()
        sectors, _ = assemble.read_sectors(cd, name, files, chunk)
        packs[name] = assemble.tiles(cd, name, sectors, masks, originals)
    models = set()
    with tempfile.TemporaryDirectory() as scratch:
        for name, pack in packs.items():
            join(pack, assemble.tiles(cd, name, {'': spare(cd, name, pack)}, masks, originals))
            if name == '35TUBES':
                pack['palette'] = list(assemble.read(cd, f'MAPS/{name}/MAPUNITS/PALETTE.PAL'))
            source = Path(scratch, f'{name}.json')
            source.write_text(json.dumps(dict(id=name, colors=palette, **pack)))
            made = args.out / f'{name.lower()}.bin'
            subprocess.run(['node', GROUND / 'live.mjs', source, made], check=True)
            models.update(props(made))
    pictures(models, args.out / 'props.dat')


if __name__ == '__main__':
    main()
