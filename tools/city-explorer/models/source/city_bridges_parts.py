"""The City's raised roads and the ramps of its tunnels.

Cars ride on these surfaces, so their shape is that of the roads they join, not of
the voxels, which fill the whole tile. Each number has its own node, already turned.

The pictures are drawn in road coordinates. straight(along, across) is a street of
32 by 32, road(along, across) the lane of a bend, girder(rib, depth) the ribbed edge
of a deck, and grass(u, v) a texel of the slope that is part 60.
"""

import sys
from math import atan2, cos, floor, hypot, pi, sin
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

DEPTH = 2  # From the pavement to the underside of a deck
EDGES = (-11, 11)
PAINTED_STEEL, KERB = 86, 26


class Road(Part):
    def __init__(self, tile, turns=0):
        super().__init__(f"scenery-{tile}")
        self.turns = turns

    def face(self, points, paint, uv=None):
        """Add a face with a colour, or with a picture and its place at each corner."""
        for _ in range(self.turns):
            points = [(-y, x, z) for x, y, z in points]
        if uv:
            places = dict(zip(points, uv, strict=True))
            paint = paint, lambda *point: places[point]
        self.quad(*points, paint)


def under(point):
    x, y, z = point
    return x, y, z - DEPTH


def deck(part, point, lanes, steps, ribs):
    """Sweep a deck. point(s, w) is on its surface, s along and w across the road."""
    for i in range(steps):
        s, e = (32 * j / steps - 16 for j in (i, i + 1))
        for left, right, picture, place in lanes:
            corners = [(s, left), (e, left), (e, right), (s, right)]
            part.face([point(*c) for c in corners], picture, [place(i, *c) for c in corners])
        if part.name != "scenery-52":  # Earth fills the space below this one
            part.face([under(point(*c)) for c in ((s, -11), (e, -11), (e, 11), (s, 11))], PAINTED_STEEL)
        for w in EDGES:
            a, b = point(s, w), point(e, w)
            u, v = (ribs(w) * j / steps for j in (i, i + 1))
            part.face([a, b, under(b), under(a)], "girder", [(u, 0), (v, 0), (v, 1), (u, 1)])


def straight(tile, along_y, height=lambda s: 2, steps=4):
    part = Road(tile)

    def point(s, w):
        return (w, s, height(s)) if along_y else (s, w, height(s))

    def place(_, s, w):
        # The markings of the two directions start from opposite ends.
        return (16 - s if along_y else 16 + s), w

    if tile == 52:
        slope = [(-16, -16, 16), (16, -16, 0), (16, 16, 0), (-16, 16, 16)]
        part.face(slope, "grass", [(32 + x - y, 32 + (x + y) / 2 - z) for x, y, z in slope])
    deck(part, point, [(*EDGES, "straight", place)], steps, lambda w: 8)
    return part


def bend(tile, turns):
    """A quarter turn of radius 16 about the corner of the tile."""

    def point(s, w):
        a = (s + 16) * pi / 64
        return (16 + w) * cos(a) - 16, (16 + w) * sin(a) - 16, 2

    def place(i, s, w):
        # The arc fits three repeats of the dashes, each 8 long.
        x, y, _ = point(s, w)
        return 48 * atan2(y + 16, x + 16) / pi - 8 * (i // 8), hypot(x + 16, y + 16) - 16

    part = Road(tile, turns)
    lanes = [(left, right, "road", place) for left, right in ((-11, -2), (-2, 2), (2, 11))]
    deck(part, point, lanes, 24, lambda w: floor((16 + w) * pi / 8 + .5))
    return part


def climb(s):
    """Rise a level towards -s. The first and last six units ease into the flat road."""
    d = 16 - abs(s)
    rise = (d * d / 12 if d < 6 else d - 3) * 16 / 26
    return 18 - rise if s < 0 else 2 + rise


def tunnel(tile, along_y, turns):
    """The way down to a tunnel, as wide as the street, between two walls."""
    part = Road(tile, turns)

    def point(s, w, z):
        return (w, s, z) if along_y else (s, w, z)

    corners = [(-16, -16, 18), (16, -16, 2), (16, 16, 2), (-16, 16, 18)]
    part.face([point(*c) for c in corners], "straight", [(s + 16, w) for s, w, _ in corners])
    for w in (-16, 16):
        part.face([point(-16, w, 0), point(16, w, 0), point(16, w, 2), point(-16, w, 18)], KERB)
    return part


export("city-bridges.glb", [
    straight(31, False),
    straight(32, True),
    straight(34, True),
    bend(39, 0),
    bend(40, 2),
    bend(41, 1),
    straight(52, False, lambda s: 10 - s / 2),
    straight(54, False, climb, 32),
    straight(55, True, climb, 32),
    tunnel(937, False, 0),
    tunnel(938, True, 0),
    tunnel(939, True, 2),
    tunnel(940, False, 2),
])
