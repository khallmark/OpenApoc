"""Build the old district's worn streets, map parts 178 to 193.

Cars ride on these faces, so each corner, UV and light is that of street() and
streetBend() in ../../modules.js. A part here includes the turn that its number
had there. The two pictures take a place on the road, in map units: the distance
along the street from 0 to 32 and across it from -16 to 16.

184 and 185 also carry the foot of a scaffold, which street() never drew. Part 211
stands on it, so the posts, rail and inks are those of scaffold() in vegetation.js.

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


def frustum(part, x, y, w, z, X, Y, W, Z, cap=None):
    """A bar with a square section, as in modules.js. Its ends stay open without a cap."""
    low, high = ([(a + i * r, b + j * r, h) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
                 for a, b, r, h in ((x, y, w, z), (X, Y, W, Z)))
    for i, (ink, light) in enumerate(((147, .86), (145, .83), (143, 1), (144, .97))):
        j = (i + 1) % 4
        part.quad(low[i], low[j], high[j], high[i], ink, light)
    if cap is not None:
        part.quad(*high, cap)


def frames(part, k):
    """A braced frame on either kerb, from the road to the top of the level."""
    side, post, rail, half, top = 11, .78, 15.2, .35, 16
    inner = side - post
    for turned in (k, k + 2):  # Both sides of the street
        def at(u, v, z):
            return *turn(u, v, turned), z

        def bar(u, w, z, U, W, Z, cap=None):
            frustum(part, *turn(u, side, turned), w, z, *turn(U, side, turned), W, Z, cap)

        for s in (-1, 1):
            bar(s * side, post, TOP, s * side, post, top, 144)
            # A leg from the foot of the post to the middle of the rail, then a brace from
            # the top corner that ends inside the leg. Unequal widths keep their faces apart.
            foot, middle = inner - .32, .4
            bar(s * foot, .32, TOP, s * middle, .32, rail)
            z = (TOP + rail) / 2
            bar(s * (foot + middle) / 2, .26, z, s * (inner - .26), .26, rail)
        near, far = side - half, side + half
        part.quad(at(-inner, near, rail), at(inner, near, rail), at(inner, near, top), at(-inner, near, top), 145)
        part.quad(at(inner, far, rail), at(-inner, far, rail), at(-inner, far, top), at(inner, far, top), 145)
        part.quad(at(-inner, near, top), at(inner, near, top), at(inner, far, top), at(-inner, far, top), 144)
        part.quad(at(-inner, far, rail), at(inner, far, rail), at(inner, near, rail), at(-inner, near, rail), 145, .83)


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


straight = [flat(t, "oldstraight", t % 2) for t in range(178, 186)]
for k, part in enumerate(straight[6:]):
    frames(part, k)
export("city-lanes.glb",
       straight
       + [bend(186 + i, k) for i, k in enumerate((0, 2, 1, 3))]
       + [flat(190 + k, "oldtee", k) for k in range(4)])
