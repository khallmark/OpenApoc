# Check native city, flight, Ground and character pixels against WebGL

Use the same trusted [JS checkout](../../tools/city-explorer)
for the reference pages and the native shaders. The public city (MPD3) uses
quantized day and dusk colors. Compare it separately from the private
sprite/voxel reconstruction. Neither the game nor the preview runs JavaScript.

## Recheck a new JS revision

On Linux x86-64 install the EGL, GLES3, SDL2 and zlib development libraries
alongside the normal OpenApoc dependencies. For the standalone viewer, install
pkg-config, Cairo and librsvg ≥ 2.46 for its controls and SVG cockpits. The
build reads the matching viewer's shaders, craft geometry, landmarks and
cockpits. Use Node 24 and Chrome for Testing
**Headless Shell 139.0.7258.154** with its adjacent ANGLE and SwiftShader
libraries intact. From the OpenApoc root:

```sh
viewer="$PWD/tools/city-explorer"
cmake -S . -B build -DENABLE_TESTS=ON -DEXTRACT_DATA=OFF \
  -DCITY_RENDERER_JS="$viewer/renderer.js"
npm install --prefix build/pixel-check puppeteer-core@24.16.2
export NODE_PATH="$PWD/build/pixel-check/node_modules"
export CITY_CHROME_HEADLESS_SHELL=/absolute/path/to/chrome-headless-shell-linux64/chrome-headless-shell
# Optional: directory containing ground-01.bin, etc. from the ground-v2 release.
export CITY_GROUND_FULL=/absolute/path/to/extracted/ground-full
# Optional: directory containing sprites-1.bin, etc. from city-v1.
export CITY_SPRITES=/absolute/path/to/extracted/city-sprites
cmake --build build --target check_city_pixels
```

After updating the JS checkout, repeat the last command. CMake regenerates the
shader headers if either renderer changed. The target builds fresh temporary
pages from that checkout, runs the comparisons and removes the pages. It does
not fetch or update the checkout. For full textures, verify both release archives
against the SHA-256 values in that revision's `pages.mjs` before extracting them.
Unset `CITY_GROUND_FULL` to skip full Ground, or `CITY_SPRITES` to skip city sprites.

The public checks cover 40 frames across five cities, including Twin stacks
from behind in daylight and at dusk, the rotunda, transfer station and spaceport. City
sprites add two frames per map, one at each time of day. Four seeded encounter
views cover both rides, stopped and moving. Four hangar views cover all craft.
Ground checks the first layout of Senate,
Police Station, Space Port, Power Station and Tubes. Both the reduced RGB555
scenes (GND1) and full RGBA scenes (GND2) exercise Model, Mesh and cutaway.
GND2 also exercises Sprites and Compare. Additional layouts cover Office and
Church details. With the animated lift shaders, both formats check Police
Station 13 at fixed times, including a close-up with and without wall seams.
The Luxury Apartments checks (`15/01/2` and `15/03/2`) use the desktop
preview's 1536 shadow map, 14 reflection steps and up to four samples per
pixel. They include the glass canopy and courtyard at 700 ms. The dome
sequence turns from 175° to 355°, checks a non-overlapping view at 130° and
returns to 175°. Other Ground checks use the lower-cost touch profile.
Set `CITY_CAPTURE_DIR` to an existing
absolute directory to save paired, top-down RGBA8 buffers.

## Inspect the same scenes in the native preview

Rebuild the scenes and the native shaders together after changing the JS
checkout. A new binary with an old site still displays the old buildings.
The preview reads local scene files without a CD or server.

```sh
site=$(mktemp -d build/viewer-XXXXXX)/site
node "$viewer/pages.mjs" "$viewer/scenes" "$site" "${CITY_GROUND_FULL:-}" "${CITY_SPRITES:-}" &&
  cmake --build build --target OpenApoc_Explorer &&
  build/bin/OpenApoc_Explorer "$site" 1 57
```

The optional arguments select the city (1–5) and a landmark (57 is Twin
stacks). Drag to pan, right-drag to orbit, double-click to focus and use the
wheel or +/− to zoom. Tab cycles landmarks. D toggles dusk, L lighting, F
filtering and M mesh. Home fits the city. G opens the nearest mapped Ground
scene within three tiles, or Police Station elsewhere. Esc returns to the city.
F1 hides controls. In the city, 1–3 select Upscaled, Filled and Mesh. With
city sprites installed, 4 and 5 select Sprites and Compare. Both lock the
camera to 45°/30°. Drag the divider, or click it and use the arrows, Home or
End. Switching back to 3D restores the free angle.

V or `fly` in place of `57` opens flight. Use 1/2 to change rides, F for
Follow, P to pause, drag to steer, W/S to move, A/D to turn and Q/E for
altitude. H opens the hangar, where 1–4 select craft and R/T/B select
portrait, top and underside. Esc steps back. The encounter is independent
of the game simulation.

In Ground, Left/Right cycles tilesets, Tab cycles layouts and Up/Down skips
empty floors. Drag or use Q/E to rotate, Shift-drag to pan, T for top view and
R to reset. W toggles walls and I isolates a floor. Use 1 for Model, 2 for Mesh,
3 for Sprites and 4 for Compare. Drag the divider to move the split. To start
at a specific layout and floor, use e.g. `1 'ground/#23/01/3'` after the site.

