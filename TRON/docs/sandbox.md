# Sandbox playground (test tool)

The sandbox is a set of worlds and test commands for the test bot (`TRON/docs/test-bot.md`): an AI, a weapon or a
light cycle race in a known place, from one command, with a pass or fail result. The repository holds no retail
data: the tools read the player's game data at run time and write the worlds outside git.

## Run a scenario

```sh
node TRON/tools/test/testbot.mjs --rundir <run dir> TRON/tools/sandbox/box-ic.txt
node TRON/tools/test/testbot.mjs --docker arm64 TRON/tools/sandbox/box-ic.txt
```

The driver builds or derives the world of the scenario, starts the game in it, waits until the player plays,
runs the script and ends with `RESULT ok` or `RESULT fail` (exit code 0 or 1). The world goes to `<out>/rez`
(`/tmp/testbot-<name>/rez`, or `<build dir>/bot-<name>/rez` with `--docker`: the container sees only the
repository), unless `--rez` or `@rez` gives another folder.

| Scenario | World | What it checks |
|---|---|---|
| `box-ic.txt` | Our box world (`box-arena.json`: one room, one AI volume) | An IC walks on our AI volume, hurts the player, and the bot kills it |
| `m02-03-arena.txt` | m02-03, derived (`m02-03-arena.json`) | The bot fights ICs from the level templates and the Finders of the level at the cover of the courtyard |
| `m01-02-corridor.txt` | m01-02, derived (`m01-02-corridor.json`) | The bot walks the corridors on the AI path, and fights an IC in a corridor |
| `halfheight-grid.txt` | Our box world (`halfheight-grid.json`: a low wall, a chest-height wall, a crate and a glass pane that are world models) | A grid walk east jumps the low wall and walks around the rest, without a stop |
| `halfheight-ai.txt` | Our box world (`halfheight-ai.json`: two AI volumes over the crate and the glass pane) | The dry run of the AI path stops at the glass pane (a world model that never moves), and the walk plans that leg on the grid, without a stop |
| `nav-halfheight.txt` | Our box world (`nav-halfheight.json`: a thin rail 28 high over the whole width, a bar at the waist (40 to 64), a bar at the head (80 to 104), a slot 44 wide in a wall, no AI volume) | The obstacles that the knee and chest rays of the first grid miss: a grid walk east jumps the rail, walks around the bars and does not take the slot (the map senses it closed with the box and the walk plans again), without a stop; `percept at` shows the rail at the feet, the bars at the waist and the head |
| `nav-ledge.txt` | Our box world (`nav-ledge.json`: a walkway 48 high and 56 wide whose AI volume is wider than it, stairs, a platform 64 over the walkway) | The player steps off the walkway to the floor beside it, under the walkway volume (the m02-03 ledge of round 3), then walks to the platform: the AI path starts on the floor volume, climbs back on the walkway and jumps to the platform, without a jump from the floor |
| `nav-jumps.txt` | Our box world (`nav-jumps.json`: three platforms 256 high with gaps of 128 and 160, steps of 16, 20 and 24 on the floor) | The jump model: the gap of 128 is jumped both ways on a grid path, the gap of 160 is refused at the edge (no walk off), the step of 16 is walked, the steps of 20 and 24 stop the player. Pass: no `fall of` in the log |
| `fight-edge.txt` | Our box world (`fight-edge.json`: a platform 400 high with an AI volume on its top, the player 30 from its edge) | Four ICs on the platform; the fight with chase must not take the player off the platform (`edge guard` lines give the stopped moves). Pass: no enemy left, no `fall of` |
| `nav-failjump.txt` | Our box world (`nav-failjump.json`: a platform 112 high, stairs far east and a bridge back) | With `climb 130` the grid plans the jump up the platform; it fails twice (a running jump rises about 100), the map learns it, and the walk plans again and takes the stairs and the bridge. Pass: on the platform, `learned: 2 failed jumps`, no third try |
| `nav-stacked.txt` | Our box world (`nav-stacked.json`: a mezzanine slab 176 high over the middle of the room, stairs up at its west end, five `InfoString` panels that take rays but are not solid, three of them under the mezzanine) | Walks on the lower floor through the panels, up the stairs and on the mezzanine. `percept at` shows two floors under the mezzanine and open passages through the panels. Pass: `0 replans` |
| `nav-door-closed.txt` | Our box world (`nav-doors.json`: a full-height wall with `Door1`, a `SlidingDoor` that the player opens, and a gap far north with `GapDoor`; triggers that lock or open `Door1`) | `Door1` is closed on the AI path: the walk stops at it, presses the activate key and walks through |
| `nav-door-locked.txt` | Our box world (`nav-doors.json`) | `LockTrigger` locks `Door1` after the plan: the activate key fails, the walk excludes the door link and walks through the gap |
| `nav-door-late.txt` | Our box world (`nav-doors.json`) | `Door1` is locked and `GapDoor` closes the gap; `LateTrigger` opens `Door1` 8 s later. The `goto` fails at the closed doors, waits 2 s and plans again until `Door1` is open, then walks through |
| `nav-push.txt` | Our box world (`nav-doors.json`) | The two pushes of the game (`push`): an AI in melee pushes the player 160 off the walk, and the walk plans again from the feet; a door push in the doorway stops the walk, which walks on. Pass: the walks arrive, at least 1 replan |
| `build-notes.txt` | Our box world (`box-arena.json`), three build notes spawned by class | With `notes on`, a walk takes the two notes near it and leaves the far one |
| `head-aim.txt` | Our box world (`box-arena.json`), four ICs one after the other | A/B of the aim on one build: two fights with `aimchest`, two with the head aim; the result lines give the shots and hits for each kill |
| `perm-bins.txt` | m02-02, derived (`perm-bins.json`: `ArchiveBin01` and `ArchiveBin02`) | The bot downloads permission set 4 once, then skips it, skips set 3 after `give pset 3`, and skips the set 3 item of an item window |
| `subs.txt` | Our box world (`box-arena.json`) | `subs auto combat wait`: the duplicate dialog keeps the clean owned Cluster and not the infected gold copy; disinfect fixes the infected mithril and port the foreign MegaHurtz, the foreign Sequencer beta stays (the player has Sequencer gold); the memory then holds Sequencer, Cluster, mithril and MegaHurtz, not YAmp; the build points go to the ratings; `reserve auto` keeps two shots of the Cluster with its subroutines |
| `health-floor.txt` | Our box world (`health-floor.json`): a full-height wall between two halves, a closed cell with an IC, three AI volumes | Under 50 % health (`health 45`), the `fight ... nochase` ends quiet with the IC on the server: the bot retreats to the patch routine P1 behind the wall before the walk. The walk around the wall (5050 units) takes more than the old limits (10 s; 10 s plus the straight distance), and the retreat goes on at 45 %, over the 40 % of the plain low-health retreat. Pass: P1 used, health 95 |
| `m01-02-alarm.txt` | m01-02, derived (`m01-02-alarm.json`: the retail base, the security rezzers, their rez points and their `Alarm`s) | Without the permission sets the bot leaves the rezzer SR05 on and logs why; with them, after the alarm sounds (setup `cmd msg SR05.SecRezzer ON`), a walk switches it off |
| `lc-arena.txt` | m02-01, derived (`lc-arena.json`: the grid of race 1 with its powerups and speed zones) | The bot rides 60 s against two wandering AI riders (race 1 templates) |
| `lc-chasers.txt` | the same | Three rides against three aggressive riders (race 2 templates), each from a fresh start: a measure of the light cycle AI of the bot (time on the cycle, crashes) |
| `lc-fight-chasers.txt` | the same | Five rides of `ride fight` (the fight mode of the campaign races) against the three chasers, each after `reset`, then `?wait-for object R<n> gone` for each rider. The measure of the fight mode: `testbot-summary.mjs` counts the rides, the crashes and the wins (no crash, then no rider left) |
| `lc-fight-arena.txt` | the same | As `lc-fight-chasers`, against the two wandering riders of race 1 |
| `lc-fight-powerups.txt` | m02-01, derived (`lc-powerups.json`: `lc-arena.json` and ten more powerups, so that each type is there; respawn 15 s) | As `lc-fight-arena`, with the powerups: the trace gives each pickup and use of the bot (`"k":"pu"`) |
| `lc-powerup-reach.txt` | Our box world (`lc-powerup-box.json`: four straight lanes, 15 Shield powerups on each at lateral offsets 0 to 125, floating 64 or 256 over the floor) | Run with `LT_DEBUG_LIGHTCYCLE=1`. The player (two rides, no key) and two straight AI riders (`GoForward`) cross the rows; the log gives each pickup with the offset of the rider. Pass: the player takes the powerups at 98 and the AI at 114 (retail reach 101 and 116) |

