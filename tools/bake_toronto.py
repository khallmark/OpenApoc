#!/usr/bin/env python3
# /// script
# dependencies = ["duckdb", "laspy[lazrs]", "numpy", "pillow", "pyproj", "pyshp", "scipy"]
# ///
"""Pack what is left of Toronto around Mega-Primus for the live3d mod.

  uv run tools/bake_toronto.py SOURCES tools/city-explorer/scenes/toronto.bin

It takes about five minutes on an M2 Max. SOURCES is a folder with these downloads:

  centreline.gpkg   "Toronto Centreline (TCL)" version 2 in EPSG:2952
  massing/          "3D Massing", the 2025 shapefile, unpacked
  multipatch/       "3D Massing", the 2026 multipatch geodatabase, unpacked
  transport.json    the answer of overpass-api.de to QUERY below
  lidar/            four tiles of the 2023 laser scan, TRCA/GTA_2023 in the CanElevation point
                    clouds: ..._E6290_N48320, E6290_N48330, E6300_N48320 and E6300_N48330

The first three are City of Toronto Open Data, under the Open Government Licence - Toronto
(open.toronto.ca/dataset/toronto-centreline-tcl and /3d-massing). The laser scan, which only
gives the height of the raised highway, is from Natural Resources Canada. The tracks and the
highway are (c) OpenStreetMap contributors, under the ODbL. The file in the repository has
OpenStreetMap's data of 24 December 2026, and a later answer bakes a slightly different one.

The land keeps true directions and distances. One unit of the city is 0.6 m, so that a road of
one tile is 19 m wide. The old street grid leans 17.4 degrees. It is turned upright, which lines
it up with the roads of Mega-Primus.

Each building becomes cells. Noise, the height and the building itself decide which of them
still stand, and a cell without support falls. THRESHOLD leaves half of downtown standing. What
fell lies around as rubble.

The file is one zlib stream. All values are little endian, and all data of one kind is together:

  "TOR2", int32 side of the map, half its width in units
  twice, for the cells near the city and those further out:
    int32 size of a cell in units, count of chunks
    per chunk: int16 x, y, uint16 height in cells. A chunk is 32 by 32 columns
  side * side * 3 bytes: the shore, the streets and the foundations, one plane each
  per chunk: height * 32 * 32 bytes: 0 for air, 1 for what fell, 2 for what stands
  per chunk: (height + 1) * 32 * 32 bytes: where the corner before each cell really is, or 0
  per chunk: 32 * 32 bytes: the height of the rubble in eighths of a unit
  int32 count of surfaces of tracks, roads and trains, then for each
    int16 kind, 4 * x, y, z in quarter units and 4 * two numbers for its paint in sixteenths, on a
    road or track the way across and along it

The shore is 128 at the water's edge and falls by one for each 4 units into the lake. Streets
hold the distance to the nearest edge of one, 128 at the edge and lower inside. The kinds are
those of ruin() in wasteland.js, which paints them by the last eight numbers. See Wrecks.car() for
those of trains.
"""

import collections
import functools
import glob
import json
import math
import re
import sqlite3
import struct
import sys
import tempfile
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
import pyproj
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.spatial import cKDTree

QUERY = """[out:json][timeout:50][bbox:43.600,-79.465,43.705,-79.305];
(way["highway"~"^(motorway|motorway_link|trunk|trunk_link)$"];
 way["railway"~"^(rail|light_rail|subway|tram|disused|abandoned|platform|station)$"];
 way["bridge"]["railway"];
 nwr["railway"="station"];
 nwr["building"="train_station"];);
out tags geom;"""

METRES = 0.6
MIDDLE = 1600  # of the city in units
HALF, SIDE = 8192, 2048
# City Hall ends up eight tiles below the middle. That leaves room for the CN Tower between the
# wall and the lake.
HALL = (-79.3839, 43.6525)
SOUTH = 8 * 32
LAKE_LEVEL = 77  # in metres, where the heights start
NORTH = np.array([-math.sin(math.radians(17.4)), math.cos(math.radians(17.4))])
# Half widths in units.
STREETS = {"Expressway": 17, "Major Arterial": 13, "Minor Arterial": 11, "Collector": 9,
           "Local": 7, "Expressway Ramp": 6}

SQUARE = 1024  # the land is baked in squares of this size
NEAR = 3200  # squares this close to the middle have cells of 5 units, the others of 10
CHUNK = 32
TOWER, STADIUM = (647, 3485), (290, 3595)
# What stands of the CN Tower, and where its mast lies.
STUMP, FALL = 690, (.42, .907)
THRESHOLD = 1.53984375
SEED = 9  # of tracks, roads and trains
FALLEN_SPANS = .46
# Railway cars: length, width and height in units, the outline of half an end, and how many make a
# train. GO Transit's coaches are 25.9 m long and narrow toward the roof and the floor.
COACH, BOXCAR = 0, 1
CARS = {COACH: (43.2, 5., 8.1, ((.8, 0), (1, .22), (1, .68), (.7, 1)), (5, 12)),
        BOXCAR: (28., 5., 7.4, ((1, 0), (1, 1)), (4, 14))}
# GO's green and white, then the paints of freight.
PAINTS = {COACH: (0,), BOXCAR: (1, 2, 3)}
ROAD, CONCRETE, TRACK, TRAIN, TRAM = range(6, 11)

SHEETS = """48G 48H 48J 48K 49G_NORTH 49G_SOUTH 49H 49J 49K 50F 50G_NORTH_1 50G_NORTH_2 50G_NORTH_3
50G_SOUTH_1 50G_SOUTH_2 50G_SOUTH_3 50H_NORTH 50H_SOUTH_1 50H_SOUTH_2 50H_SOUTH_3 50J 50K 51G
51H_NORTH 51H_SOUTH 51J 51K 52F 52G 52H 52J 52K 53G 53H 53J 53K""".split()


@functools.cache
def from_crs(crs, to=2952):
    return pyproj.Transformer.from_crs(crs, to, always_xy=True)


def place(points, north=NORTH):
    """Units of the city for metres in EPSG:2952."""
    east = np.array([north[1], -north[0]])
    d = np.asarray(points) - np.array(from_crs(4326).transform(*HALL))
    return np.stack([d @ east, -(d @ north)], -1) / METRES + [MIDDLE, MIDDLE + SOUTH]


# ---- The map of the ground

