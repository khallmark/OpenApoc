"""Build the old district's worn streets, map parts 178 to 193.

Cars ride on these faces, so each corner, UV and light is that of street() and
streetBend() in ../../modules.js. A part here includes the turn that its number
had there. The two pictures take a place on the road, in map units: the distance
along the street from 0 to 32 and across it from -16 to 16.

  blender -b -t 2 --factory-startup --python-exit-code 1 -P source/city_lanes_parts.py
"""

import sys
from math import cos, pi, sin
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

TOP, KERB = 2, 87


def turn(x, y, k):
    return [(x, y), (-y, x), (-x, -y), (y, -x)][k]


def edges(part, first=0):
    corners = [(*turn(-16, -16, (first + i) % 4), TOP) for i in range(4)]
    for a, b in zip(corners, corners[1:] + corners[:1]):
        part.quad(a, b, (*b[:2], 0), (*a[:2], 0), KERB)


def flat(number, picture, k):
    """A straight street or a tee: one face, with the picture turned on it."""
    def place(x, y, z):
        s, w = turn(x, y, k)
        return s + 16, w

    part = Part(f"scenery-{number}")
    part.quad((-16, -16, TOP), (16, -16, TOP), (16, 16, TOP), (-16, 16, TOP), (picture, place))
    edges(part)
    return part


def bend(number, k):
    """A quarter turn around a corner of the tile. The outer sidewalk fans out to the square edge."""
    part = Part(f"scenery-{number}")

    def arc(i, r):
        return r * cos(i * pi / 48) - 16, r * sin(i * pi / 48) - 16

    def edge(i):
        return (16, 32 * i / 12 - 16) if i <= 12 else (16 - 32 * (i - 12) / 12, 16)

    def strip(points, places):
        # The two inner corners of the first strip share one point, so take the places by order.
        order = iter(places)
        part.quad(*[(*turn(x, y, k), TOP) for x, y in points], ("oldstraight", lambda *_: next(order)))

    for i in range(24):
        j = i + 1
        strip([arc(i, 0), arc(i, 5), arc(j, 5), arc(j, 0)], [(4, -16), (i / 3, -11), (j / 3, -11), (4, -16)])
        for r, R in ((5, 14), (14, 18), (18, 27)):
            strip([arc(i, r), arc(i, R), arc(j, R), arc(j, r)],
                  [(i, r - 16), (i, R - 16), (j, R - 16), (j, r - 16)])
        u = (i % 12) * 8 / 3
        v = u + 8 / 3
        strip([arc(i, 27), edge(i), edge(j), arc(j, 27)], [(u, 11), (u, 16), (v, 16), (v, 11)])
    edges(part, k)
    return part


export("city-lanes.glb",
       [flat(t, "oldstraight", t % 2) for t in range(178, 186)]
       + [bend(186 + i, k) for i, k in enumerate((0, 2, 1, 3))]
       + [flat(190 + k, "oldtee", k) for k in range(4)])
