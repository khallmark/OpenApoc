#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy>=1.24", "pycdlib>=1.14", "pillow"]
# ///
"""Compare City parts with the original map parts they stand for.

  uv run compare_parts.py CD.ISO city-rubble.glb OUTPUT.png [TILE ...]
  uv run compare_parts.py CD.ISO --text TILE ...

With --text it prints the ink of every texel and the height of every column of
voxels instead. The number at the end of a node's name is its original part. Each row shows the
original sprite, the game's voxels, the model from the same angle, then the
model from the other three corners. The text says how far the model leaves the
voxels, which decide what is hit, and how much of the outline differs. The
picture contains original art: keep it out of Git, pull requests and Pages.
"""

import argparse
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np
import pycdlib
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import assemble  # noqa: E402

SCALE, WIDE, HIGH = 6, 65, 65  # Pixels per texel, and the texels of one view
VIEWS = ("classic", "from the left", "from behind", "from the right")


def parts(path):
    """Yield each node's name and quads as cityparts.js reads them."""
    data = path.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20 + size])

    def read(index, kind, width):
        a = doc["accessors"][index]
        v = doc["bufferViews"][a["bufferView"]]
        start = 28 + size + v.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(data, kind, a["count"] * width, start).reshape(-1, width)

    for node in doc["nodes"]:
        quads = []
        for p in doc["meshes"][node["mesh"]]["primitives"]:
            at, paint = p["attributes"], doc["materials"][p["material"]]["name"]
            points = read(at["POSITION"], "<f4", 3)[:, [0, 2, 1]] * [1, 1, 1.5 ** .5]
            light = read(at["COLOR_0"], "<u2", 4).astype(float)
            uv = read(at["TEXCOORD_0"], "<f4", 2) * 256 if "TEXCOORD_0" in at else None
            for tri in read(p["indices"], "<u2", 1).reshape(-1, 3):
                quads.append((points[tri], paint, uv[tri] if uv is not None else None,
                              light[tri[0], 0] / light[tri[0], 3]))
        yield node["name"], quads


