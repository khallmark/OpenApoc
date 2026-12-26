"""Grass banks of the City, original map parts 60 to 71.

Terrain: the corner heights, the diagonals and the soil sides are fixed. The pictures
are `grass` (sprite 60), `grassalong` (sprite 61) and `soil` (sprite 2).

blender -b -t 2 --factory-startup --python-exit-code 1 -P source/city_hills_parts.py
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

CORNERS = (-16, -16), (16, -16), (16, 16), (-16, 16)
# The height of the ground at each corner, read from the original voxels.
HEIGHTS = {
    60: (16, 0, 0, 16), 61: (16, 16, 0, 0), 62: (0, 16, 16, 0), 63: (0, 0, 16, 16),  # Straight banks
    64: (0, 0, 16, 0), 65: (0, 0, 0, 16), 66: (0, 16, 0, 0), 67: (16, 0, 0, 0),  # One corner up
    68: (16, 0, 16, 16), 69: (16, 16, 16, 0), 70: (16, 16, 0, 16), 71: (0, 16, 16, 16),  # One corner down
}


def texel(x, y, z):
    return 32 + x - y, 32 + (x + y) / 2 - z


# Sprites 60 and 61 show the banks that fall towards +X and +Y. Those that fall away show
# little of their own grass, so each takes the picture of nearly its brightness. The light
# makes up the rest: the median of the sprites' own grass over that of the picture.
# Both faces take the same texel along a fold, whichever sides meet there.
TOWARDS_X = ("grass", lambda x, y, z: texel(16 - 2 * z, y, z)), 1
TOWARDS_Y = ("grassalong", lambda x, y, z: texel(x, 16 - 2 * z, z)), 1
AWAY_X = ("grassalong", lambda x, y, z: texel(-y, 16 - 2 * z, z)), 1.06
AWAY_Y = ("grass", lambda x, y, z: texel(16 - 2 * z, -x, z)), 1.09
SOIL = ("soil", texel)
SOIL_BEHIND = ("soil", lambda x, y, z: texel(-x, -y, z))


def grass(a, b, c):
    """Picture and light of a grass face, by the side it falls to."""
    (ux, uy, uz), (vx, vy, vz) = ([q - p for p, q in zip(a, d)] for d in (b, c))
    x, y = uy * vz - uz * vy, uz * vx - ux * vz
    if x:
        return TOWARDS_X if x > 0 else AWAY_X
    return TOWARDS_Y if y > 0 else AWAY_Y


def bank(tile, heights):
    part = Part(f"scenery-{tile}")
    ground = [(x, y, z) for (x, y), z in zip(CORNERS, heights, strict=True)]
    if tile < 64:
        part.quad(*ground, *grass(*ground[:3]))
    else:
        # The fold runs through the corner that differs from the other three.
        n = heights.index(16 if tile < 68 else 0)
        a, b, c, d = ground[n:] + ground[:n]
        part.quad(a, b, c, c, *grass(a, b, c))
        part.quad(a, c, d, d, *grass(a, c, d))
    # A road can cut across the bank and bare the side below its incline.
    for i, a in enumerate(ground):
        b = ground[(i + 1) % 4]
        if a[2] or b[2]:
            part.quad(a, b, (*b[:2], 0), (*a[:2], 0), SOIL_BEHIND if i in (0, 3) else SOIL)
    return part


export("city-hills.glb", [bank(tile, heights) for tile, heights in HEIGHTS.items()])