## Scenario file

A scenario is a test bot script with a header of `@` lines. The header lines can be anywhere, but each script
line keeps its id `s<line number>`. The driver runs `s0 wait-for playing` first.

| Header line | Meaning |
|---|---|
| `@world box <description.json>` | Builds our own world with `TRON/tools/world/ltworld-build.mjs`. The path is relative to the scenario file |
| `@world derived <retail world> <filter.json>` | Derives a world from a retail world (`m02-03`, or a path `worlds/...`) with `TRON/tools/world/ltworld-derive.mjs` |
| `@world retail <world>` | The retail world as it is |
| `@name <name>` | The file name of the world (default: the scenario file name). The world path is `worlds/sandbox/<name>` |
| `@rez <folder>` | The resource folder of the world (relative to the scenario file) |
| `@timescale <n>` | The speed, if the driver gets no `--timescale` |
| `@define <alias> <template or class> [Prop value; ...]` | An alias for `spawn` |
| `@spawn <alias, template or class> [at x y z] [yaw d] [name n] [Prop value; ...]` | A `spawn` line at this place of the script |

A `spawn` line of the script can also use an alias: `spawn ic at 0 0 600 name IC1` becomes
`spawn CAIHuman at 0 0 600 name IC1 ModelTemplate IC_Regular; ...`. The properties of the line come after the
properties of the alias, so they win.

