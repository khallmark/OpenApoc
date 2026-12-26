"""Five odd parts of the City's roads: three narrow decks, the old district's
crossroads and the entrance wing of the concourse.

blender -b -t 2 --factory-startup --python-exit-code 1 -P source/city_oddments_parts.py
"""

import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

ROAD, HALF = 2, 11  # The height of a road, and half the width of a deck


def face(part, corners, out, paint, light=1):
    """Add a quad, turned so that it faces `out`."""
    a, b, _, d = corners
    p, q = [b[i] - a[i] for i in range(3)], [d[i] - a[i] for i in range(3)]
    n = (p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0])
    if sum(i * j for i, j in zip(n, out)) < 0:
        corners = corners[::-1]
    part.quad(*corners, paint, light)


def pinned(corners, places, picture):
    """Paint each corner with its own place in a picture, whichever way round the quad goes."""
    at = dict(zip(corners, places, strict=True))
    return picture, lambda *p: at[p]


def under(point):
    x, y, z = point
    return x, y, z - ROAD


def deck(name, point, lanes, steps, ribs, turns=0):
    """Sweep a deck exactly as city_bridges_parts.py does, so that the two meet unseen.

    point(s, w) is on its surface, s along and w across the road.
    """
    part = Part(name)

    def add(points, picture, places):
        for _ in range(turns):
            points = [(-y, x, z) for x, y, z in points]
        part.quad(*points, pinned(points, places, picture) if places else picture)

    for i in range(steps):
        s, e = (32 * j / steps - 16 for j in (i, i + 1))
        for left, right, picture, place in lanes:
            corners = [(s, left), (e, left), (e, right), (s, right)]
            add([point(*c) for c in corners], picture, [place(i, *c) for c in corners])
        add([under(point(*c)) for c in ((s, -HALF), (e, -HALF), (e, HALF), (s, HALF))], 86, None)
        for w in (-HALF, HALF):
            a, b = point(s, w), point(e, w)
            u, v = (ribs(w) * j / steps for j in (i, i + 1))
            add([a, b, under(b), under(a)], "girder", [(u, 0), (v, 0), (v, 1), (u, 1)])
    return part


def straight_deck():
    """33: the deck 31, where a people tube or a span crosses above it.

    The sprite has a shadow painted on. It is left out, as on 34: the renderer casts its own.
    """
    return deck("scenery-33", lambda s, w: (s, w, ROAD),
                [(-HALF, HALF, "straight", lambda i, s, w: (16 + s, w))], 4, lambda w: 8)


