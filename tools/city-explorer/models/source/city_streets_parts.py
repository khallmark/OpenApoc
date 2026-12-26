"""The paved streets, parts 14 to 30 and 43 to 51. Cars ride on them, so keep every surface.

straight, tee and crossing are pictures of road, with u along it from 0 to 32 and v
across it from -16 to 16. girder is the ribbed trim, with u in ribs and v down it.

  blender -b -t 2 --factory-startup --python-exit-code 1 -P source/city_streets_parts.py
"""

import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

TOP, DEPTH = 2, 2
# Quarter turns of the tees and of the bends, whose curve starts around (-16, -16).
TEES = {26: 0, 27: 1, 28: 2, 29: 3, 43: 0, 44: 1, 45: 2, 46: 3}
BENDS = {22: 0, 23: 2, 24: 1, 25: 3}
CROSSINGS = (30, 47)
RAISED = (19, 43, 44, 45, 46, 47, 48, 49, 50, 51)


def turn(x, y, k):
    return ((x, y), (-y, x), (-x, -y), (y, -x))[k % 4]


def mapped(name, *places):
    """Paint the four corners of one face with these places in the picture."""
    corner = iter(places)
    return name, lambda *_: next(corner)


def bend(part, k):
    """Sweep the straight road round a corner and fan its outer sidewalk to the square edge."""
    def quad(points, *places):
        part.quad(*((*turn(x, y, k), TOP) for x, y in points), mapped("straight", *places))

    def arc(i, r):
        a = i * math.pi / 48
        return r * math.cos(a) - 16, r * math.sin(a) - 16

    def edge(i):
        return (16, 32 * i / 12 - 16) if i <= 12 else (16 - 32 * (i - 12) / 12, 16)

    for i in range(24):
        j = i + 1
        quad((arc(i, 0), arc(i, 5), arc(j, 5), arc(j, 0)),
             (4, -16), (i / 3, -11), (j / 3, -11), (4, -16))
        for r, s in ((5, 14), (14, 18), (18, 27)):
            quad((arc(i, r), arc(i, s), arc(j, s), arc(j, r)),
                 (i, r - 16), (i, s - 16), (j, s - 16), (j, r - 16))
        u = (i % 12) * 8 / 3
        v = u + 8 / 3
        quad((arc(i, 27), edge(i), edge(j), arc(j, 27)), (u, 11), (u, 16), (v, 16), (v, 11))


def street(tile):
    part = Part(f"scenery-{tile}")
    if tile in BENDS:
        bend(part, BENDS[tile])
    else:
        picture = "tee" if tile in TEES else "crossing" if tile in CROSSINGS else "straight"
        k = TEES.get(tile, 0 if tile in CROSSINGS else tile % 2)

        def road(x, y, z):
            along, across = turn(x, y, k)
            return along + 16, across

        part.quad((-16, -16, TOP), (16, -16, TOP), (16, 16, TOP), (-16, 16, TOP), (picture, road))
    # The code turned a bend together with its sides, so start them at the same corner.
    for i in range(4):
        a, b = (turn(x, -16, i + BENDS.get(tile, 0)) for x in (-16, 16))
        paint = mapped("girder", (0, 0), (8, 0), (8, 1), (0, 1)) if tile in RAISED else 26
        part.quad((*a, TOP), (*b, TOP), (*b, TOP - DEPTH), (*a, TOP - DEPTH), paint)
    if tile == 19:
        for x in (-12, 12):
            for y in (-9, 9):
                leg(part, x, y)
    if tile == 18:
        for i in (-1, 1):
            for j in (-1, 1):
                strut(part, i, j)
    return part


def leg(part, x, y):
    """A post from the road up to the deck of the level above."""
    ring = [(x + 1.8 * i, y + 1.8 * j) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    for i, (ink, light) in enumerate(((84, .86), (85, .83), (81, 1), (79, .97))):
        a, b = ring[i], ring[(i + 1) % 4]
        part.quad((*a, TOP), (*b, TOP), (*b, 16), (*a, 16), ink, light)



def strut(part, i, j):
    """A ribbed leg that leans outwards along y. Its top is the foot of crosshead 949 in
    city_supports_parts.py. The painted leg leans further, but the voxels stand upright."""
    low, high, r, s, rib = 7.7, 11.7, 9, 10.4, 12.6
    ring = [(low, low), (high, low), (high, r), (rib, r), (rib, s), (high, s),
            (high, high), (s, high), (s, rib), (r, rib), (r, high), (low, high)]
    if i * j < 0:
        ring.reverse()
    for (x, y), (X, Y) in zip(ring, ring[1:] + ring[:1]):
        a, b = (i * x, j * y), (i * X, j * Y)
        foot = [(p, q + j * (.8 if abs(q) == rib else 1.3)) for p, q in (a, b)]
        across, along = b[1] - a[1], a[0] - b[0]    # Where the face looks
        bright = along > 0 or across < 0
        light = (1 if along > 0 else .86) if along else (.87 if across > 0 else .97)
        if rib in (x, y) and rib in (X, Y):
            ink = 78 if bright else 85
        elif rib in (x, y, X, Y):
            ink = 80 if bright else 84
        else:
            ink = 80 if bright else 83
        part.quad((*foot[0], TOP), (*foot[1], TOP), (*b, 16), (*a, 16), ink, light)
    for x, X, y, Y in ((low, high, low, high), (high, rib, r, s), (r, s, high, rib)):
        corners = [(i * x, j * y, 16), (i * X, j * y, 16), (i * X, j * Y, 16), (i * x, j * Y, 16)]
        part.quad(*corners[::i * j], 77)


export("city-streets.glb", [street(tile) for tile in (*range(14, 31), *range(43, 52))])
