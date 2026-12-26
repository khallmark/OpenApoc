"""The grass block 952 and the dead-end streets 953 to 956 of the City."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402


def turn(x, y, k):
    return [(x, y), (-y, x), (-x, -y), (y, -x)][k]


def earth():
    """A full block of grass under the banks. Every face lies in the side of the tile."""
    part = Part("scenery-952")

    # The outline of the sprite is stepped, so stay a texel inside each painted face.
    def top(x, y, z):
        return 32 + .94 * (x - y), 16.5 + .47 * (x + y)

    def side(across, z):
        """The face towards +Y, with `across` from its left end to its right one."""
        return 16 + .94 * across, 40.5 + .47 * across - 8 - .82 * (z - 8)

    def left(x, y, z):
        return side(x if y > 0 else -x, z)

    def right(x, y, z):
        u, v = side(y if x > 0 else -y, z)
        return 64 - u, v

    part.quad((-16, -16, 16), (16, -16, 16), (16, 16, 16), (-16, 16, 16), ("tile", top))
    for k in range(4):
        (ax, ay), (bx, by) = turn(-16, -16, k), turn(16, -16, k)
        part.quad((ax, ay, 0), (bx, by, 0), (bx, by, 16), (ax, ay, 16),
                  ("tile", right if k % 2 else left))
    return part


def dead_end(tile, k):
    """A street that enters from one side and stops at a kerb.

    Here s runs from the open end at -16 to the closed one at 16, and w across the
    street. The kerb, slabs and dashes have the places that street() in modules.js
    gives them, so that they meet those of the next tile.
    """
    part = Part(f"scenery-{tile}")
    # One texel of the sprite for each plain colour. An ink would get a pattern,
    # which the slabs of the next street do not have.
    along_x = tile in (953, 955)
    texels = dict(slab=(8, 31) if along_x else (8, 30), joint=(30, 28), kerb=(1, 31),
                  dash=(28, 29) if along_x else (30, 31), shade=(62, 31))

    def plain(name):
        u, v = texels[name]
        return "tile", lambda x, y, z: (u + .5, v + .5)

    def asphalt(s, w):
        """Sample the grain, which repeats every 4 units, clear of the paint around it."""
        def project(x, y, z):
            a, b = turn(x, y, -k % 4)
            if s > 8:
                a -= 8
            elif s < -14:
                a += 4
            if abs(w) < 1:
                b += 4
            else:
                side = 1 if b > 0 else -1
                b = side * (2 + (abs(b) - 1) * .7)
            x, y = turn(a, b, k)
            return 32.5 + x - y, 30.5 + (x + y) / 2
        return "tile", project

    def paint(s, w):
        d = max(s, abs(w))
        if d > 11:
            # Slabs of 8 units, laid along the street and then along its closed end.
            seams = [16 - d]
            if abs(w) > 11:
                seams.append(abs(s - 8 * round(s / 8)))
            if s > 11:
                seams.append(abs(w - 8 * round(w / 8)))
            return plain("joint" if min(seams) < .375 else "slab")
        if d > 10.25:
            return plain("kerb")
        if abs(w) < 1 and (-15 < s < -9 or -7 < s < -1 or 1 < s < 3):
            return plain("dash")
        return asphalt(s, w)

    def patch(s, S, w, W):
        corners = [(*turn(a, b, k), 2) for a, b in ((s, w), (S, w), (S, W), (s, W))]
        part.quad(*corners, paint((s + S) / 2, (w + W) / 2))

    # Quads share all their corners, so no gap can open between them.
    rows = [-16, -15.625, -15, -9, -8.375, -7.625, -7, -1, -.375, .375, 1, 3, 7.625, 8.375, 10.25,
            11, 15.625, 16]
    lanes = [-16, -15.625, -11, -10.25, -8.375, -7.625, -1, -.375,
             .375, 1, 7.625, 8.375, 10.25, 11, 15.625, 16]
    for s, S in zip(rows, rows[1:]):
        for w, W in zip(lanes, lanes[1:]):
            patch(s, S, w, W)

    # The rims share the corners of the surface above them.
    for i in range(4):
        edge = (i - k) % 4
        cuts = lanes if edge % 2 else rows
        if edge > 1:
            cuts = [-c for c in reversed(cuts)]
        for a, b in zip(cuts, cuts[1:]):
            (ax, ay), (bx, by) = turn(a, -16, i), turn(b, -16, i)
            part.quad((ax, ay, 0), (bx, by, 0), (bx, by, 2), (ax, ay, 2),
                      plain("shade" if i % 2 else "kerb"))
    return part


# The number of quarter turns that brings the open end to -X, +Y, +X and -Y.
export("city-arches.glb", [earth(), *(dead_end(953 + i, k) for i, k in enumerate((0, 3, 2, 1)))])
