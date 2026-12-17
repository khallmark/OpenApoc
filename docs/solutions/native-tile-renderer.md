# Native tile renderer mods

This fork can load one trusted desktop renderer alongside ordinary mods. A stock
OpenApoc executable without the loader cannot run these modules. The default
renderer stays classic. Build `OpenApoc` and `OpenApoc_Voxel`, then copy the
contents of `build/mods/voxel` to `voxel/` under the game's configured
`Game.ModPath`. Keep `base/` in that same directory. Launch with
`--Game.Mods=base:voxel --Game.TileRenderer=voxel` (keep any other data mods
in the list). Clear `Game.TileRenderer` to revert. Enabling a data mod alone
never opts into running its native code.

Ship `modinfo.xml` and `tiles` with the platform's CMake module suffix, built
for the player's OS and CPU. Native modules run with the game's permissions.
Do not package the CD, extracted assets or private reference inputs. The CPU
city backend needs no viewer checkout. For the GLES version, configure with
`-DCITY_RENDERER_JS=/path/to/renderer.js` and EGL/GLES3 development libraries.
The shader source is compiled into the module; the game does not run JS.
See [the pixel checks](city-pixel-parity.md) for the matching reference setup.

## Local model images for the fixed gameplay camera

City scenery is reconstructed at runtime from the player's game data. For
vehicles and battles, run the reference's `ground/assemble.py` locally first.
Build `OpenApoc_Explorer` with the matching city and ground shaders. For unit
poses also configure `CHARACTER_VIEWER_JS` and pass the roster directory:

```sh
node tools/bake_tile_models.mjs build/bin/OpenApoc_Explorer "$VIEWER_ROOT" \
  build/mods/voxel/models.dat "$ROSTER"
```

This uses the C++ renderer to project the models once, so entering a battle
doesn't start a second render loop. Keep `models.dat` private and rebuild it
when the geometry, shader or source art changes. Without it the module still
draws the city. It does not generate arbitrary camera angles in battle.

The object pass matches individual static tactical pieces, complete unit image
pack combinations in resting poses and flat flight with stock exterior equipment.
Internal modules such as cargo and passenger space don't change the hull.
Unmatched or mixed appearances, held items, movement animations, special
effects and multi-cell replacements stay classic. Per-piece images do not
reproduce scene-wide cast shadows. The mod contains no gameplay logic.

## Replacing the module

Implement `openapoc_tile_renderer_v1` from
[`tilerenderer.h`](../../game/ui/tileview/tilerenderer.h) with C linkage and
export it from the replacement library. Use a different folder and set both
options to its name. The function returns a static table. Each view owns a
separate instance. Join background work in `destroy` before the game unloads
the library. The host copies pixels synchronously. Never retain input pointers.

`city` replaces the human city's isometric scenery. Return zero when a frame
is unavailable. Return the same nonzero revision when only the screen offset
changes, and a new revision when any pixel changes. Alpha encodes the nearest
surface's draw floor, not opacity. The host interleaves these layers with the
game's moving objects. `object` instead supplies ordinary straight-alpha RGBA
for a visible object at its existing draw position. The host caches the answer
(including a miss) by kind, ID, pose and facing. Either callback can be null.

The game still handles input, picking, visibility, simulation, HUD and strategy
maps. Unsupported objects, missing modules and incompatible entry points use
the original draw path. **V** opens the separate inspection camera; it does not
change the live camera or enable the mod.