The checks are the lines of the script: a failed command (not a `?` line) fails the scenario, and `expect`,
`grab` and `wait-for` test the results. For example:

```
aidata 4000
grab pos=(-?\d+),(-?\d+),(-?\d+)
wait-for object IC1 far 40 from $1 $2 $3 timeout 30
```

## Test commands of the sandbox

They are bot commands (`TRON/docs/test-bot.md`). The server answers them only with `LT_TESTBOT`, and it logs each use
with `LTSANDBOX` in the game log. They skip the rules of play: use them to set up a test, not as a step of a
level proof.

| Command | What it does |
|---|---|
| `spawn <template or class> [at x y z] [yaw d] [name n] [Prop value; ...]` | Creates an object as the `Spawner` objects do: from a template of the world (an object with `Template` set), else from a class. Without `at`, 200 units in front of the player. The name must be free (default `Sandbox<n>`). The result gives the position after the floor snap |
| `give [weapon\|sub\|proc\|prim\|add] <name> [version] [condition]` | Sends the player the level message of the retail levels: `ACQUIREWEAPON` (with its primitive and subroutine), `ACQUIRESUB`, `ACQUIREPROC`, `ACQUIREPRIM`, `ACQUIREADD`. Without a kind, a weapon name or a subroutine name. A subroutine that the player has opens the duplicate dialog, which pauses the game: answer it with `keep owned` or `keep new` |
| `give pset <1-8>`, `give buildpoints <n>`, `give ideal [weapons\|subroutines\|procedurals\|buildpoints]` | `ACQUIREPSET`, `ADDBUILDPOINTS`, `IDEALLOADOUT`. A sandbox world has no mission, so `give ideal` gives nothing there (the log says so) |
| `god on\|off`, `health [n]`, `energy [n]` | God mode; sets the health or the energy (at most the maximum). Without an argument, they report |
| `remove <name>` | Removes an object (not the player) |
| `push <x y z> [radius r] [delay s] [for s] [strength n]` | The push of the game (`CPlayerObj::PushCharacter`, as an AI in melee or a door that an AI opens) from that point: while the player is within the radius, the client pushes it away. Defaults: radius 200, delay 0, 1 s, strength 800. A moving world model does not push the player (the player moves on the client) |
| `reset` | Starts the current world again, as `+runworld` does. An open message box gets Enter first (`TRON/docs/test-bot.md`, `load`) |
| `timescale [n]` | Sets the `TimeScale` console variable (more than 0, at most 16) |