With a Ground viewer that includes `effects.js`, F plays or pauses the visual
demo, B replays, Home resets, and the brackets change the seed. Drag the clock
to seek. Changing layout clears the scene. These events only affect the
preview, never the game's simulation or the mod's object replacements.

Use the scenes baked from the same revision as the shaders. The Ground check
compares removal IDs and effect counts, then compares raw frames at the touch
profile's 1024 shadow resolution. Police Station exercises a wall hit, a
two-floor lift, damage and rewinds at 768 × 432. Construction checks switching
floors at the same time at 512 × 360 and 384 × 270. The camera stays fixed;
the checks exclude shake, storms, the CSS backdrop and HUD.

```sh
node tools/check_ground_fx.mjs "$viewer/ground" "$site/ground/full-02.bin" \
  build/bin/OpenApoc_Explorer "$CITY_CHROME_HEADLESS_SHELL"
node tools/check_ground_fx.mjs "$viewer/ground" "$site/ground/full-27.bin" \
  build/bin/OpenApoc_Explorer "$CITY_CHROME_HEADLESS_SHELL"
```

Use `full-15.bin` for the street-level squad under the apartment canopies.
The check changes floors and rewinds with the ambient clock fixed at 700 ms.
Build against the paired renderer and effects from #106 for depth-tested
actors and far-to-near domes. The shader baker detects the draw contract;
older viewer checkouts retain their original order. The sort changes only
the glass draw list, not map slots or the scripted replay.

With the actor support revision (#104), also run the command with `full-19.bin`
and `full-53.bin`. The first follows three actors off the walkway. The second
checks an actor whose floor disappears before the support underneath it.
Both check lower-floor visibility and rewind with a separate ambient clock:
2000 ms at Sewage Works and paused at the crash site. The roof map includes
hidden floors and changes on damage or rewind, never just because the camera
cuts a floor away.

For revisions that export `armourMesh` from `ground/effects.js`, run
`node tools/bake_ground_armour.mjs "$viewer" "$site/ground/armour.bin"` first
to enable the three planted suit meshes in the preview and the check. The
Police check then adds a walls-off squad close-up. Without this local file both
use the reduced figures. Append an existing output directory to either check
to save top-down RGBA8 pairs. Compare these directly: PNG export unpremultiplies
partially transparent pixels and can clip additive light.

Ground and slow city views (over 80 ms per frame) use a point-sampled motion
pass on the CPU. Releasing a drag or pausing for 55 ms requests a full GLES
redraw on a worker. On slow renderers, a window-resolution CPU preview can
sharpen the image while GLES finishes. A newer camera pose supersedes both
pending results. Both comparison dividers reuse rendered images while sliding.

For a specific map or tileset, append its number to the checker command:

```sh
node tools/check_city_pixels.mjs "$site/index.html" build/bin/test_city_explorer "$CITY_CHROME_HEADLESS_SHELL" 1
node tools/check_city_pixels.mjs "$site/ground/index.html" build/bin/test_city_explorer "$CITY_CHROME_HEADLESS_SHELL" 32
```

## Include the tactical roster

Install the libpng and libwebp development libraries. Use a writable private
copy of the matching roster site, including the character catalog, textures,
fitted studies, Three.js and the viewer modules. With the environment above:

```sh
roster=/absolute/path/to/private/roster
node tools/bake_character_studies.mjs "$roster"
cmake -S . -B build -DCHARACTER_VIEWER_JS="$roster/viewer.js"
CHARACTER_ALL=1 cmake --build build --target check_character_pixels
ln -s "$roster" "$site/characters"
build/bin/OpenApoc_Explorer "$site" 1 'characters/#antrp'
```

Rebake after changing the artwork, geometry or materials. The bake saves
parts, joint origins, portrait poses and paint projections in `rigs/`.
C++ moves the joints and renders shadows, shading and texture projections
at runtime. The short check covers every fitted study, including two points
in each walk cycle. `CHARACTER_ALL=1` adds the full pose catalog and checks
illustration sculpts from both sides. Keep `rigs/` and the site out of Git.

Press C from the city or Ground to open the roster. Use Left/Right to change
characters, Tab to change poses, Space to play or pause and C to toggle the
original reference. Drag the model to orbit, or drag the timeline to scrub.
Esc returns to the previous view.

## What a match proves

The checker reads the real WebGL drawing buffer and sends only scene data,
camera and mode to C++. Each side decodes the public data independently and
renders with the same ANGLE build. A single differing channel fails the run.
The first mismatch uses a top-left origin. The checker refuses the CPU fallback.

This measures scene pixels before UI and background compositing. It does not
measure camera input, motion drafts, cockpit overlays, Metal or other drivers.
The preview uses published scenes. The in-game V view uses a live scenery
snapshot, not the five published maps, flight demo or Ground layouts.
For a private five-map page, follow
the [model and original sprite checks](2026-12-15-city-explorer-parity.md).
With `CITY_CHROME_HEADLESS_SHELL` set, those also compare the 26 private
frames after a successful model check. Keep assets, pages, binaries and
captures out of Git.
