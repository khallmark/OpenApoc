# Rendering audit

Photographs every ground map, every distinct tile model and every city block
from eight directions and from above, then scores what a program can see.
Everything it writes goes to `build/audit`, which stays out of Git: the images
show original game art.

## Run it

Build the private ground data and the full site first, from this folder:

```sh
uv run ground/assemble.py path/to/cd.iso path/to/OpenApoc
FULL_VIEWER=1 node pages.mjs scenes _site
node audit/capture.mjs workers=8
```

With no options it captures everything. Limit a run with:

- `maps`, `tiles`, `lit` (one relit sheet per tileset) or `cities`
- `joins`: only the split-up blocks of assembled ground maps
- `only=02POLICE,28SLUMS`: these tilesets, and no cities unless named
- `city=3`: this city, and no ground unless named

A partial run refreshes its own entries and keeps the rest. Set `AUDIT_OUT` to
write somewhere other than `build/audit`. It needs a headless Chromium: a Playwright copy is found
automatically on macOS, or set `CHROMIUM`. Nothing is installed.

| Output | Contents |
| --- | --- |
| `tiles/SET/NN.jpg` | One row per tile model: sprite, eight directions, top |
| `maps/SET/MAP[-BLOCK]-a.jpg` | One row per floor: sprites, four corner views, top |
| `maps/SET/MAP[-BLOCK]-b.jpg` | One row per floor: four side views |
| `…-mesh.jpg` | The same views without paint, to separate shape from paint |
| `lit/SET/MAP[-BLOCK].jpg` | One map per tileset in the viewer's own lighting |
| `cities/N/X-Y.jpg` | One 20 × 20 tile block: sprites, eight directions, top, mesh |
| `tiles.json`, `maps.json` | Automatic scores for each view |

Magenta means nothing was drawn there. A tile model is listed once, under the
first tileset that uses it; `sets` and `count` in `tiles.json` say where else.

## Scores

Shares are percentages of the visible surface, or of the sprite for the last four.

| Score | Meaning |
| --- | --- |
| `black` | Opaque black surface |
| `specks` | Tiny gaps enclosed by surface |
| `dots` | Isolated dark dots on a lighter surface |
| `flicker` | Pixels that change after a 0.02° turn: surfaces sharing a plane |
| `missing`, `extra` | Sprite without 3D surface, and the reverse, at the classic angle |
| `colour` | Mean colour difference where both are drawn |
| `spriteBlack` | Black in the sprite, usually its dithered ground shadow |

## Review and rank

`node audit/assign.mjs` works out the full plan again from the game data, fails if
any planned view is missing, then writes reading lists to `review/NAME/todo.txt`.
Add `check` to test the capture and write nothing. Reviewers record faults in
`review/NAME/findings.jsonl`, one JSON object per line with `sheet`, `set`, `map`,
`floor`, `yaw`, `tag` (one tile, a range or a list), `type`, `severity` (1 to 3),
`note` and `view`, the `view.mjs` arguments that show it again. Then `node audit/rank.mjs` merges them into
`ranked.json`, one entry per tile model, by severity and number of placements.

`node audit/evidence.mjs` then renders each serious fault on a real map beside its
sprites, from the front, from behind and unpainted, for a second opinion.
`node audit/city-evidence.mjs` does the same for cities. It reads
`city-faults.json`, a hand-merged list with `n`, `name`, `city`, `at` and `span`.

## Look closer

```sh
node audit/view.mjs 02POLICE 13 out.jpg floor=2 at=26,4 span=6 yaw=135 pick=600,400
node audit/view.mjs 02POLICE tile:02F73 out.jpg
node audit/view.mjs city 3 out.jpg at=52,41 yaw=225 span=10
```

`pick` names the tile drawn at that pixel.

## Measure speed

```sh
node audit/perf.mjs _site out=before.json
node audit/perf.mjs _site only=city-street-pan,ground-collapse ratio=2 runs=5
node audit/perf.mjs _site only=switches
```

Each scene has a fixed map, seed, clock, camera path and window of 1280 × 720.
The run draws every frame directly and waits for the graphics card, so the
display never sets the pace. It reports milliseconds: the median, `p95` and the
worst frame, then `[median, p95]` for its parts. `simulate` samples the fight,
`submit` is the page's own work and `finish` is the wait for the graphics card.
`stalls` counts, for each run, the frames that took 1.5 times the median.

A separate page counts draws, vertices, uploads and shadow maps, so counting
never slows a timed frame. `switches` changes maps ten times in one tab and
lists the memory of the browser's processes. On Linux without a graphics card,
Chromium draws in software: use `frames=.1 runs=1`, and compare such times only
with each other. The JSON names the renderer.

`shots=DIR` saves three frames of each scene. Two builds that draw the same
picture on one machine give files with the same bytes. `perf.test.mjs` checks
that, and the counts, on a built `_site`.

## Material coverage

A picture without a material name falls back to the old color rules and still
draws, so a screenshot can't show the gap. This report counts it from the game's
own tables instead. It needs your game CD image once, and stores only numbers and
hashes in `build/pictures.json`.

```sh
uv run ground/assemble.py /path/to/cd.iso
uv run audit/pictures.py /path/to/cd.iso
node audit/surfaces.mjs
node audit/surfaces.mjs 02POLICE/14/5
```

The first run of `surfaces.mjs` covers the whole game, the second one floor. After
a change in `materials/`, add `--write` to update the atlas numbers in
`ground/packed.js`.

## Demo tour

The tour doubles as a repeatable test of the viewers. Its clock is stepped, so a
slow machine gives the same answer as a fast one.

```sh
node audit/tour.mjs check                    # every shot; name shots to limit it
node audit/tour.mjs sheet before mode=3d     # three stamped photographs a shot
node audit/tour.mjs sheet after mode=3d      # shots can be named here, too
node audit/tour.mjs compare before after     # one page, one row per shot
```

`check` plays the tour twice, again at 30 and 10 frames per second, and again by
day in Mesh. The camera, events and poses must match at every tenth of a second.
In `compare`, a changed stamp is a settings reset, an empty row a skipped shot,
and a red frame a picture that changed.

To check a batch of merges, build `_site` before it and make one sheet, then
build again after it and make the other. `sheet` also fails if a shot is passed
over or the page reports an error. The whole tour takes well over an hour in a
software renderer, so name the shots a change touches, such as
`sheet after mode=3d 02police thrown-1 gate`. The addresses of the tour hold
their names, as in `?tour=02police`.
