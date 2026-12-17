# 3D city explorer: private map parity

**V** in Mega-Primus opens a paused scenery snapshot. **Esc** returns to the
classic city. The GLES3 pass draws into a separate framebuffer and returns an
image to the existing 2D renderer. Without EGL, GLES3 or the viewer's shader
source, the explorer draws on the CPU. It caches the frame between inputs.
The first pass samples the indexed atlas directly. Releasing a drag or
stopping for 55 ms starts the full pass on a worker. Only the latest camera
can replace the draft, even if an earlier draw finishes after a new drag.

## Check the original shapes as well as JS

With `ENABLE_TESTS=ON`, run from the repository root:

```sh
cmake --build build --target OpenApoc test_city_explorer
ctest --test-dir build -R '^test_city_explorer$' --output-on-failure
node tools/check_city_explorer.mjs build/city-explorer/index.html
```

The CTest cases use synthetic tiles. The Node command executes the model code
from a **trusted local** JS build and pipes the five private layouts and expected
results to the native test. Pass the HTML path and optionally the test executable
path. Keep the generated page, original assets and screenshots out of Git.

Rebuild the JS page after each model change. Run its validator and the Node
comparison again. Check packed rectangles, triangle positions, UVs, lighting
and receiver flags, atlas indices, heights, both shadow maps and pick rays.

Two ports can agree on the wrong dimensions. For each new landmark, compare its
distinctive features against the original sprites at yaw 45°, pitch 30° and
scale √2. `comparePlant` composites the 3 × 7 × 5 source block directly, then
renders the isolated model with palette entries 224–229 highlighted. It checks
every pixel inside and around the arch (898 source pixels), window (762), fins
(1,033), link inset (95) and far inset behind the pipe (110). All five masks
matched exactly. This checks visible shapes at the original angle. Rear
surfaces remain inferred.

The reverse view exposes texture bleed that the original angle hides. At
1280 × 720, center (2630, 478, 60), yaw 226.8°, pitch 28.98° and scale
720/226 × 1.45², `comparePlant` checks 100 rows of the upscaled fin bank
against its solid silhouette, including one column outside each edge.

Check alignment from above as well. The four inside corners mirror the same
three steps about the pipe and the midpoint between the stacks. The wing
roofs, fin caps and central link share one height. `plantFinJoints` checks
both sides of each joint, the pipe crown and both stack rims without game
data. Inspect the shape without textures too: the original sprite shades
the near cap darker and can make a flush edge look recessed.

## Compare the rendered frames

Follow the [pixel comparison guide](city-pixel-parity.md) with the matching
native model and private JS revision. A model comparison alone cannot detect
depth, sampling or blending differences.