def draw(triangles, turn):
    """Draw triangles of (corners, colour function) in the game's projection, seen from one corner."""
    image = np.zeros((HIGH * SCALE, WIDE * SCALE, 3), np.uint8)
    drawn = np.zeros(image.shape[:2], bool)
    depth = np.full(image.shape[:2], -1e9)
    for corners, color in triangles:
        x, y, z = corners.T
        for _ in range(turn):
            x, y = -y, x
        u, v = (32.5 + x - y) * SCALE, (48.5 + (x + y) / 2 - z) * SCALE
        near = x + y + z  # Larger is closer to the eye
        area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0])
        if abs(area) < 1e-6:
            continue
        l, r = max(0, int(u.min())), min(image.shape[1], int(u.max()) + 2)
        t, b = max(0, int(v.min())), min(image.shape[0], int(v.max()) + 2)
        if l >= r or t >= b:
            continue
        j, i = np.mgrid[t:b, l:r] + .5
        q = ((i - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (j - v[0])) / area
        s = ((u[1] - u[0]) * (j - v[0]) - (i - u[0]) * (v[1] - v[0])) / area
        d = near[0] + q * (near[1] - near[0]) + s * (near[2] - near[0])
        inside = (q >= -1e-6) & (s >= -1e-6) & (q + s <= 1 + 1e-6) & (d > depth[t:b, l:r])
        image[t:b, l:r][inside] = color(q[inside], s[inside])
        depth[t:b, l:r][inside] = d[inside]
        drawn[t:b, l:r] |= inside
    return image, drawn


def faces(solid):
    """Outer faces of a 16 x 32 x 32 block of voxels (z, y, x) as grey triangles."""
    pad = np.pad(solid, 1)
    square = np.array([(0, 0), (1, 0), (1, 1), (0, 1)])
    for axis, shade in ((0, 200), (1, 130), (2, 165)):
        for side in (0, 1):
            step = np.roll(pad, 1 if side == 0 else -1, axis)
            for cell in np.argwhere(pad & ~step) - 1:
                c = np.repeat(cell[None].astype(float), 4, 0)
                c[:, axis] += side
                for k, other in enumerate(a for a in range(3) if a != axis):
                    c[:, other] += square[:, k]
                p = c[:, [2, 1, 0]] - [16, 16, 0]
                for tri in ((0, 1, 2), (0, 2, 3)):
                    yield p[list(tri)], lambda q, s, g=shade: (g, g, g)


def overshoot(quads, solid):
    """Largest distance from a point on the model to the voxels, in map units."""
    if not solid.any():
        return float("inf")
    cells = np.argwhere(solid)[:, [2, 1, 0]] - [16, 16, 0]
    worst, where = 0, None
    for p, *_ in quads:
        n = min(24, 1 + int(max(np.linalg.norm(p[1] - p[0]), np.linalg.norm(p[2] - p[0]))))
        w = np.array([(a / n, b / n) for a in range(n + 1) for b in range(n + 1 - a)])
        for point in p[0] + w[:, :1] * (p[1] - p[0]) + w[:, 1:] * (p[2] - p[0]):
            out = np.maximum(np.maximum(cells - point, point - cells - 1), 0)
            far = np.sqrt((out ** 2).sum(1).min())
            if far > worst:
                worst, where = far, point.round(1).tolist()
    return worst, where


def main():
    args = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    args.add_argument("cd")
    args.add_argument("--text", action="store_true")
    args.add_argument("glb", type=Path, nargs="?")
    args.add_argument("output", type=Path, nargs="?")
    args.add_argument("tiles", nargs="*", type=int)
    if "--text" in sys.argv:  # Only numbers follow, so none of them is a file.
        numbers = [int(a) for a in sys.argv[1:] if a.isdigit()]
        args = argparse.Namespace(cd=next(a for a in sys.argv[1:] if a != "--text"), text=numbers)
    else:
        args = args.parse_args()
    cd = pycdlib.PyCdlib()
    cd.open(str(Path(args.cd).expanduser()))
    rows = np.frombuffer(assemble.read(cd, "CITYMAP.DAT"), np.uint8).reshape(-1, 52)
    art, extra = assemble.sprites(cd, "CITY"), assemble.sprites(cd, "CITYOVR")
    colors = assemble.palette(cd, "PAL_01.DAT")
    bits = np.unpackbits(assemble.voxel_masks(cd, rows), axis=-1, bitorder="little")
    solids = bits.reshape(len(rows), 16, 32, 32).astype(bool)
    for tile in args.text or []:
        sprite = art[tile].copy()
        if rows[tile, 13] != 255:
            sprite[extra[rows[tile, 13]] != 0] = extra[rows[tile, 13]][extra[rows[tile, 13]] != 0]
        print(f"\nPart {tile}: ink at u = 0-64 across, v = 0-48 down")
        for v, line in enumerate(sprite[:49, :65]):
            print(f"{v:2} " + " ".join(f"{c:3}" if c else "  ." for c in line))
        print("Top and bottom voxel of each column, x = -16 to 15 across, y = -16 to 15 down")
        for y in range(32):
            columns = [np.flatnonzero(solids[tile][:, y, x]) for x in range(32)]
            print(f"{y - 16:3} " + " ".join(f"{c[-1] + 1:2}/{c[0]:<2}" if len(c) else "  .  " for c in columns))
    if args.text:
        return
    chosen = []
    for name, quads in parts(args.glb):
        number = re.search(r"-(\d+)$", name)
        if number and (not args.tiles or int(number[1]) in args.tiles):
            chosen.append((name, int(number[1]), quads))
    cell, text = (WIDE * SCALE + 8, HIGH * SCALE + 8), 34
    sheet = Image.new("RGB", (cell[0] * 6, (cell[1] + text) * max(1, len(chosen))), (58, 60, 78))
    pen = ImageDraw.Draw(sheet)
    for row, (name, tile, quads) in enumerate(chosen):
        sprite = art[tile].copy()
        if rows[tile, 13] != 255:
            sprite[extra[rows[tile, 13]] != 0] = extra[rows[tile, 13]][extra[rows[tile, 13]] != 0]
        sprite = sprite[:49, :65]
        triangles = []
        for p, paint, uv, light in quads:
            ink = re.match(r"ink-(\d+)$", paint)

            def color(q, s, uv=uv, light=light, ink=ink):
                if ink:
                    c = colors[int(ink[1])][None].astype(float)
                elif paint == "tile" or uv is not None:
                    at = uv[0] + q[:, None] * (uv[1] - uv[0]) + s[:, None] * (uv[2] - uv[0])
                    i, j = np.clip(at.astype(int), 0, [64, 48]).T
                    c = colors[sprite[j, i]].astype(float)
                    c[sprite[j, i] == 0] = (255, 0, 255)  # A hole in the picture
                return np.clip(c * light, 0, 255).astype(np.uint8)
            triangles.append((p, color))
        # The sprite cell starts 16 texels lower than these taller views.
        original = np.zeros((HIGH, WIDE, 3), np.uint8)
        original[16:] = colors[sprite]
        mask = np.zeros((HIGH, WIDE), bool)
        mask[16:] = sprite != 0
        original[~mask] = 0
        grow = lambda a: a.repeat(SCALE, 0).repeat(SCALE, 1)
        voxels = draw(faces(solids[tile]), 0)
        views = [draw(triangles, k) for k in range(4)]
        y = row * (cell[1] + text)
        for column, (image, drawn) in enumerate([(grow(original), grow(mask)), voxels, *views]):
            image = np.where(drawn[..., None], image, 40).astype(np.uint8)
            sheet.paste(Image.fromarray(image), (column * cell[0], y + text))
            label = ("original sprite", "game voxels", *VIEWS)[column]
            pen.text((column * cell[0] + 4, y + 18), label, fill="white")
        far, where = overshoot(quads, solids[tile])
        a, b = grow(mask), views[0][1]
        note = (f"{name}: {len(quads)} triangles, leaves the voxels by {far:.2f} at {where}, "
                f"outline {100 * (a & ~b).sum() / a.sum():.1f}% missing, {100 * (b & ~a).sum() / a.sum():.1f}% added")
        if any(p == "tile" for _, p, *_ in quads):
            note += ", magenta marks a hole in the picture"
        pen.text((4, y + 2), note, fill="yellow")
        print(note)
    sheet.save(args.output)


main()