def lines(blob):
    """The lines of a GeoPackage geometry."""

    def read(at):
        end = "<" if blob[at] else ">"
        kind, count = struct.unpack_from(end + "II", blob, at + 1)
        at += 9
        if kind % 1000 == 2:
            size = 2 + (0, 1, 1, 2)[kind // 1000]
            points = np.frombuffer(blob, end + "f8", count * size, at).reshape(count, size)
            return [points[:, :2]], at + 8 * count * size
        found = []
        for _ in range(count):
            more, at = read(at)
            found += more
        return found, at

    return read(8 + (0, 32, 48, 48, 64)[(blob[3] >> 1) & 7])[0]


def ground_map(centreline, massing):
    """Shore, streets and foundations, one plane each."""
    import shapefile

    base = sqlite3.connect(f"file:{centreline}?mode=ro", uri=True)
    table = base.execute("select table_name from gpkg_contents").fetchone()[0]
    features = [(kind, name, line) for kind, name, blob in base.execute(
        f'select FEATURE_CODE_DESC, LINEAR_NAME_FULL, geom from "{table}"') if blob
        for line in lines(blob)]

    # Measure the lean of the street grid on Yonge Street. NORTH is the same, rounded.
    hall = np.array(from_crs(4326).transform(*HALL))
    way = np.zeros(2)
    for _, name, line in features:
        if name == "Yonge St" and np.abs(line.mean(0) - hall).max() < 1500:
            step = line[-1] - line[0]
            way += step * np.sign(step[1])
    north = way / np.hypot(*way)

    def texel(points):
        return [tuple(p) for p in (points - MIDDLE + HALF) * SIDE / (2 * HALF)]

    def near(points, spare=0):
        return (np.abs(points - MIDDLE) < HALF + spare).all(1).any()

    placed = [(kind, place(line, north)) for kind, _, line in features]
    placed = [f for f in placed if near(f[1], 400)]
    unit = 2 * HALF / SIDE

    def drawn(wanted, width):
        mask = Image.new("1", (SIDE, SIDE))
        pen = ImageDraw.Draw(mask)
        for kind, line in placed:
            if kind == wanted:
                pen.line(texel(line), 1, width)
        return np.array(mask)

    # Everything that the lake reaches without crossing the shore is water. The shore is open where
    # the Don comes in, with small gaps, and a spit parts the lake at the end of the map.
    wall = ndimage.binary_dilation(drawn("Major Shoreline", 3) | drawn("River", 3), iterations=2)
    parts, _ = ndimage.label(~wall)
    lake = np.isin(parts, [parts[SIDE - 2, SIDE // 2], parts[SIDE - 2, SIDE - 2]])
    if lake[: SIDE // 2].any():
        sys.exit("The lake runs into the city: the shore has a gap")
    lake = ndimage.binary_dilation(lake, iterations=3) | drawn("River", 5)
    shore = (ndimage.distance_transform_edt(~lake) - ndimage.distance_transform_edt(lake)) * unit

    # Distance to the middle of each kind of street, less half its width.
    edge = np.min([ndimage.distance_transform_edt(~drawn(kind, 1)) * unit - half
                   for kind, half in STREETS.items()], axis=0)

    reader = shapefile.Reader(str(massing))
    crs = pyproj.CRS.from_wkt(massing.with_suffix(".prj").read_text())
    back, to = from_crs(2952, crs), from_crs(crs)
    reach = HALF * METRES * 1.45
    box = [*back.transform(*(hall - reach)), *back.transform(*(hall + reach))]
    cover = Image.new("L", (SIDE, SIDE), 0)
    pen = ImageDraw.Draw(cover)
    for shape in reader.iterShapes(bbox=box):
        if not shape.points:
            continue
        ends = [*shape.parts[1:], len(shape.points)]
        ring = np.array(shape.points[:ends[0]])[:, :2]
        ring = place(np.stack(to.transform(ring[:, 0], ring[:, 1]), -1), north)
        if near(ring) and len(ring) >= 4:
            pen.polygon(texel(ring), 255)
    planes = [np.clip(128 + shore / 4, 0, 255), np.clip(128 + edge, 0, 255), np.array(cover)]
    return b"".join(np.round(p).astype(np.uint8).tobytes() for p in planes)


# ---- The buildings

def triangles(blob, at=0):
    """The triangles of a mesh in WKB, a polygon as a fan."""
    end = "<" if blob[at] else ">"
    kind, count = struct.unpack_from(end + "II", blob, at + 1)
    at += 9
    found = []
    if kind % 1000 in (3, 17):
        outer = None
        for _ in range(count):
            size, = struct.unpack_from(end + "I", blob, at)
            ring = np.frombuffer(blob, end + "f8", size * 3, at + 4).reshape(size, 3)
            at += 4 + 24 * size
            outer = ring if outer is None else outer
        q = outer[:-1]
        return [np.stack([q[0], q[i], q[i + 1]]) for i in range(1, len(q) - 1)], at
    for _ in range(count):
        more, at = triangles(blob, at)
        found += more
    return found, at


def extract(geodatabase, out):
    """Sort the triangles of every building into squares, in units of the city."""
    import duckdb

    # The triangles of a TIN have a fixed size, so read them all at once.
    record = np.dtype([("head", "V13"), ("points", "<f8", (4, 3))])
    to = from_crs(3857)
    db = duckdb.connect()
    db.execute("install spatial; load spatial")
    seen, squares, kept = set(), collections.defaultdict(list), 0
    for sheet in SHEETS:
        rows = db.execute("select * from st_read(?, layer=?, keep_wkb=true)",
                          [str(geodatabase), "Multipatch_" + sheet])
        column = [d[0] for d in rows.description].index("SHAPE")
        while batch := rows.fetchmany(500):
            for row in batch:
                blob = bytes(row[column]) if row[column] else b""
                if len(blob) < 118 or blob[0] != 1 or struct.unpack_from("<I", blob, 1)[0] < 1000:
                    continue
                # Neighbouring sheets share buildings.
                if blob in seen:
                    continue
                seen.add(blob)
                kind, count = struct.unpack_from("<II", blob, 1)
                if kind == 1016 and len(blob) == 9 + count * record.itemsize:
                    points = np.frombuffer(blob, record, count, 9)["points"][:, :3]
                else:
                    points = np.array(triangles(blob)[0])
                    if not len(points):
                        continue
                flat = place(np.stack(to.transform(points[..., 0].ravel(),
                                                   points[..., 1].ravel()), -1)).reshape(-1, 3, 2)
                middle = flat.mean((0, 1))
                if np.abs(middle - MIDDLE).max() > HALF:
                    continue
                mesh = np.concatenate([flat, (points[..., 2:] - LAKE_LEVEL) / METRES], -1)
                square = tuple(((middle - MIDDLE + HALF) // SQUARE).astype(int))
                squares[square].append((kept, mesh.astype("f4")))
                kept += 1
        print(sheet, kept, "buildings", flush=True)
    for (x, y), meshes in squares.items():
        np.savez(f"{out}/{x}_{y}.npz", mesh=np.concatenate([m for _, m in meshes]),
                 id=np.array([i for i, _ in meshes]), count=np.array([len(m) for _, m in meshes]))


def level_ground(folder):
    """The game's land is flat. Find how far each building must come down to stand on it."""
    ids, middles, lows = [], [], []
    for file in glob.glob(folder + "/*.npz"):
        d = np.load(file)
        mesh, count = d["mesh"], d["count"]
        first = np.r_[0, np.cumsum(count)[:-1]]
        ids.append(d["id"])
        lows.append(np.minimum.reduceat(mesh[..., 2].min(1), first))
        middles.append(np.add.reduceat(mesh[..., :2].mean(1), first) / count[:, None])
    ids, middles, lows = map(np.concatenate, (ids, middles, lows))
    near = cKDTree(middles).query_ball_point(middles, 70)
    under = np.array([lows[k].min() for k in near])
    base = np.zeros(ids.max() + 1, "f4")
    base[ids] = np.maximum(under, lows - 12)
    return base


def chance(a, b, c, seed):
    """The same number from 0 to 1 for the same place, whichever square asks."""
    n = (a.astype("u4") * np.uint32(1597334673)) ^ (b.astype("u4") * np.uint32(3812015801)) \
        ^ (c.astype("u4") * np.uint32(2798796415)) ^ np.uint32(seed * 7919)
    n = (n ^ (n >> np.uint32(15))) * np.uint32(2246822519)
    n = (n ^ (n >> np.uint32(13))) * np.uint32(3266489917)
    return ((n ^ (n >> np.uint32(16))) & np.uint32(0xffffff)).astype("f4") / 16777215


def noise(axes, size, seed):
    """Smooth noise on a lattice of the whole land, so that neighbouring squares agree."""
    grid = [a / s for a, s in zip(axes, size)]
    cell = [np.floor(a).astype(int) for a in grid]
    low = [a.min() for a in cell]
    values = chance(*np.meshgrid(*[np.arange(first, a.max() + 2) for first, a in zip(low, cell)],
                                 indexing="ij"), seed)
    for k in range(3):
        f = (grid[k] - cell[k]).astype("f4")
        f = f * f * (3 - 2 * f)
        f = f.reshape([-1 if j == k else 1 for j in range(3)])
        j = cell[k] - low[k]
        values = np.take(values, j, k) * (1 - f) + np.take(values, j + 1, k) * f
    return values


def fill(mesh, ids, origin, size, cell):
    """The cells that a surface passes, the middle of it in each, and whose each column is."""
    hits = np.zeros(size.prod(), "u2")
    middle = np.zeros((size.prod(), 3), "f4")
    owner = np.zeros(size[:2].prod(), "i4")
    # Lay points on each triangle, closer than a cell. Do those with the same count together.
    steps = np.ceil(np.linalg.norm(mesh - np.roll(mesh, 1, 1), axis=2).max(1) / (cell * .34))
    steps = steps.astype(int).clip(1, 600)
    steps = np.where(steps > 8, (np.ceil(steps / 8) * 8).astype(int), steps)
    for k in np.unique(steps):
        u, v = np.meshgrid(np.arange(k + 1), np.arange(k + 1))
        inside = u + v <= k
        u, v = (u[inside] / k).astype("f4"), (v[inside] / k).astype("f4")
        chosen = steps == k
        some, whose = mesh[chosen], ids[chosen]
        batch = max(1, 3_000_000 // len(u))
        for a in range(0, len(some), batch):
            t = some[a:a + batch]
            p = ((t[:, 0, None] * (1 - u - v)[None, :, None] + t[:, 1, None] * u[None, :, None]
                  + t[:, 2, None] * v[None, :, None]).reshape(-1, 3) - origin) / cell
            who = np.repeat(whose[a:a + batch], len(u))
            p[:, 2] = np.where((p[:, 2] < 0) & (p[:, 2] > -2), 0, p[:, 2])
            keep = ((p >= 0) & (p < size)).all(1)
            p, who = p[keep], who[keep]
            if not len(p):
                continue
            at = np.floor(p).astype(int)
            flat = np.ravel_multi_index(at.T, size)
            order = np.argsort(flat, kind="stable")
            flat, within = flat[order], (p - at)[order]
            first = np.r_[0, np.flatnonzero(np.diff(flat)) + 1]
            count = np.diff(np.r_[first, len(flat)])
            middle[flat[first]] += np.add.reduceat(within, first) / count[:, None]
            hits[flat[first]] += 1
            owner[at[:, 0] * size[1] + at[:, 1]] = who
    middle /= np.maximum(hits, 1)[:, None]
    return (hits > 0).reshape(size), middle.reshape(*size, 3), owner.reshape(size[:2])


def corner_codes(full, surface, middle):
    """Pull the corners of cells to the real surface. Six steps an axis make 216, in a byte."""

    def around(a):
        x, y, z = a.shape
        return sum(a[i:x - 1 + i, j:y - 1 + j, k:z - 1 + k].astype("f4")
                   for i in (0, 1) for j in (0, 1) for k in (0, 1))

    touching = around(np.pad(surface, 1))
    need = (touching > 0) & (around(np.pad(full, 1)) < 8)
    # On a wall the cells below a corner are like those above it.
    x, y, z = need.shape
    beside = sum(np.pad(surface, 1)[i:x + i, j:y + j].astype("u1") << (i + 2 * j)
                 for i in (0, 1) for j in (0, 1))
    wall = need & (beside[:, :, :-1] == beside[:, :, 1:])
    walls = np.maximum(ndimage.uniform_filter1d(wall.astype("f4"), 9, 2, mode="constant"), .1)
    code = np.zeros(need.shape, "u1")
    scale = 1
    for axis in range(3):
        pull = 0
        for i in (0, 1):
            for j in (0, 1):
                for k in (0, 1):
                    p = np.pad(np.where(surface, middle[..., axis] + (-1 + (i, j, k)[axis]), 0), 1)
                    x, y, z = p.shape
                    pull = pull + p[i:x - 1 + i, j:y - 1 + j, k:z - 1 + k]
        pull = pull / np.maximum(touching, 1)
        if axis < 2:
            # Points lie unevenly on a surface, so no two floors agree. A wall is straight.
            mean = ndimage.uniform_filter1d(np.where(wall, pull, 0), 9, 2, mode="constant") / walls
            pull = np.where(wall, mean, pull)
        pull = np.clip(pull, -.75, .75)
        code += (np.where(need, np.round(pull / .3 + 2.5), 0) * scale).astype("u1")
        scale *= 6
    # Zero stands for a corner that stays on the grid.
    return np.where(need, code + 1, 0).astype("u1")


def wreck(job):
    """Turn the buildings of one square into cells, and let them fall."""
    folder, base, sx, sy, cell = job
    margin = 24
    n = math.ceil(SQUARE / cell)
    low = np.array([MIDDLE - HALF + sx * SQUARE, MIDDLE - HALF + sy * SQUARE], float)
    origin = np.array([*(np.floor(low / cell) * cell - margin * cell), 0.])
    size = np.array([n + 2 * margin + 1] * 2 + [int(950 / cell)])
    meshes, ids = [], []
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            file = Path(f"{folder}/{sx + i}_{sy + j}.npz")
            if not file.exists():
                continue
            d = np.load(file)
            mesh, who = d["mesh"], np.repeat(d["id"], d["count"])
            here = ((mesh[..., :2].max(1) > origin[:2])
                    & (mesh[..., :2].min(1) < origin[:2] + size[:2] * cell)).all(1)
            mesh, who = mesh[here].copy(), who[here]
            mesh[..., 2] -= base[who][:, None]
            meshes.append(mesh)
            ids.append(who)
    if not sum(map(len, meshes)):
        return None
    mesh, ids = np.concatenate(meshes), np.concatenate(ids)
    size[2] = min(size[2], int(mesh[..., 2].max() / cell) + 3)
    surface, middle, owner = fill(mesh, ids, origin, size, cell)
    if not surface.any():
        return None

    # What the air does not reach is inside a building. Close the gap below one, too.
    air, _ = ndimage.label(np.pad(~surface, ((1, 1), (1, 1), (0, 1)), constant_values=True))
    full = (air != air[0, 0, -1])[1:-1, 1:-1, :-1] | surface
    z = np.arange(size[2])
    lowest = np.where(full.any(2), np.argmax(full, 2), 99)
    full |= (lowest <= 30 / cell)[:, :, None] & (z < lowest[:, :, None])

    nearest = ndimage.distance_transform_edt(owner == 0, return_distances=False,
                                             return_indices=True)
    owner = owner[tuple(nearest)]
    axes = [origin[0] + (np.arange(size[0]) + .5) * cell,
            origin[1] + (np.arange(size[1]) + .5) * cell, (z + .5) * cell]
    x, y = np.meshgrid(axes[0], axes[1], indexing="ij")
    tower = np.hypot(x - TOWER[0], y - TOWER[1]) < 62
    stadium = np.hypot(x - STADIUM[0], y - STADIUM[1]) < 215

    # Some buildings are weaker than others, and all are weaker near the top.
    fate = chance(owner, owner * 0, owner * 0, 5)
    top = np.where(full.any(2), size[2] - np.argmax(full[:, :, ::-1], 2), 1).astype("f4")
    names, index = np.unique(owner, return_inverse=True)
    index = index.reshape(owner.shape)
    tall = ndimage.maximum(top, index, np.arange(len(names)))[index]
    weak = (.95 * (z / np.maximum(tall, 40 / cell)[:, :, None]) + 1.05 * fate[:, :, None]
            + .9 * noise(axes, (90, 90, 80), 1) + .5 * noise(axes, (35, 35, 30), 2)
            + .16 * noise(axes, (10, 10, 10), 3)).astype("f4")
    # The stadium has lost its roof, and the tower only its top.
    weak[stadium] = weak[stadium] * np.where(z * cell > 75, 1., .55) \
        + np.where(z * cell > 75, .45, 0)
    weak[tower] = -9
    stands = full & (weak <= THRESHOLD)
    cross = ndimage.generate_binary_structure(2, 1)
    for k in range(1, size[2]):
        stands[:, :, k] &= ndimage.binary_dilation(stands[:, :, k - 1], cross)
    stands[:, :, int(STUMP / cell):] &= ~tower[:, :, None]

    # Rubble lies where most fell, and a little around it.
    fell = (full & ~stands & ~tower[:, :, None]).sum(2).astype("f4") * cell / 5
    heap = ndimage.gaussian_filter(fell * .16, 1.6 * 5 / cell) \
        + ndimage.gaussian_filter(fell * .17, 5.5 * 5 / cell)
    heap = 13 * (1 - np.exp(-heap / 13))
    flat = [axes[0], axes[1], np.array([0.])]
    heap = heap * (.45 + 1.1 * noise(flat, (30, 30, 1), 4)[:, :, 0]
                   * (.6 + .8 * noise(flat, (10, 10, 1), 6)[:, :, 0])) * 5 * .4

    # Hand over whole columns of this square. The caller sorts them into chunks.
    state = np.where(stands, 2, np.where(full, 1, 0)).astype("u1")
    column = [np.round((origin[k] + np.arange(size[k]) * cell) / cell).astype(int) for k in (0, 1)]
    own = [(c * cell + cell / 2 >= low[k]) & (c * cell + cell / 2 < low[k] + SQUARE)
           for k, c in enumerate(column)]
    part = tuple(slice(o.argmax(), len(o) - o[::-1].argmax()) for o in own)
    return (int(cell), int(column[0][part[0]][0]), int(column[1][part[1]][0]), state[part],
            corner_codes(full, surface, middle)[:-1, :-1, :][part],
            np.clip(heap[part] * 8, 0, 255).astype("u1"))


def cells(folder):
    """The chunks of both sizes of cell, by their place."""
    base = level_ground(folder)

    def size(x, y):
        far = max(abs(-HALF + (v + .5) * SQUARE) for v in (x, y))
        return 5. if far < NEAR else 10.

    names = sorted(tuple(map(int, file.stem.split("_"))) for file in Path(folder).glob("*.npz"))
    levels = {5: {}, 10: {}}
    with ProcessPoolExecutor(8) as workers:
        for result in workers.map(wreck, [(folder, base, x, y, size(x, y)) for x, y in names]):
            if result is None:
                continue
            cell, gx, gy, state, codes, heap = result
            w, h = heap.shape
            for cx in range(gx // CHUNK, (gx + w - 1) // CHUNK + 1):
                for cy in range(gy // CHUNK, (gy + h - 1) // CHUNK + 1):
                    x0, x1 = max(gx, cx * CHUNK), min(gx + w, cx * CHUNK + CHUNK)
                    y0, y1 = max(gy, cy * CHUNK), min(gy + h, cy * CHUNK + CHUNK)
                    here = slice(x0 - gx, x1 - gx), slice(y0 - gy, y1 - gy)
                    there = (slice(x0 - cx * CHUNK, x1 - cx * CHUNK),
                             slice(y0 - cy * CHUNK, y1 - cy * CHUNK))
                    s, c, r = levels[cell].get((cx, cy), (
                        np.zeros((CHUNK, CHUNK, 0), "u1"), np.zeros((CHUNK, CHUNK, 1), "u1"),
                        np.zeros((CHUNK, CHUNK), "u1")))
                    used = np.flatnonzero(state[here].any((0, 1)))
                    top = int(used.max()) + 1 if len(used) else 0
                    more = ((0, 0), (0, 0), (0, max(0, top - s.shape[2])))
                    s, c = np.pad(s, more), np.pad(c, more)
                    s[(*there, slice(0, top))] = state[here][:, :, :top]
                    c[(*there, slice(0, top + 1))] = codes[here][:, :, :top + 1]
                    r[there] = heap[here]
                    levels[cell][cx, cy] = s, c, r
    return {cell: {k: v for k, v in sorted(chunks.items()) if v[0].any() or v[2].max() > 2}
            for cell, chunks in levels.items()}


# ---- Tracks, the highway and trains

def luck(a, b, c=0):
    return float(chance(*[np.array([int(v)]) for v in (a, b, c)], SEED)[0])


def spaced(points, step):
    """Points along a line, about `step` apart."""
    along = np.r_[0, np.cumsum(np.hypot(*np.diff(points, axis=0).T))]
    wanted = np.linspace(0, along[-1], max(2, int(round(along[-1] / step)) + 1))
    return np.stack([np.interp(wanted, along, points[:, i]) for i in (0, 1)], -1)


def side(line, i):
    """The direction across a line at one of its points."""
    d = line[min(len(line) - 1, i + 1)] - line[max(0, i - 1)]
    length = np.hypot(*d) or 1
    return np.array([-d[1] / length, d[0] / length])


def streets(centreline):
    """The middle of each street where cars could go, half its width and a number."""
    base = sqlite3.connect(f"file:{centreline}?mode=ro", uri=True)
    table = base.execute("select table_name from gpkg_contents").fetchone()[0]
    found = []
    for kind, name, blob in base.execute(
            f'select FEATURE_CODE_DESC, CENTRELINE_ID, geom from "{table}" order by CENTRELINE_ID'):
        # OpenStreetMap has the expressway, which stands on pillars.
        if not blob or kind not in STREETS or kind.startswith("Expressway"):
            continue
        for line in lines(blob):
            line = place(line)
            if (np.abs(line - MIDDLE) < NEAR + 400).all(1).any():
                found.append((line, STREETS[kind], int(name)))
    return found


class Wrecks:
    def __init__(self, scans):
        import laspy

        # The laser scan has the points of bridges in a class of their own.
        to, points = from_crs(2958), []
        for file in scans:
            scan = laspy.read(file)
            k = np.flatnonzero(np.asarray(scan.classification) == 17)[::9]
            flat = place(np.stack(to.transform(np.asarray(scan.x)[k], np.asarray(scan.y)[k]), -1))
            points.append(np.column_stack([flat, (np.asarray(scan.z)[k] - LAKE_LEVEL) / METRES]))
        self.bridges = np.concatenate(points)
        self.near = cKDTree(self.bridges[:, :2])
        self.surfaces = []

    def quad(self, corners, kind, along=((0, 0),) * 4):
        self.surfaces.append((kind, corners, along))

    def box(self, middle, ahead, right, up, kind):
        """All but the bottom."""
        middle, ahead, right, up = map(np.asarray, (middle, ahead, right, up))
        for face in (((-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)),
                     ((-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)),
                     ((1, 1, -1), (-1, 1, -1), (-1, 1, 1), (1, 1, 1)),
                     ((1, -1, -1), (1, 1, -1), (1, 1, 1), (1, -1, 1)),
                     ((-1, 1, -1), (-1, -1, -1), (-1, -1, 1), (-1, 1, 1))):
            self.quad([tuple(middle + ahead * i + right * j + up * k) for i, j, k in face], kind)

    def rails(self, points, name, tram):
        line = spaced(points, 24)
        half, kind = (3.2, TRAM) if tram else (4.4, TRACK)

        def bent(i):
            off = not tram and luck(i, name, 22) < FALLEN_SPANS * .3
            shift = (luck(i, name, 23) - .5) * 7 if off else 0
            return np.array([*(line[i] + side(line, i) * shift), .55 + abs(shift) * .18])

        def edge(p, across, way):
            return p[0] + across[0] * half * way, p[1] + across[1] * half * way, p[2]

        run = 0
        for i in range(len(line) - 1):
            length = np.hypot(*(line[i + 1] - line[i]))
            gone = luck(i, name, 21) < FALLEN_SPANS * .4 and luck(i, name, 24) < .55
            if not gone and not (tram and luck(i // 3, name, 25) < .4):
                a, b, u, v = bent(i), bent(i + 1), side(line, i), side(line, i + 1)
                self.quad([edge(a, u, 1), edge(a, u, -1), edge(b, v, -1), edge(b, v, 1)], kind,
                          ((half, run), (-half, run), (-half, run + length), (half, run + length)))
            run += length

    def road(self, points, name, lanes, raised):
        line = spaced(points, 14)
        half = (lanes * 3.6 + 2.4) / 1.2
        height = np.zeros(len(line))
        if raised:
            near = self.near.query_ball_point(line, 6)
            height = np.array([np.median(self.bridges[k, 2]) if len(k) > 4 else np.nan
                               for k in near])
            known = ~np.isnan(height)
            height = np.interp(np.arange(len(height)), np.flatnonzero(known), height[known]) \
                if known.any() else np.full(len(line), 15.)
            height = ndimage.gaussian_filter1d(np.clip(height, 6, 40), 1.2)

        def down(span):
            return raised and luck(span, name, 11) < FALLEN_SPANS

        def lifted(p, up):
            return p[0], p[1], p[2] + up

        run = 0
        for i in range(len(line) - 1):
            a, b, span = line[i], line[i + 1], i // 4
            length = np.hypot(*(b - a))
            u, v = side(line, i), side(line, i + 1)
            za, zb, roll = height[i], height[i + 1], 0
            start, run = run, run + length
            if down(span):
                # A span lies on the ground, or hangs from the pillar at one end.
                first = not down(span - 1) and luck(span, name, 4) < .6
                last = not down(span + 1) and luck(span, name, 5) < .6

                def sag(j, z):
                    g, low = (j - span * 4) / 4, 1.5 + luck(span, j, 2) * 2
                    if first == last:
                        return low
                    return z * (1 - g) + low * g if first else z * g + low * (1 - g)

                za, zb = sag(i, za), sag(i + 1, zb)
                roll = (luck(span, name, 6) - .5) * 5
                if luck(i, name, 8) < .32:
                    continue
            lift = 0 if raised else .3

            def edge(p, across, z, way):
                return (p[0] + across[0] * half * way, p[1] + across[1] * half * way,
                        max(.25, z + roll * way + lift))

            deck = [edge(a, u, za, -1), edge(a, u, za, 1), edge(b, v, zb, 1), edge(b, v, zb, -1)]
            self.quad([deck[1], deck[0], deck[3], deck[2]], ROAD,
                      ((half, start), (-half, start), (-half, run), (half, run)))
            if not raised:
                continue
            for x, y in ((0, 3), (2, 1)):
                self.quad([lifted(deck[x], -2.6), lifted(deck[y], -2.6), lifted(deck[y], 1.4),
                           lifted(deck[x], 1.4)], CONCRETE)
            for x, y in ((1, 0), (3, 2)):
                self.quad([lifted(deck[x], -2.6), lifted(deck[y], -2.6), deck[y], deck[x]],
                          CONCRETE)
            if i % 4 == 0 and height[i] > 7:
                self.pillars(a, u, half, height[i], name, span, down(span) and down(span - 1))

    def pillars(self, at, across, half, height, name, span, broken):
        z = (.35 + .5 * luck(span, name, 9) if broken else 1) * (height - 2.6)
        ahead = [across[1] * 1.6, -across[0] * 1.6, 0]
        for way in (-.62, .62) if half > 9 else (0,):
            self.box([at[0] + across[0] * half * way, at[1] + across[1] * half * way, z / 2], ahead,
                     [across[0] * 1.7, across[1] * 1.7, 0], [0, 0, z / 2], CONCRETE)
        if not broken:
            self.box([at[0], at[1], height - 3.6], ahead,
                     [across[0] * half * .95, across[1] * half * .95, 0], [0, 0, 1.2], CONCRETE)

    def car(self, kind, paint, middle, way, roll):
        """A railway car. The two numbers that a track has across and along it are here 64 for each
        paint and the way along the car, and ten times the height on its side. The roof has 12
        there, the ends 14, the floor and wheels 16."""
        long, wide, high, outline, _ = CARS[kind]
        ahead = np.array([math.cos(way), math.sin(way), 0])
        c, s = math.cos(roll), math.sin(roll)
        right = np.array([-ahead[1] * c, ahead[0] * c, s])
        up = np.array([ahead[1] * s, -ahead[0] * s, c])
        middle = np.array(middle, float)

        def at(i, j, k):
            return tuple(middle + ahead * i * long / 2 + right * j * wide / 2
                         + up * (k - .5) * high)

        ring = [(-j, k) for j, k in outline] + [(j, k) for j, k in outline[::-1]]
        start = 64 * paint
        for n, ((j, k), (m, q)) in enumerate(zip(ring, ring[1:])):
            low, top = (12, 12) if n == len(outline) - 1 else (k * 10, q * 10)
            self.quad([at(-1, j, k), at(1, j, k), at(1, m, q), at(-1, m, q)], TRAIN,
                      ((start, low), (start + long, low), (start + long, top), (start, top)))
        for i in (-1, 1):
            for n in range(len(outline) - 1):
                (j, k), (m, q) = outline[n], outline[n + 1]
                self.quad([at(i, -j, k), at(i, j, k), at(i, m, q), at(i, -m, q)], TRAIN,
                          ((start, 14),) * 4)
        j, k = outline[0]
        self.quad([at(-1, -j, k), at(-1, j, k), at(1, j, k), at(1, -j, k)], TRAIN,
                  ((start, 16),) * 4)
        # Wheels, which show below a car and on one that lies on its side.
        for truck in (-.68, .68):
            under = middle + ahead * truck * long / 2 - up * (high / 2 + .7)
            for face in ((right * wide * .36, ahead * 4), (ahead * 4, right * wide * .36)):
                for sign in (-1, 1):
                    out, along = face[0] * sign, face[1]
                    self.quad([tuple(under + out + along * i + up * .7 * k)
                               for i, k in ((-1, -1), (1, -1), (1, 1), (-1, 1))],
                              TRAIN, ((start, 16),) * 4)

    def trains(self, tracks, stands):
        """The trains of the last day. `tracks` has the points of each track, whether GO Transit
        runs on it and a number. `stands` tells whether a ruin stands at a place."""
        taken = collections.defaultdict(list)

        def body(p, way, long):
            d = np.array([math.cos(way), math.sin(way)])
            return [p + d * long * i for i in (-.42, -.21, 0, .21, .42)]

        def free(points, way, room=5.4):
            aside = np.array([-math.sin(way), math.cos(way)]) * 2.5
            for q in points:
                if (np.abs(q - MIDDLE) > HALF - 60).any() \
                        or any(stands(q + aside * j) for j in (-1, 0, 1)):
                    return False
                x, y = (q // 16).astype(int)
                for i in (-1, 0, 1):
                    for j in (-1, 0, 1):
                        if any(np.hypot(*(q - o)) < room for o in taken[x + i, y + j]):
                            return False
            return True

        cars = 0
        for line, go, name in tracks:
            along = np.r_[0, np.cumsum(np.hypot(*np.diff(line, axis=0).T))]

            def spot(s):
                p = np.array([np.interp(s, along, line[:, k]) for k in (0, 1)])
                q = np.array([np.interp(s + 6, along, line[:, k]) for k in (0, 1)])
                o = np.array([np.interp(s - 6, along, line[:, k]) for k in (0, 1)])
                return p, math.atan2(*(q - o)[::-1])

            s, train = 20 + 300 * luck(name, 31), 0
            while s < along[-1] - 60:
                train += 1
                kind = COACH if go and luck(name, train, 32) < .85 else BOXCAR
                long, wide, high, _, (few, many) = CARS[kind]
                count = few + int(luck(name, train, 33) * (many - few + 1))
                # Where it broke apart, if it did.
                wreck = luck(name, train, 34) < .75
                torn = luck(name, train, 35) * count
                for i in range(count):
                    s += long / 2 + .8
                    if s > along[-1] - long / 2:
                        break
                    p, way = spot(s)
                    s += long / 2 + .8
                    near = max(0, 1 - abs(i + .5 - torn) / 4.5) if wreck else 0
                    if near > .5 and luck(name, train * 64 + i, 42) < .3:
                        continue
                    paint = PAINTS[kind][int(luck(name, train * 64 + i, 36) * len(PAINTS[kind]))]
                    # Cars fold up where it broke, and some fall over. The rest are on the rails.
                    for force in (near, near * .4, 0):
                        fold = (-1) ** i * force * (.35 + .75 * luck(name, train * 64 + i, 37))
                        off = force * (luck(name, train * 64 + i, 38) - .5) * 14
                        over = force > .3 and luck(name, train * 64 + i, 39) < .5
                        at = p + np.array([-math.sin(way), math.cos(way)]) * off
                        points = body(at, way + fold, long)
                        if free(points, way + fold, 7 if over else 5.4):
                            break
                    else:
                        continue
                    lean = (.06 + .16 * force) * (luck(name, train * 64 + i, 40) - .5)
                    roll = math.copysign(math.pi / 2 - .1, lean) if over else lean
                    height = wide / 2 + .2 if over else high / 2 + (1.9 if force == 0 else 1.1)
                    self.car(kind, paint, [*at, height], way + fold, roll)
                    cars += 1
                    for q in points:
                        taken[tuple((q // 16).astype(int))].append(q)
                s += 60 + 900 * luck(name, train, 41) ** 2
        print(cars, "railway cars", flush=True)

    def vehicle(self, size, paint, middle, way, burnt):
        """A car, van, truck or bus. See car() for the numbers of its surfaces."""
        long, wide, high, cabin = size
        ahead = np.array([math.cos(way), math.sin(way)])
        right = np.array([-ahead[1], ahead[0]])
        start = 64 * paint

        def shell(first, last, side, low, top, slope, v):
            """`slope` is how much shorter and narrower it is on top."""
            def at(i, j, k):
                x = (first if i < 0 else last) - i * slope * k
                p = middle + ahead * x + right * j * (side - slope * .4 * k)
                return p[0], p[1], top if k else low

            self.quad([at(-1, -1, 1), at(1, -1, 1), at(1, 1, 1), at(-1, 1, 1)], TRAIN,
                      ((start, 12),) * 4)
            for a, b in (((-1, -1), (1, -1)), ((1, 1), (-1, 1)), ((1, -1), (1, 1)),
                         ((-1, 1), (-1, -1))):
                self.quad([at(*a, 0), at(*b, 0), at(*b, 1), at(*a, 1)], TRAIN,
                          ((start, v), (start + long, v), (start + long, v + 3), (start, v + 3)))

        half, low = long / 2, .15 if burnt else .45
        body = high * (.55 if cabin else 1)
        shell(-half, half, wide / 2, low, low + body, .15, 0 if cabin else 4)
        if cabin:
            shell(-half * .62, half * .38, wide / 2 - .15, low + body, low + high, .7, 4)

    def traffic(self, streets, stands):
        """What was left on the streets. See streets()."""
        sizes = [((7.6, 3.1, 2.5, True), .78), ((8.6, 3.3, 3.2, True), .1),
                 ((14, 4.1, 5.4, False), .08), ((20.3, 4.3, 5.2, False), .04)]
        count = 0
        for line, half, name in streets:
            along = np.r_[0, np.cumsum(np.hypot(*np.diff(line, axis=0).T))]

            def far(s):
                """From the edge of Mega-Primus."""
                return np.hypot(*np.maximum(np.abs(
                    [np.interp(s, along, line[:, k]) - MIDDLE for k in (0, 1)]) - MIDDLE, 0))

            # Some streets were jammed, others almost empty.
            jam = luck(name, 51) ** 2
            s = 12 + 40 * luck(name, 52)
            n = 0
            while s < along[-1] - 10:
                n += 1
                # Most stand near the city, where the game looks.
                near = max(0, 1 - far(s) / 1700)
                s += 9.5 + (8 + 190 * (1 - jam) * (1 - near) + 34 * near) * luck(name, n, 53)
                p = np.array([np.interp(s, along, line[:, k]) for k in (0, 1)])
                q = np.array([np.interp(s + 3, along, line[:, k]) for k in (0, 1)])
                # The ruins further out are too far away to see a car.
                if s > along[-1] - 10 or np.abs(p - MIDDLE).max() > NEAR + 400 or (q == p).all():
                    continue
                way = math.atan2(*(q - p)[::-1])
                lane = -1 if luck(name, n, 54) < .5 else 1
                parked = luck(name, n, 55) < .45
                off = lane * (half - 2.2 if parked else half * (.2 + .35 * luck(name, n, 56)))
                at = p + np.array([-math.sin(way), math.cos(way)]) * off
                pick, k = luck(name, n, 57), 0
                while pick >= sizes[k][1] and k < len(sizes) - 1:
                    pick -= sizes[k][1]
                    k += 1
                turn = (luck(name, n, 58) - .5) * (.12 if parked else 1.1 * luck(name, n, 59))
                nose = np.array([math.cos(way + turn), math.sin(way + turn)]) * sizes[k][0][0] / 2
                if any(stands(r) for r in (at, at + nose, at - nose)):
                    continue
                burnt = luck(name, n, 60) < .35
                # Burnt out, white, grey, red, blue, yellow.
                paint = 4 if burnt else 5 + int(luck(name, n, 61) ** 1.5 * 5)
                self.vehicle(sizes[k][0], paint, at, way + turn, burnt)
                count += 1
        print(count, "vehicles", flush=True)

    def mast(self):
        """The top of the CN Tower, in pieces beside it."""
        reach, f = 74, FALL
        for i in range(5):
            half, wide = 20 + 9 * luck(i, 9), 6 - .9 * i
            reach += half
            off = (luck(i, 3) - .5) * 16
            self.box([TOWER[0] + f[0] * reach - f[1] * off, TOWER[1] + f[1] * reach + f[0] * off,
                      wide * .8 + 2], [f[0] * half, f[1] * half, (luck(i, 5) - .5) * 5],
                     [-f[1] * wide, f[0] * wide, 0], [0, 0, wide * .8], CONCRETE)
            reach += half + 7


def joined(ways):
    """Tracks as long as they go on without a sharp turn. The map parts them at each switch."""
    ends = collections.defaultdict(list)
    for i, (line, _, _) in enumerate(ways):
        for end in (0, -1):
            ends[tuple(np.round(line[end], 2))].append((i, end))
    used, found = set(), []
    for i in sorted(range(len(ways)), key=lambda i: -len(ways[i][0])):
        if i in used:
            continue
        used.add(i)
        line, go, name = ways[i]
        for _ in range(2):
            while True:
                ahead = line[-1] - line[-2]
                best = None
                for j, end in ends[tuple(np.round(line[-1], 2))]:
                    if j in used or ways[j][1] != go:
                        continue
                    more = ways[j][0] if end == 0 else ways[j][0][::-1]
                    step = more[1] - more[0]
                    turn = ahead @ step / (np.hypot(*ahead) * np.hypot(*step) or 1)
                    if turn > .96 and (best is None or turn > best[0]):
                        best = turn, j, more
                if best is None:
                    break
                used.add(best[1])
                line = np.concatenate([line, best[2][1:]])
            line = line[::-1]
        found.append((line, go, name))
    return found


def standing(levels):
    """Whether a ruin stands on the ground at a place."""

    def stands(p):
        for cell, chunks in levels.items():
            x, y = (int(v // cell) for v in p)
            chunk = chunks.get((x // CHUNK, y // CHUNK))
            if chunk and (chunk[0][x % CHUNK, y % CHUNK, :math.ceil(12 / cell)] == 2).any():
                return True
        return False

    return stands


def transport(answer, scans, levels, streets):
    """Tracks, roads and what stands on them, as the file has them."""
    wrecks = Wrecks(scans)
    to = from_crs(4326)
    ways = []
    for element in json.loads(answer.read_text())["elements"]:
        # The same damage, whatever else has changed in OpenStreetMap.
        name = element["id"] & 0x7fffffff
        tags = element.get("tags", {})
        points = [p for p in element.get("geometry", []) if p]
        if len(points) < 2 or tags.get("tunnel", "no") != "no":
            continue
        points = place(np.stack(to.transform([p["lon"] for p in points],
                                             [p["lat"] for p in points]), -1))
        if not (np.abs(points - MIDDLE) < HALF - 60).all(1).any():
            continue
        rail = tags.get("railway")
        if rail in ("rail", "disused", "abandoned", "tram", "light_rail"):
            wrecks.rails(points, name, rail in ("tram", "light_rail"))
            if rail == "rail":
                # GO Transit runs on all but the freight line in the north and the spurs.
                ways.append((points, tags.get("service") != "spur"
                             and "North Toronto" not in tags.get("name", ""), name))
        elif tags.get("highway") in ("motorway", "motorway_link"):
            lanes = int(re.match(r"\d+", tags.get("lanes", "1") or "1")[0])
            wrecks.road(points, name, lanes, tags.get("bridge", "no") != "no")
    wrecks.trains(joined(ways), standing(levels))
    wrecks.traffic(streets, standing(levels))
    wrecks.mast()
    corners = np.array([p for _, p, _ in wrecks.surfaces])
    corners[..., :2] -= MIDDLE
    along = np.array([u for _, _, u in wrecks.surfaces])
    # The pattern of a road or track repeats every 60 units.
    along[..., 1] -= np.floor(along[:, :1, 1] / 60) * 60
    data = np.zeros(len(corners), np.dtype(
        [("kind", "<i2"), ("corners", "<i2", (4, 3)), ("along", "<i2", (4, 2))]))
    data["kind"] = [kind for kind, _, _ in wrecks.surfaces]
    data["corners"] = np.round(corners * 4).clip(-32767, 32767)
    data["along"] = np.round(along * 16)
    data = data[(np.abs(corners[..., :2]) < HALF - 8).all((1, 2))]
    return struct.pack("<i", len(data)) + data.tobytes()


def main(sources, out):
    sources = Path(sources)

    def find(pattern):
        found = sorted(sources.glob(pattern))
        if not found:
            sys.exit(f"{sources} has no {pattern}")
        return found

    centreline, answer = find("centreline.gpkg")[0], find("transport.json")[0]
    massing, meshes = find("massing/**/*.shp")[0], find("multipatch/**/*.gdb")[0]
    scans = find("lidar/*.laz")
    ground = ground_map(centreline, massing)
    print("ground", flush=True)
    with tempfile.TemporaryDirectory() as folder:
        extract(meshes, folder)
        levels = cells(folder)
    head = [b"TOR2", struct.pack("<2i", SIDE, HALF)]
    states, codes, heaps = [], [], []
    for cell, chunks in levels.items():
        print(len(chunks), "chunks with cells of", cell, flush=True)
        head.append(struct.pack("<2i", cell, len(chunks)))
        for (x, y), (state, code, heap) in chunks.items():
            head.append(struct.pack("<2hH", x, y, state.shape[2]))
            states.append(state.transpose(2, 1, 0).tobytes())
            codes.append(code.transpose(2, 1, 0).tobytes())
            heaps.append(heap.T.tobytes())
    packed = zlib.compress(b"".join([*head, ground, *states, *codes, *heaps,
                                     transport(answer, scans, levels, streets(centreline))]), 9)
    Path(out).write_bytes(packed)
    print(f"{len(packed) / 1e6:.2f} MB")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
