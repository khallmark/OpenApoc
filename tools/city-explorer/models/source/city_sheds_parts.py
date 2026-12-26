"""Tunnel mouths 933 to 936: the paved block that a road ramp runs down into."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

# Built with the mouth towards +x, then turned. The road leaves the block at z = 2,
# where the ramps 937 to 940 end.
FLOOR, HEAD, SLAB, TOP = 2, 13.5, 15, 16
WALL, EDGE, BACK, JAMB = 15, 16, 12, 13.5
FOOTING = [(7.5, FLOOR), (10.5, 4), (JAMB, 7)]  # Slope of the concrete beside the road
STONES = [  # Broken concrete on the sill: middle, half sizes, height, ink
    (14.4, -5.2, 1.1, 1.5, 1.1, 22), (14.8, 1.2, .8, 1, .6, 86), (13.9, 5.1, 1.2, .9, .9, 24)]


def mouth(tile, turns):
    part = Part(f"scenery-{tile}")

    def turn(x, y):
        for _ in range(turns):
            x, y = -y, x
        return x, y

    def quad(points, out, paint, light=None):
        """Add a face whose outside looks along `out`."""
        a, b, c, d = points
        u, v = [c[i] - a[i] for i in range(3)], [d[i] - b[i] for i in range(3)]
        normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        if sum(n * o for n, o in zip(normal, out)) < 0:
            points = [a, d, c, b]
        if light is None:
            x, y = turn(*out[:2])
            light = 1 if out[2] > 0 or abs(x) > abs(y) else .86
        # A hair short of the tile's edge, so that the road there keeps its own height.
        part.quad(*[(*turn(min(x, 15.99), y), z) for x, y, z in points], paint, light)

    # Paving, with the picture drawn in a little from its transparent rim.
    quad([(-EDGE, -EDGE, TOP), (EDGE, -EDGE, TOP), (EDGE, EDGE, TOP), (-EDGE, EDGE, TOP)], (0, 0, 1),
         ("tile", lambda x, y, z: (32 + .95 * (x - y), 16 + .475 * (x + y))))

    # One 936 stands on crosshead 950, which leaves part of its underside in view.
    if tile == 936:
        quad([(-EDGE, -EDGE, 0), (EDGE, -EDGE, 0), (EDGE, EDGE, 0), (-EDGE, EDGE, 0)], (0, 0, -1), 147, .5)

    # Every side but the mouth. (n, s) counts outwards, and to the right seen from outside.
    for side in range(1, 4):
        def at(n, s, z, side=side):
            x, y = n, -s
            for _ in range(side):
                x, y = -y, x
            return x, y, z

        out, facing = at(1, 0, 0), (side + turns) % 4  # 0 is +x and 1 is +y in the city
        # A hidden side borrows the visible one opposite, unless that is the mouth.
        source = facing % 2
        if source == turns:
            source = 1 - source

        def ribs(x, y, z, source=source, facing=facing):
            s = (-y, x, y, -x)[facing] * 15.5 / EDGE
            z = 12.2 + (z - FLOOR) / 10  # Only the plain ribs above the painted buttresses
            return (16 + s, 39.4 + s / 2 - z) if source else (48 + s, 39.4 - s / 2 - z)

        # Seen from outside, the mouth is to the right of side 1 and to the left of side 3.
        left, right = -EDGE if side == 3 else -WALL, EDGE if side == 1 else WALL
        quad([at(WALL, left, FLOOR), at(WALL, right, FLOOR), at(WALL, right, SLAB), at(WALL, left, SLAB)],
             out, ("tile", ribs))
        rim = (-WALL, WALL) if side == 2 else (-EDGE, EDGE)
        for z, up, ink, light in ((FLOOR, 1, 147, 1), (SLAB, -1, 27, .6)):
            quad([at(WALL, rim[0], z), at(EDGE, rim[0], z), at(EDGE, rim[1], z), at(WALL, rim[1], z)],
                 (0, 0, up), ink, light)
        # Tapered buttresses, where the picture has them.
        for i in range(4):
            s = 8 * i + (-13.5 if source else -10.5)
            low, bend, tip = (EDGE, 1.5, FLOOR), (EDGE - .2, .7, 7), (WALL, .4, 11.5)
            for (n, w, z), (m, v, h), ink in ((low, bend, 27), (bend, tip, 25)):
                quad([at(n, s - w, z), at(n, s + w, z), at(m, s + v, h), at(m, s - v, h)], out, ink)
                for k in (-1, 1):
                    quad([at(WALL, s + k * w, z), at(n, s + k * w, z), at(m, s + k * v, h), at(WALL, s + k * v, h)],
                         at(0, k, 0), ink, .83)

    # Plinth and edge of the paving on all four sides.
    for x, y in ((1, 0), (0, 1), (-1, 0), (0, -1)):
        a, b = (EDGE * (x - y), EDGE * (y + x)), (EDGE * (x + y), EDGE * (y - x))
        for low, high, ink in ((0, FLOOR, 27 if x > 0 else 147), (SLAB, TOP, 24)):
            quad([(*a, low), (*b, low), (*b, high), (*a, high)], (x, y, 0), ink)

    # The mouth: a frame around a recess that is as deep as the solid voxels allow.
    front, dark = (1, 0, 0), 244
    quad([(EDGE, -WALL, HEAD), (EDGE, WALL, HEAD), (EDGE, WALL, SLAB), (EDGE, -WALL, SLAB)], front, 27)
    quad([(BACK, -JAMB, HEAD), (EDGE, -JAMB, HEAD), (EDGE, JAMB, HEAD), (BACK, JAMB, HEAD)], (0, 0, -1), 147, .5)
    for k in (-1, 1):
        quad([(EDGE, k * JAMB, FLOOR), (EDGE, k * WALL, FLOOR), (EDGE, k * WALL, HEAD), (EDGE, k * JAMB, HEAD)],
             front, 147)
        quad([(BACK, k * JAMB, 7), (EDGE, k * JAMB, 7), (EDGE, k * JAMB, HEAD), (BACK, k * JAMB, HEAD)],
             (0, -k, 0), 146, .7)
        for (y, z), (w, h), ink in zip(FOOTING, FOOTING[1:], (25, 26)):
            quad([(BACK, k * y, z), (EDGE, k * y, z), (EDGE, k * w, h), (BACK, k * w, h)], (0, -k, 1), ink, 1)
            quad([(EDGE, k * y, FLOOR), (EDGE, k * w, FLOOR), (EDGE, k * w, h), (EDGE, k * y, z)], front, ink + 1)
    # Daylight fades from the foot of the bore upwards.
    for (y, z), (w, h), ink, light in zip([*FOOTING], [*FOOTING[1:], (JAMB, HEAD)], (147, 147, dark), (.75, .45, 1)):
        quad([(BACK, -y, z), (BACK, y, z), (BACK, w, h), (BACK, -w, h)], front, ink, light)
    # Dusty ground, and the pale broken end of the road.
    cuts = [(-7.5, -7.5), (-3.4, -4.6), (.9, 1.8), (4.2, 3), (7.5, 7.5)]
    for (a, b), (c, d), ink in zip(cuts, cuts[1:], (146, 145, 147, 145)):
        quad([(BACK, a, FLOOR), (15, b, FLOOR), (15, d, FLOOR), (BACK, c, FLOOR)], (0, 0, 1), ink, .85)
    quad([(15, -7.5, FLOOR), (EDGE, -7.5, FLOOR), (EDGE, 7.5, FLOOR), (15, 7.5, FLOOR)], (0, 0, 1), 25)
    for x, y, a, b, h, ink in STONES:
        foot = [(x - a, y - b), (x + a, y - b * .7), (x + a * .8, y + b), (x - a * .9, y + b * .8)]
        head = [(x + (p - x) * .7, y + (q - y) * .7) for p, q in foot]
        quad([(*p, FLOOR + h) for p in head], (0, 0, 1), ink)
        for i in range(4):
            p, q, r, s = foot[i - 1], foot[i], head[i], head[i - 1]
            quad([(*p, FLOOR), (*q, FLOOR), (*r, FLOOR + h), (*s, FLOOR + h)],
                 ((p[0] + q[0]) / 2 - x, (p[1] + q[1]) / 2 - y, 0), ink, .8)
    return part


# The road leaves 933 towards +x, 934 towards +y, 935 towards -x and 936 towards -y.
export("city-sheds.glb", [mouth(933 + turns, turns) for turns in range(4)])
