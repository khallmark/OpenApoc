# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy>=1.24", "pycdlib>=1.14"]
# ///
"""Build a private, offline five-map explorer from the same CD as OpenApoc."""

import argparse
import base64
import gzip
import io
import json
from pathlib import Path
from struct import unpack_from

import numpy as np
import pycdlib

# game/ui/CMakeLists.txt lists the same files for the game.
CITY_MODELS = ["city-wall.glb", "city-port.glb",
               "city-bridges.glb", "city-streets.glb", "city-lanes.glb", "city-hills.glb",
               "city-arches.glb", "city-sheds.glb", "city-oddments.glb", "city-supports.glb",
               "city-flyovers.glb", "city-fixtures.glb", "city-rubble.glb"]


def read(cd, name):
    buf = io.BytesIO()
    cd.get_file_from_iso_fp(buf, iso_path=f"/XCOM3/UFODATA/{name};1")
    return buf.getvalue()


def offsets(cd, name):
    # The CITY tables store offsets in four-byte words.
    return np.frombuffer(read(cd, name + ".TAB"), "<u4") * 4


def sprites(cd, name, used=None):
    data = read(cd, name + ".PCK")
    starts = offsets(cd, name)
    art = np.zeros((len(starts), 64, 72), np.uint8)
    for index in range(len(starts)) if used is None else used:
        sprite, pos = art[index], int(starts[index])
        method, _, _, width, _, height = unpack_from("<6H", data, pos)
        if method != 1 or width > 72 or height > 64:
            raise ValueError(f"Unsupported {name} sprite encoding {method}")
        pos += 12
        while True:
            skip, = unpack_from("<I", data, pos)
            if skip == 0xFFFFFFFF:
                break
            col, count = unpack_from("<BH", data, pos + 4)
            pos += 8
            y, x = divmod(skip, 640)
            if x != col or x + count > 640:
                raise ValueError(f"Invalid run in {name} at {pos}")
            if y < height and x < width:
                n = min(count, width - x)
                sprite[y, x:x+n] = np.frombuffer(data, np.uint8, n, pos)
            pos += count
    return art


def voxel_masks(cd, rows):
    data = read(cd, "LOFTEMPS.DAT")
    slices = []
    for start in offsets(cd, "LOFTEMPS"):
        w, h = unpack_from("<II", data, start)
        words = np.frombuffer(data, "<u4", w * h // 32, int(start) + 8).reshape(h, -1)
        # The CD puts x=0 in the high bit. WebGL's occupancy lookup starts at bit zero.
        slices.append((words[:32, :1] >> np.arange(31, -1, -1)) & 1)
    slices[0].fill(0)
    packed = np.packbits(slices, axis=-1, bitorder="little")
    return packed[rows[:, 16:32]]


def palette(cd, name):
    rgb = np.frombuffer(read(cd, name), np.uint8).reshape(256, 3)
    return (rgb << 2) | (rgb >> 4)


def pack(data):
    return base64.b64encode(gzip.compress(data, mtime=0)).decode("ascii")


def assemble(cd):
    maps = []
    used = set()
    for i in range(1, 6):
        name = f"CITYMAP{i}"
        layout = np.frombuffer(read(cd, name), "<u2").reshape(10, 100, 100)
        lots = np.frombuffer(read(cd, name + ".BLD"), "<u2").reshape(-1, 113)[:, 1:5]
        maps.append([pack(layout.tobytes()), lots.tolist()])
        used.update(np.unique(layout[layout != 0]))
    rows = np.frombuffer(read(cd, "CITYMAP.DAT"), np.uint8).reshape(-1, 52)
    art = sprites(cd, "CITY")
    overlays = sprites(cd, "CITYOVR")
    masks = voxel_masks(cd, rows)
    used = np.array(sorted(used))
    if len(rows) != len(art) or used.max() >= len(rows):
        raise ValueError("City maps do not match CITY sprite and tile tables")
    for i in used:
        if rows[i, 13] != 255:
            overlay = overlays[rows[i, 13]]
            np.copyto(art[i], overlay, where=overlay != 0)
    unused = np.setdiff1d(np.arange(len(rows)), used)
    art[unused] = 0
    masks[unused] = 0
    # Unused sprites can be larger than the city atlas cells.
    if art[:, 49:].any() or art[:, :, 65:].any():
        raise ValueError("City paint extends outside the 65 x 49 sprite cells")
    art = art[:, :49, :65]
    day = palette(cd, "PAL_01.DAT")
    day[0] = [16, 23, 32]
    dusk = palette(cd, "PAL_02.DAT")
    ports = np.packbits(rows[72:88, 33:39], axis=1, bitorder="little").ravel()
    # Keep the binary layout in sync with private.js.
    raw = b"".join(a.tobytes() for a in (day, masks, art, dusk, rows[:, [0, 11, 12]]))
    root = Path(__file__).resolve().parent
    page = (root / "explore.template").read_text(encoding="utf-8")
    # Keep the private single-file viewer usable without a module server.
    light = (root / "scene-light.js").read_text(encoding="utf-8")
    light += (root / "ground/burning.js").read_text(encoding="utf-8")
    page = page.replace("/*scene-light*/", light.replace("export ", ""))
    for name in ("nav", "study", "private", "surface", "cityparts", "modules", "buildings", "districts", "vegetation", "transit", "cityscenery",
                 "landmarks", "geometry", "lighting", "renderer", "craft", "physics", "flight", "sprites",
                 "reflections", "murk", "storm", "battle", "portals", "sites", "camera"):
        source = (root / f"{name}.js").read_text(encoding="utf-8")
        page = page.replace(f"/*{name}*/", source.replace("export ", "") if name == "cityparts" else source)
    # Only City parts. Everything else in models/ belongs to the model library.
    models = [base64.b64encode((root / "models" / name).read_bytes()).decode() for name in CITY_MODELS]
    page = page.replace("CITY_MODELS", json.dumps(models))
    # The ruins outside the walls are too large for a single file.
    page = page.replace("/*toronto*/", "const scenery=null;")
    curtain = base64.b64encode((root / "models/curtain.glb").read_bytes()).decode()
    page = page.replace("/*curtain*/", (root / "curtain.js").read_text().replace(
        "CURTAIN_FILE", "data:model/gltf-binary;base64," + curtain))
    page = page.replace("TUBE_PORTS", json.dumps(ports.tolist()))
    page = page.replace("CITY_MAPS", json.dumps(maps)).replace("TILE_COUNT", str(len(rows)))
    return page.replace("CITY_CATALOG", pack(raw))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path, help="Path to the original cd.iso")
    parser.add_argument("--output", type=Path, default=Path("build/city-explorer/index.html"))
    args = parser.parse_args()
    cd = pycdlib.PyCdlib()
    cd.open(str(args.iso))
    try:
        html = assemble(cd)
    finally:
        cd.close()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(html, encoding="utf-8")
    print(f"Wrote {args.output} (contains private game data; keep out of Git)")
