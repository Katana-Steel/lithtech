# World file tools (test sandbox)

Node.js tools for LithTech Jupiter world files (version 85), for the test sandbox (`TRON/docs/sandbox.md`). They hold no
retail data.

- `ltworld-read.mjs <world.dat> [--objects] [--class <name>]` reads a world as the engine loader does and prints
  its sections. It checks that each section ends where the header says that the next one starts.
  `readWorld(buf, { renderGeometry: true })` also keeps the vertices and triangles of the render blocks.
- `ltworld-build.mjs <description.json> <out.dat>` writes a world of one box room seen from inside, with optional solid
  blocks inside it (`blocks`, in the main world or as world models; a world model block can have another object class
  and more properties with `object`, for example a `SlidingDoor`, which needs `AWMType` 1): the physics BSP,
  render data with vertex colors (no lightmap), a light grid of one cell, and the objects of the description
  (for example `WorldProperties`, `GameStartPoint`, `AIVolume`). Texture names are retail names: the game loads the
  textures from the player's data.
- `ltworld-derive.mjs <world.dat | retail name> <filter.json> <out.dat>` rewrites the object section of a retail
  world with a filter and keeps the other sections byte for byte. `--roundtrip <world>...` is its test.
- `ltworld-map.mjs --out <dir> <world>... | --all` draws a top-down SVG map of retail worlds from the player's data
  (floors shaded by height, walls, AI volumes, start, exits, switches, archive bins, I/O nodes, light cycle riders)
  and prints one JSON line per world (bounds, height bands, labelled markers, the share of AI volumes on a drawn
  floor). The frame is the played area (AI volumes, markers near them, the floors that hold or join them); walls are clipped
  to the floors they stand on. World models that a `KeyFramer` moves into the play heights are drawn at their key
  positions. If the physics floors hold few AI volumes, the render floors are tried. `--legend` prints the legend. Write the maps outside the repository: they come from retail data.
- `rez.mjs` finds a resource in the `.rez` files of the game data, in the mount order of the game.
- `scenario.mjs` reads the header of a scenario file for `TRON/tools/test/testbot.mjs`.
- `sandbox-box.json` is the smallest description that the game loads.

Put the world in a folder and mount the folder as a resource tree. The world path is relative to the folder:

```sh
mkdir -p /tmp/sandboxrez/worlds/sandbox
node TRON/tools/world/ltworld-build.mjs TRON/tools/world/sandbox-box.json /tmp/sandboxrez/worlds/sandbox/box.dat
node TRON/tools/test/testbot.mjs --rundir <run dir> --rez /tmp/sandboxrez --world worlds/sandbox/box script.txt
```

A scenario file does these steps for you (`TRON/docs/sandbox.md`). Do not put a world made from retail data in the
repository.
