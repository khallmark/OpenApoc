"""Raised road sections 35 to 38 and road ramps 56 to 59, joined to bridge() in modules.js.

blender -b -t 2 --factory-startup --python-exit-code 1 -P source/city_flyovers_parts.py
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_parts import Part, export  # noqa: E402

WIDTH, DEPTH = 11, 2  # Half the width of a deck, and its thickness, as in bridge()


def road(tile, along_y, rise=0):
    """Lay a deck from s = -16 to 16, `rise` higher at the far end. w runs across it."""
    part = Part(f"scenery-{tile}")

    def point(s, w, z):
        z += rise * (s + 16) / 32
        return (w, s, z) if along_y else (s, w, z)

    def quad(a, b, c, d, paint, light=1):
        # Swapping x and y mirrors the shape, so turn the corners back outwards.
        part.quad(*((a, d, c, b) if along_y else (a, b, c, d)), paint, light)

    def deck(x, y, z):
        return (16 - y, x) if along_y else (16 + x, y)

    top = [point(s, w, 2) for s, w in ((-16, -WIDTH), (16, -WIDTH), (16, WIDTH), (-16, WIDTH))]
    under = [(x, y, z - DEPTH) for x, y, z in top]
    quad(*top, ("straight", deck))
    for a, b in ((0, 1), (2, 3)):
        # Eight ribs to a tile, counted from the same end on both sides.
        def ribs(x, y, z, foot=(under[a], under[b])):
            return ((y if along_y else x) + 16) / 4, int((x, y, z) in foot)

        quad(under[a], under[b], top[b], top[a], ("girder", ribs))
    return part, point, quad, under


def deck(tile, along_y, rise=0):
    part, _, quad, (a, b, c, d) = road(tile, along_y, rise)
    quad(a, d, c, b, 86)
    return part


def trestle(tile, along_y):
    """A deck with the four raking legs that carry the next deck, 16 units up."""
    part, _, quad, (a, b, c, d) = road(tile, along_y)
    quad(a, d, c, b, 86)

    # The corners of a leg are (s, w) at a height, mirrored into each quarter of the tile.
    for i in (-1, 1):
        for j in (-1, 1):
            def face(corners, paint, light, i=i, j=j):
                points = [(i * s, j * w, z) for s, w, z in corners]
                points = points if i == j else points[::-1]
                quad(*([(w, s, z) for s, w, z in points] if along_y else points), paint, light)

            # Light the outside of a leg towards +y or +x as the sprites do.
            def shade(s, w):
                x, y = (j * w, i * s) if along_y else (i * s, j * w)
                return {(0, -1): .86, (1, 0): .83, (0, 1): 1, (-1, 0): .97}[x, y]

            def box(s, S, w, W, z, Z, side, top, inner=True):
                face([(s, W, z), (s, W, Z), (S, W, Z), (S, W, z)], side, shade(0, 1))
                face([(S, w, z), (S, W, z), (S, W, Z), (S, w, Z)], side, shade(1, 0))
                face([(s, w, z), (s, w, Z), (s, W, Z), (s, W, z)], side, shade(-1, 0))
                if inner:
                    face([(s, w, z), (S, w, z), (S, w, Z), (s, w, Z)], side, shade(0, -1))
                face([(s, w, Z), (S, w, Z), (S, W, Z), (s, W, Z)], top, 1)
                face([(s, w, z), (s, W, z), (S, W, z), (S, w, z)], 86, 1)

            # The foot stands against the edge of the deck, the cap under the deck above.
            box(7.2, 12.2, WIDTH, 15, 0, 2, 82, 79, inner=False)
            box(7.7, 12.1, 7.7, 11.3, 14.8, 16, 80, 77)
            foot, cap = 2, 14.8

            def leg(s, S, deep, deeper, paint, light):
                # An upright strip from (s, deep) to (S, deeper), measured in from the outer face.
                face([(s, 13.4 - deep, foot), (s, 10.9 - deep, cap),
                      (S, 10.9 - deeper, cap), (S, 13.4 - deeper, foot)], paint, light)

            # In line with the posts and ribs of the crossheads below, see city_supports_parts.py.
            leg(7.7, 9, 0, 0, 78, shade(0, 1))
            leg(9, 9, 0, .8, 82, shade(1, 0))
            leg(9, 10.4, .8, .8, 84, shade(0, 1))
            leg(10.4, 10.4, .8, 0, 82, shade(-1, 0))
            leg(10.4, 11.7, 0, 0, 78, shade(0, 1))
            leg(11.7, 11.7, 0, 2.4, 80, shade(1, 0))
            leg(11.7, 7.7, 2.4, 2.4, 81, shade(0, -1))
            leg(7.7, 7.7, 2.4, 0, 80, shade(-1, 0))
    return part


def bank(tile, along_y):
    """A ramp cut into a hillside. The earth fills it up to the underside of the deck.

    The grass has the picture and light of the slope on either side, as AWAY_X and
    AWAY_Y in city_hills_parts.py lay them.
    """
    part, point, quad, _ = road(tile, along_y, 16)

    def grass(x, y, z):
        x, y = (16 - 2 * z, -x) if along_y else (-y, 16 - 2 * z)
        return 32 + x - y, 32 + (x + y) / 2 - z

    paint, light = (("grass", grass), 1.09) if along_y else (("grassalong", grass), 1.06)
    for near, far in ((-16, -10.9), (10.9, 16)):  # Each strip starts under the edge of the deck.
        quad(point(-16, near, 0), point(16, near, 0), point(16, far, 0), point(-16, far, 0), paint, light)
    return part


export("city-flyovers.glb", [
    deck(35, False), deck(36, True), trestle(37, False), trestle(38, True),
    bank(56, True), bank(57, False), deck(58, True, 16), deck(59, False, 16),
])