`aidata` gives the position and the current AI volume of each AI (`pos=x,y,z volume=<name>`): an AI that walks
on the AI volumes has a volume name, an AI off the volumes has `-` and cannot move.

## Our own worlds (`TRON/tools/world/ltworld-build.mjs`)

A description is a JSON file: one box room seen from inside (`room.min`, `room.max`, retail texture names, a
vertex light) and a list of objects (class and typed properties). `blocks` adds solid boxes inside the room
(`min`, `max`; the texture `room.textures.block`): a block is part of the main world, or, with `"worldModel": "<name>"`,
a world model and a `WorldModel` object of that name that does not move. With `"object": {"class", "props"}` the object has another class and more
properties (a `SlidingDoor`; it must set `"AWMType": ["longint", 1]`, a hidden property that DEdit writes, or it does
not move). An `AIVolume` object makes the floor walkable
for the AI. See `TRON/tools/world/README.md`.

## Derived worlds (`TRON/tools/world/ltworld-derive.mjs`)

A derived world keeps the geometry, the render data, the light grid and the blockers of a retail world byte for
byte, and rewrites only its object section with a filter:

- `keepTemplates`, then `dropNames`, `keepNames`, `dropClasses`, `keepClasses`, then `default`: the first rule
  that matches decides. Names and classes are exact, globs (`AI*`) or `/regex/`.
- `set`: changes properties of kept objects, for example the position of `GameStartPoint0`.
- `add`: more objects, in the format of the builder.
- `include`: another filter first. `TRON/tools/sandbox/retail-base.json` keeps the world models (doors, switches,
  moving parts), their key framers, the lights, the AI volumes, regions and nodes, the sky and the sounds, and
  the templates; it drops the characters, the scripts, the triggers, the cameras and the items.

The tool reads the retail world from the `.rez` files of the game data (`TRON_GAME_DIR`, default
`~/games/tron2`) in the mount order of the game: the last file that has it wins (m02-03 comes from
`gamep5.rez`). A door that a dropped trigger opened stays closed.

Round trip test (each retail world: read, write with no change, compare the bytes; once with the raw objects,
once with each property decoded and encoded again):

```sh
node TRON/tools/world/ltworld-derive.mjs --roundtrip m01-01 m01-02 m02-01 m02-02 m02-03
```

## Light cycles

A derived light cycle world keeps the `LightCycle*` objects (powerups, speed and slow zones) and the rider
templates (`AILightCycle` with `Template` set). The scenario puts the player on a cycle with the level message of
the retail pit triggers, `cmd msg player (startlightcycle)` (`startsupercycle` for the super cycle), and spawns the
riders from the templates (`Behavior` `wander` in race 1, `aggressive` in races 2 and 3, but the retail AI
ignores `Behavior`; `CycleColor` changes the color). A crashed rider derezzes; its `CrashCmd` goes to a dropped counter and only logs. `ride for <s>` rides with
the autopilot of the bot, and `reset` starts the next try from the start. With `LT_DEBUG_LIGHTCYCLE=1` the game log
gives each crash and its cause (`body of Player touches R2`, a trail, a wall).

The riders (`TRON/ObjectDLL/AILightCycle.cpp`) follow the retail AI update (OBJECT.LTO 0x10004a10) and nothing more: the
sensors, the turn gate, the forced turns, the side scores with the +10 for the side opposite the last turn, the chase,
the homing and wander turns, and the powerup rules. The sensors and the line of sight see the trails and the edges
of the enabled AI volume boxes, not the level geometry, as retail (0x1000a6d0): a derived world must keep the
`AIVolume` objects, or the riders see no wall. Retail has no rule against loops, so a rider can ride in circles
and box itself in with its own trail, mostly in m06-03. When the last turns all go to one side and the last trail part
is shorter than the part two corners before it, the rider says its "stuck" line, fires a held missile if a trail is
ahead, and uses a held trail reset if the player is close, as retail does. `TRON/tools/test/lc-rider-loops.mjs` counts the loops, the circling and the laps of the riders in a
game log written with `LT_DEBUG_LIGHTCYCLE=1`.