def fourth_bend():
    """42: the bend 39 after three quarter turns, from -x to +y."""

    def point(s, w):
        a = (s + 16) * math.pi / 64
        return (16 + w) * math.cos(a) - 16, (16 + w) * math.sin(a) - 16, ROAD

    def place(i, s, w):
        # The arc fits three repeats of the dashes, each 8 long.
        x, y, _ = point(s, w)
        return 48 * math.atan2(y + 16, x + 16) / math.pi - 8 * (i // 8), math.hypot(x + 16, y + 16) - 16

    lanes = [(left, right, "road", place) for left, right in ((-HALF, -2), (-2, 2), (2, HALF))]
    return deck("scenery-42", point, lanes, 24, lambda w: math.floor((16 + w) * math.pi / 8 + .5), 3)


def bank_road():
    """53: the road down a bank from -y to +y, which is 52 with x and y swapped.

    A swap mirrors the shape, so its faces are turned to look outwards again. The
    dashes and ribs run as on the other decks along y, and the grass is that of the
    slopes 61 on both sides. Like 52, the deck lies up to 2 above its voxels to
    meet the road above the bank at 18.
    """
    part = Part("scenery-53")
    part.quad((-16, -16, 16), (16, -16, 16), (16, 16, 0), (-16, 16, 0),
              ("grassalong", lambda x, y, z: (32 + x - y, 32 + (x + y) / 2 - z)))
    for i in range(4):
        y, Y = 8 * i - 16, 8 * i - 8
        z, Z = 10 - y / 2, 10 - Y / 2
        part.quad((-HALF, y, z), (HALF, y, z), (HALF, Y, Z), (-HALF, Y, Z),
                  ("straight", lambda x, y, z: (16 - y, x)))
        for x in (-HALF, HALF):
            a, b, u, v = (x, y, z), (x, Y, Z), 2 * i, 2 * i + 2
            corners = [a, b, under(b), under(a)]
            face(part, corners, (x, 0, 0), pinned(corners, [(u, 0), (v, 0), (v, 1), (u, 1)], "girder"))
    return part


def old_crossroads():
    """194: the crossroads of the worn streets 178 to 193."""
    part = Part("scenery-194")
    part.quad((-16, -16, ROAD), (16, -16, ROAD), (16, 16, ROAD), (-16, 16, ROAD),
              ("tile", lambda x, y, z: (32 + .95 * (x - y), 30.5 + .95 * (x + y) / 2)))
    for x, y, X, Y in ((-16, -16, 16, -16), (16, -16, 16, 16), (16, 16, -16, 16), (-16, 16, -16, -16)):
        part.quad((x, y, 0), (X, Y, 0), (X, Y, ROAD), (x, y, ROAD), 87)
    return part


def entrance_wing():
    """230: the ground floor of the wing that a street enters, in front of 934."""
    part = Part("scenery-230")
    wide, inner, depth = 14.5, 10.5, 0
    lintel, fascia = 10, 11.5  # Eight units over the road: too low for a hoverbike

    def corner(side, r):
        """The rounded front corner, from the front to the side."""
        return [(side * (inner + r * math.sin(i * math.pi / 8)), 12 + r * math.cos(i * math.pi / 8))
                for i in range(5)]

    def wall(a, b, z, Z, out, paint, light=1):
        face(part, [(*a, z), (*b, z), (*b, Z), (*a, Z)], (*out, 0), paint, light)

    def flat(points, z, out, paint, light=1):
        face(part, [(*p, z) for p in points], (0, 0, out), paint, light)

    # The lower front stands .8 behind the white fascia and the plinth.
    for side in (-1, 1):
        full, set_back = corner(side, 4), corner(side, 3.2)
        for i in range(4):
            a, b, c, d = full[i], full[i + 1], set_back[i + 1], set_back[i]
            out = (side * (i + .5), 3.5 - i)
            light = (1, .97, .92, .87)[i]
            wall(a, b, 0, ROAD, out, 26, light)
            wall(d, c, ROAD, lintel, out, (190, 189, 190, 191)[i], light)
            wall(d, c, lintel, fascia, out, 188, light)
            wall(a, b, fascia, 16, out, 16, light)
            flat((a, b, c, d), ROAD, 1, 25)
            flat((a, b, c, d), fascia, -1, 21, .87)
            flat((a, b, c, d), 16, 1, 16)
            flat(((side * inner, 12), d, c, c), 16, 1, 85)
        wall(full[4], set_back[4], ROAD, fascia, (0, 1), 190)

        # The sprite shows the side towards +x. The other side repeats it.
        for y, Y in ((-16, -2), (-2, 12)):
            wall((side * wide, y), (side * wide, Y), 0, 16, (side, 0),
                 ("tile", lambda x, y, z: (46 - .97 * y, 39 + .97 * y / 2 - .9 * z)))

        # The road runs in. Only its left half is in view, so the right half
        # mirrors it, and the part further in repeats the dashes.
        for near in (0, 8):
            def lane(x, y, z, near=near):
                x, y = -.92 * abs(x) - .4, y - near + 8
                return 32 + x - y, 31.3 + (x + y) / 2
            flat(((0, near), (side * inner, near), (side * inner, near + 8), (0, near + 8)), ROAD, 1, ("tile", lane))
        wall((side * inner, depth), (side * inner, 15.2), ROAD, lintel, (-side, 0), 145, .9)

    wall((-inner, 16), (inner, 16), 0, ROAD, (0, 1), 25)
    wall((-inner, 15.2), (inner, 15.2), lintel, fascia, (0, 1), 188)
    wall((-inner, 16), (inner, 16), fascia, 16, (0, 1), 16)
    wall((-inner, depth), (inner, depth), ROAD, lintel, (0, 1), 87)
    flat(((-inner, 15.2), (inner, 15.2), (inner, 16), (-inner, 16)), fascia, -1, 21, .87)
    flat(((-inner, depth), (inner, depth), (inner, 15.2), (-inner, 15.2)), lintel, -1, 147)
    flat(((-inner, 12), (inner, 12), (inner, 16), (-inner, 16)), 16, 1, 123)
    flat(((-wide, 9.5), (wide, 9.5), (wide, 12), (-wide, 12)), 16, 1, 225)
    # Bare floor, seen only once the storey above is shot away.
    flat(((-wide, -16), (wide, -16), (wide, 9.5), (-wide, 9.5)), 16, 1,
         ("tile", lambda x, y, z: (32 + .84 * x - .7 * (y + 3) + 2, 16.6 + (.84 * x + .7 * (y + 3)) / 2)))
    wall((-wide, -16), (wide, -16), 0, 16, (0, -1), 145, .86)
    return part


export("city-oddments.glb", [straight_deck(), fourth_bend(), bank_road(), old_crossroads(),
                              entrance_wing()])
