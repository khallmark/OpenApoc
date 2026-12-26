# Live 3D

Draws the City and Battlescape in 3D from any angle. It is a separate library: the game knows only the
[map renderer interface](../../examples/maprenderer/README.md), and without this module it
draws the Classic map as before. A city this module does not know stays Classic, and so does a
battle with a map part, unit or item that has no model.

```sh
cmake -S mods/live3d -B build-live3d -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DLIVE3D_CD=/path/to/cd.iso
cmake --build build-live3d
OpenApoc --Game.MapRenderer=$PWD/build-live3d/live3d/maprenderer.so
```

The path must be absolute. The build needs Node, uv, SDL2, Boost, EGL and GLES3. On macOS,
point `-DANGLE_DIR` at a folder with ANGLE's `include` and `lib`.

`LIVE3D_CD` is your own game CD, from which the build makes the Battlescape maps. Keep the
resulting `battle` folder private. Without it, battles stay Classic.

The models and shaders stay in `tools/city-explorer` on `develop`. The build takes them from
the commit in `LIVE3D_LIBRARY_REVISION` and bakes them into the build folder, so this folder
holds no copy.

| Key | Action |
| --- | --- |
| Q, E | turn the City |
| Z, X | turn the battle, where E ends the turn |
| R, F | tilt |
| wheel | zoom |
| T | Classic angle and size |
| G | Classic map and back |
| B | walls of the battle on or off |
| L | City light by the clock, or Classic colors |
| K | City weather: clear, rain, storm |

Not here yet: perspective and first person, fading what hides a followed craft, gates that react
to a crossing, muzzle flashes of craft that follow the aim, and damage to the ruins outside the
wall. In battle, solid rounds look like energy shots, and a thrown item does not leave from the
hand, because the game does not tell the module either.
