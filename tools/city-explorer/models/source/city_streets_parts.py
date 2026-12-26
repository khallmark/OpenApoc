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
    return part


def leg(part, x, y):
    """A post from the road up to the deck of the level above."""
    ring = [(x + 1.8 * i, y + 1.8 * j) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    for i, (ink, light) in enumerate(((84, .86), (85, .83), (81, 1), (79, .97))):
        a, b = ring[i], ring[(i + 1) % 4]
        part.quad((*a, TOP), (*b, TOP), (*b, 16), (*a, 16), ink, light)


export("city-streets.glb", [street(tile) for tile in (*range(14, 31), *range(43, 52))])
