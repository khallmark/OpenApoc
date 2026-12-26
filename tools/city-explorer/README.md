# Mega-Primus in 3D

[Explore the city](https://khallmark.github.io/OpenAIpoc/) in a browser with WebGL 2 and `DecompressionStream`. Pick Novice, Easy, Medium, Hard or Superhuman. Each map shows a different starting layout, not a saved game. Only the selected city downloads.

Drag to pan, right-drag to orbit, scroll to zoom and double-click to focus. On a touchscreen use **Orbit** and pinch to zoom. **Home** fits the city, **R** resets the angle and **F** compares upscaling with point sampling. Try **Jump to → Senate** or **Transfer tower**, then switch to **Mesh** to see the underlying shapes. A link like `?map=4#transfer` opens a landmark directly.

Choose [Sprites](https://khallmark.github.io/OpenAIpoc/?mode=sprites) for the original city artwork, or [Compare](https://khallmark.github.io/OpenAIpoc/?mode=compare#9) to slide between sprites on the left and upscaled 3D on the right. Drag the divider or focus it and press the arrow keys. Both views use the classic angle and share pan, zoom and dusk. Choose **Upscaled** to orbit again.

Choose [Twin stacks](https://khallmark.github.io/OpenAIpoc/#57) to see the reconstructed roof. The red and steel panels use the building's sprite colors. Where the stacks hide the roof, the opposite wing or a matching patch fills in the surface.

Select [Fly](https://khallmark.github.io/OpenAIpoc/#fly) to ride a Hoverbike or Valkyrie. Drag to steer, use W/S to move, A/D to turn and Q/E to change altitude. Hold **Space**, or **Fire** on a touch screen, to shoot at the ruins outside the walls. **F** toggles Follow, **P** pauses the encounter and **Esc** returns to the city. **Hangar** lets you rotate and inspect all four craft.

Choose **Jump to → Senate**, then **Battlescape** to explore a Senate mission. Battlescape uses the nearest mapped landmark within three city tiles and defaults to Police Station elsewhere. These are representative Skirmish layouts, not exact interiors fitted to the city footprint. Select **City** or press **Esc** to return to your city camera.

Browse [48 ground tilesets](ground/README.md), including [Robot Factory](https://khallmark.github.io/OpenAIpoc/ground/#23/01/3), [Procreation Park](https://khallmark.github.io/OpenAIpoc/ground/#11/11/3) and [X-COM Base](https://khallmark.github.io/OpenAIpoc/ground/#37/plan0/4). Drag to rotate, Shift-drag to pan and use the floor buttons to cut away roofs. **Display** holds the ways to draw a map: **Mesh** shows the models without their paint, and **Compare** lets you slide between the original sprites and the 3D reconstruction. The URL tracks the tileset, layout and floor.

Your display style, lighting, time, weather and lab effects stay on when you move to another map. Links to other maps carry every setting you changed. City and Ground keep their own time or glow, lighting pass and storm.

Select **Models** on any page to see the [model library](models/README.md#every-version-side-by-side): the original sprite, the UFOpaedia picture and the 3D model, side by side. The top bar picks vehicles, equipment or models, and who has them. The list on the left picks the model and the panel on the right its loadout; each folds away on its own. **Open there** above an old character leads to the older roster. Try [Anthropod in Studio](https://khallmark.github.io/OpenAIpoc/characters/?view=studio#antrp) to orbit, zoom in and play a walk cycle. See [the roster guide](characters/README.md) for controls and reconstruction details.

## Alien Dimension

[Alien Dimension](https://khallmark.github.io/OpenAIpoc/?map=alien) is the strategic map behind the gates, on the same page and controls as the city. **Jump to** lists its ten sites and thirteen landmarks, and a link like `?map=alien#s7` opens a site directly. Click an organism or its label to select the site, then choose **Open in Battlescape** for its interior. **Alien Dimension** in Battlescape leads back to the same site. The map has one layout, so there is no difficulty choice, and it has no traffic, rain or city battle. City and Alien Dimension each keep their own camera.

With **Dynamic** light, thick banks of fog roll over the ground. They glow over lava and crystals, hide the edge of the map, and leave gaps that open and close as they drift. They part around the selected site. **Current** shows the plain palette without it. Fog and lava stand still when your browser asks for reduced motion.

Choose **Lava falls**, **Lava pools** or **Great crater** to see the currents. `alien/flow.mjs` traces every channel from its highest lava when the scene is baked, and stores the downstream direction and the distance to the bank every four units. The browser and native Live3D read that field in `lava.js`, so crust rides along each channel and over each fall. It changes no simulation state. Browser Dynamic approximates the glow with nearby sources. **Full ray tracing** casts shadow and reflection rays against scene triangles, including off-screen terrain. Native Dynamic traces those local rays against a 4-unit height field, which cannot resolve overhangs or thin details. Set `LIVE3D_NO_LAVA_RAYS=1` before launch to compare the untraced glow. Fog still uses the diffuse light volume in both modes.

Layout, heights and colors come from the game's map. The organisms, crystals, flora and tubes are fitted to its sprites, so the sides that the original never showed are inferred.

## Old Toronto

The land outside the walls is downtown Toronto in ruins, as in the game's Live3D view: the shore of Lake Ontario, the stadium, the CN Tower, the Union Station rail corridor and the Gardiner Expressway, at their real places. It loads after the city, about 13 MB for the first map and 3 MB for each one after it. If it cannot load, the city stands alone as before. Sprites, Mesh, the lighting passes, the path tracer, the Alien Dimension and the offline page leave it out.

`toronto.js` draws it and [`wasteland.js`](wasteland.js) paints it. `models/toronto/shared.glb` holds the ruins that all five maps draw and a picture of the ground. `map-1.glb` to `map-5.glb` hold what stands near each map's own walls. `toronto-bake.mjs` makes them from the game's own scenery, and its first lines say how. It lets a surface move about 3 units near the city and 8 far away, where a floor is 5 units high.

A ruin that hides the city fades to about a fifth, and only where it does. `hiding()` in `wasteland.js` follows the line of sight down over the height of each city tile. `drawFaint()` lays these parts over the finished scene and keeps the depth of what stands behind them. In flight nothing fades.

The viewer prepares `scenery.solids` in small batches so the ruins, rubble, decks, supports and trains appear with collision ready. Flights can start before Toronto loads. On the next frame after it arrives, the pilot and patrols check their paths against the new surfaces. If `scenery` stays null, flight keeps the city limits. The energy curtain itself does not block flight.

Add `energy=dome` to the address, as in `?map=1&energy=dome`, to draw the energy as a dome that stands on the outer walls instead of a curtain. Ships pass through it too. Unlike the curtain, it does not open where a city battle breaks a wall.

Shots break the ruins, from the cockpit and from **Weapons**. A building that loses its support comes down with smoke, and its rubble stays until **Restore ruins**, **Reset** in Weapons or another map. Nothing else in the city takes harm from the pilot's guns. `ruins.js` follows the rules of the game's `toronto.cpp` on the same cells, `models/toronto/cells.bin`, in a worker. A hit rebuilds the blocks around it from these cells, 640 units on a side, and `torontoDamage()` in `toronto.js` draws them in place of the simplified ones. `ruins.test.mjs` compares the result with numbers from the game's own code, so change both files together. The worker needs about 100 MB. It starts with a flight or Weapons, and on a touch screen with the first shot.

A piece stops being solid when it breaks loose, and its rubble becomes solid when it lands. A craft that rubble lands on can climb out, and one that touched a wall moves to the nearest free place if the broken wall reaches into it. Rubble itself does not break. Trains, decks and pillars have no cells: a hit takes out the parts within its reach.

The buildings contain information licensed under the [Open Government Licence – Toronto](https://open.toronto.ca/open-data-license/). The tracks and the highway are © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), under the ODbL. The page shows both credits beside the minimap.

## Dimension gate

Choose **Jump to → Dimension gate (demo)** in Upscaled with Dynamic lighting, or open `?weather=0#portal`. It is the game's gate in 3D: a dusty red four-sided pyramid that spins in a swirl of blue and white sparks. When a ship crosses, the gate flashes and the marbled bubble from its UFOpaedia picture opens for a moment. Right-drag to orbit it. Press **P** or **Pause gate** to freeze it. In each 14.2-second loop a Scout comes out at 4 seconds and a Valkyrie goes in at 11.2. Zoom out to see the other two gates. Jump elsewhere to end the demo. Reduced motion starts paused.

This is staged. The maps have no live vehicles, campaign clock or weekly gate rolls. The human city uses three clear locations near downtown. The alien positions come from `extract_city_map.cpp` and `City::generatePortals`: add half a tile to the three integer tiles, then convert the resulting centers with `(position - [20,20,1]) * [32,32,16]`. On that map the demo stages three of those positions. The demo does not run in Sprites, Compare, Mesh, flight, battles, tours, diagnostic passes or the path tracer.

### Porting the effect

[`models/glb/dimension-gate.glb`](models/glb/dimension-gate.glb) holds every shape, texture, color and opacity. Edit it in `models/source/dimension_gate.py`. `portals.js` adds only what moves, and any other renderer should load the same file. Its origin is the gate's map position, and the city loader rules in the [model guide](models/README.md#format) apply.

| Node | Drawn as |
| --- | --- |
| `bubble` | Only during a crossing, at size `.35+.65*open` and opacity `open`: the far wall first, which carries the marble and bends the city at its rim, and the near wall last, thin over the pyramid. The same mesh draws the wave and, last and nearer to the eye, the flash that hides the ship as it appears or goes. |
| `pyramid` | Twice, inside then outside, turning clockwise every 16/9 seconds like the 32 frames of `DOODAD_6_DIMENSION_GATE`. The outside writes depth. The shader adds the sprite's orange left side and blood-red right side, and lets the pale foot show what is behind it. |
| `edges` | Twice with the pyramid's turn: faintly without a depth test, then with one. The bars fade toward their outline, so they also smooth the pyramid's edges. |
| `hot`, `cool` | Instanced, 620 places each. A place finds its spark from its index and the time, and shows as the white rod near the pyramid or the blue one farther out. Sparks circle the way the pyramid turns, half as fast, and climb. Three in four ride three arms that wind up around it. |

Nodes that end in a number, such as `cool_002`, show the cloud at rest in the model library. Skip them.

`portalFrame(seconds, positions, transits)` takes any number of viewer-space centers. Use simulation seconds (ticks plus step fraction divided by 144), independent of weather. Wrap on the CPU at `portalLoop`, 128/9 seconds, before float conversion. That is eight turns of the pyramid and four of the sparks, so it has no seam. Transit records are `{gate, direction, age, radius}`. Match the center by value, use +1 for exits and −1 for entries, age in unwrapped simulation seconds and craft radius in viewer units. Keep events for `portalCrossing`, 2.8 seconds. Capture the last visible pose before removal, ignore never-visible invaders and clear on load, map change or time discontinuity. The pass never moves or delays a ship. The demo also scales its ships with `portalShip(away)`, so they grow out of the pyramid and shrink back into it over 0.6 seconds. That is a drawing choice: a port should scale the drawn craft and leave its simulated position alone.

| Uniform | Meaning |
| --- | --- |
| `seconds`, `pulse` | [0,128/9) seconds and [0,1] pulse, four to a loop, phased by gate X |
| `origin`, `scale` | Projected center in clip XY, positive clip units per world unit on each axis |
| `basis` | cos yaw, sin yaw, sin pitch, cos pitch × √(2/3) |
| `depth` | Signed depth from camera center in projected map units, positive toward the eye, clip range ±5000 |
| `flash`, open | From `portalFrame`, each [0,1]. The flash is full at age 0 and gone by 0.45 seconds. The bubble is open by 0.22, holds until 2 and is gone at 2.8. |
| `count`, `waves[4]` | 0–4 simultaneous waves: outward progress (reversed on entry) and fading strength, each [0,1] |
| `tint`, `strength` | Emission color and opacity from the file's material |
| `image`, `depthMap`, `base` | The finished opaque scene, its depth, and the material's texture. Web units 10, 12 and 11. |

Draw after reflection and bloom, far to near, with premultiplied `ONE, ONE_MINUS_SRC_ALPHA`. The shaders reject pixels behind the scene and never bend a nearer object into the glass. Clear the target's own depth first: it sorts only the parts of the gates.

The gate lights itself and needs no light slot. When one is free, append a scene light at the center, RGB (0.21, 0.54, 1), radius 88, intensity 0.32–0.49 plus up to 0.52 during transit. Give combat lights priority. The web viewer fades this light in from 40 to 80 CSS pixels per tile. Below that it takes no slot, since a light costs work on every building pixel.

Without the file nothing is drawn. The private offline page has no model library, so it leaves the gate out of **Jump to**.

## Demo tour

Select **Demo** in the city for a tour of Novice, the Police Station, the X-COM base and all ten alien buildings. It ends with four staged battles, which Sprites and Compare pass over. The same button is on the battle maps. It uses your display style, time and weather, and you can change them while it plays. **Space** pauses, **←** and **→** move between shots, and **Replay** starts again. Moving the map yourself pauses the tour. **Leave** or **Esc** returns to the map and camera you started from. A link like `?tour=novice-flight` starts at one shot.

The shots are in `tour/showcase.json`. A tick is 1/144 second, as in the game. Each camera key names a landmark or the whole city. `tour/player.js` keeps the time, `tour/tour.js` runs the controls and `tour/city.js` moves the camera. [The audit](audit/README.md#demo-tour) checks that every run is the same.

## Lighting and replays

Choose **Weapons** on either map to stage one shot. The list holds every hand weapon, load, thrown item and device in Ground, and every vehicle weapon, engine and device in City. Pick a shooter and item, then use **Place** and **Aim** on the map or enter coordinates. **Frame** centers the shot. Use **Muzzle**, **Impact** or the time slider to inspect the light on nearby surfaces. **Reset** restores the scene. Press **Esc** to close the playground.

Open [Battle](https://khallmark.github.io/OpenAIpoc/?map=1&battle=1&t=14&cam=close) to pause the city replay at 14 seconds. Select **Before** to compare the same frame without damage. **Dynamic** shows time and weather controls. **Current** returns to fixed lighting. In [Battlescape](https://khallmark.github.io/OpenAIpoc/ground/#02/plan0/2), select **Fire** to start a repeatable scene. This browser demo uses the mesh-order-independent replay timeline. Use the original preview build and matching render packs to reproduce older recordings.

## Vanilla and Enhanced materials

**Display → Vanilla** draws the city as before. **Enhanced** gives named walls, roofs and glass their own material, so highlights follow the sun, lamps and shots. The first press downloads about 90 KB for the current map. The Alien Dimension needs no download, because its models name their own materials. Add `look=enhanced` to an address to start with it. Choose **Materials** under **Lighting pass** in the same menu to see which material each surface has. Magenta surfaces have no name yet and keep the old color rules.

`materials/` has one file per material, with its finish, its grain and the pictures it covers. [The coverage report](audit/README.md#material-coverage) lists every picture without a name.

## Vehicles

Select [Vehicles](https://khallmark.github.io/OpenAIpoc/models/?show=vehicles) to inspect all 33 vehicles and change their loadouts. Slots, sizes and standard equipment are the game's, from `vehicles/loadouts.json`, which `vehicles/assemble.py` writes. The four flight models are in the hangar under **Fly**.

The page shows the old vehicle hulls, the original sprites and the UFOpaedia pictures beside the models. The site build takes them from the [originals release](https://github.com/khallmark/OpenAIpoc/releases/tag/viewer-originals-v1). To make them again, make the reference folder that `models/compare.py` describes and run these commands from `tools/city-explorer` with your own CD. Then pass `build/originals` to `pages.mjs` as its last argument.

```sh
mkdir -p build/originals
uv run vehicles/assemble.py /path/to/cd.iso --output /path/to/reference/vehicles
node vehicles/bodies.js > build/bodies.json
uv run vehicles/carve.py /path/to/reference/vehicles --bodies build/bodies.json
cp -R /path/to/reference/vehicles build/originals/vehicles
uv run --with numpy --with pillow --with pycdlib models/sprites.py /path/to/reference build/originals/sprites.json
```

## Run the public version locally

With Node.js 24 and Python 3, run these commands from `tools/city-explorer`. Use a new output directory on each build.

```sh
FULL_VIEWER=1 node pages.mjs scenes _site
python3 -m http.server --directory _site --bind 127.0.0.1 8000
```

The first build downloads [city and character artwork](https://github.com/khallmark/OpenAIpoc/releases/tag/viewer-assets-v1), the [original Alien Dimension picture](https://github.com/khallmark/OpenAIpoc/releases/tag/viewer-alien-v1), the [original sprites, UFOpaedia pictures and old vehicle hulls](https://github.com/khallmark/OpenAIpoc/releases/tag/viewer-originals-v1) and [Ground renders](https://github.com/khallmark/OpenAIpoc/releases/tag/viewer-ground-v4). It verifies each archive's SHA-256 before extraction. To reuse the extracted files, copy `build/viewer-alien-v1-alien-sprites/sprites-alien.bin` into `build/viewer-assets-v1-city-sprites`, then run `node pages.mjs scenes build/site build/viewer-ground-v4-ground-full build/viewer-assets-v1-city-sprites build/viewer-assets-v1-characters build/viewer-originals-v1-originals` and serve `build/site`. For an offline preview without sprite comparisons or characters, omit `FULL_VIEWER=1` and use the reduced scenes in Git.

## Lighting lab

**Lighting** in City and Battlescape opens a panel with an anti-dither filter and full ray tracing. Both start off. Ray tracing needs **Dynamic** lighting and the full 3D view, so ticking it selects Dynamic. The Models page has the filter alone, under **Display → Lighting lab**. The code loads on the first press; until then a page draws as before. Press the button again to hide the panel and keep the effects. Add `?lab` to an address to open the panel at once, or `?lab=undither,path` to start with both on. If a device can't run the tracer, the viewer goes back to its normal picture and says why.

In **Settings → Pages**, select **GitHub Actions** as the source. **Publish OpenApoc viewers** builds viewer pull requests, then deploys only `_site` when viewer changes land on `develop` or you run the workflow manually on `develop`. If a download fails or its checksum changes, the build stops and the previous deployment stays online. Removing a release does not unpublish the site.

## Shields and cloaks

[fields.js](fields.js) draws the shields and cloaking fields of City, Battlescape and the Models page. X-COM's are made of hexagons, with a blue shield and a teal cloak. The aliens' are drifting cells, with a violet shield and a green cloak. A shell bends the view behind it, lights what is round it, and shows each blow running over it from the point it struck. A cloaked craft or person bends the background and keeps 95/255 of its own color. With ray tracing on, shells mirror the scene, show in reflections and light the scene through the tracer.

Blue shields, a struck shield's ball of current (`DOODAD_27_SHIELD`) and the 95/255 come from the game. The two sides' patterns, the violet and teal, and the bending are this project's own. Try them under **Weapons**, with a disruption shield or a cloaking field.

## What's public

The WebGL viewer comes from [OpenApoc](https://github.com/khallmark/OpenAIpoc). The city and Alien Dimension scenes contain exterior shapes, placements, reduced day and dusk colors sampled per face, a minimap boundary and camera presets. Ground scenes contain triangles, draw batches and placements. Git stores half-resolution RGB555 materials. The separate full release includes full-resolution RGBA textures with the original sprite artwork and drawing order. The originals release holds the sprites, equipment screens and UFOpaedia pictures of the models, and the old vehicle hulls painted with them. Anything rendered by a browser can be copied. Neither build includes the CD image, original map files, collision tables, executables or building records. Some hidden faces are inferred from symmetry. The flight demo runs independently of OpenApoc and uses the skyline for clearance.

## Rebuild geometry privately

Viewer and shader changes need only the public build above. To change reconstruction rules, use your own game CD image, [uv](https://docs.astral.sh/uv/) and Node locally. Only run the validator and baker on a page you built yourself: they execute the model code in it.

```sh
uv run assemble.py /path/to/cd.iso
node validate.mjs
node bake.mjs build/city-explorer/index.html build/review
cp scenes/ground-*.bin build/review/
node pages.mjs build/review build/preview '' build/review
```

Never serve or upload `build/city-explorer/index.html`. It contains original data for the offline projection and voxel diagnostics. Serve only `build/preview` to review the new scenes. After review, replace only the five `scenes/city-[1-5].bin` and five `scenes/materials-[1-5].bin` files. The Alien Dimension needs neither the page nor the validator:

```sh
uv run alien/extract.py /path/to/cd.iso
node alien/bake.mjs build/alien/map.bin build/review
```

After review, replace `scenes/city-alien.bin`.

Its organisms, flora, crystals, mushrooms, tubes, basalt pillars, loose stones, craters and pit are GLB models in `alien/models/`. Edit them in Blender, apply every rotation and scale, and bake again. Each object is one model, named as the baker looks it up. The names of its materials (`rock`, `lava`, `crystal`, `flesh`, `flora`) choose how the viewer lights it. The objects stand apart only so that Blender shows them all; keep each origin where the model meets its place on the map. Only the rock itself has no model: `alien/terrain.mjs` rebuilds it from the heights in the original map.

`alien/extract.py` writes original map data to `build/alien/map.bin`; keep it out of Git. The baker also writes `sprites-alien.bin`, the original picture. The public build takes that picture from its own release, `viewer-alien-v1`. When it changes, publish a new release and update its tag and checksum in `pages.mjs`.

GitHub Actions never needs access to the source material.

The code is licensed under GPL-3.0 (see LICENSE). `scenes/toronto.bin` contains information licensed under the [Open Government Licence – Toronto](https://open.toronto.ca/open-data-license/), and tracks and roads © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), under the ODbL. This is an unofficial fan project. Original game art and trademarks belong to their respective owners.
