# Native macOS build of Tron 2.0 (Apple Silicon)

The macOS build runs the engine, the Tron client and the server modules as native arm64 code.
SDL2 gives the window, the input and the OpenGL ES context. OpenAL gives the sound.
The Direct3D 9 renderer draws through an in-tree Direct3D 9 subset on OpenGL ES 3.0
(`runtime/render_a/src/sys/gles`). ANGLE translates GL ES to Metal.
The same subset is meant to run on WebGL 2 later, so it uses the WebGL 2 subset of GL ES 3.0 only.

## Requirements

- Xcode command line tools (clang and the macOS SDK).
- CMake, Ninja, pkg-config, SDL2, OpenAL Soft and mpg123, for example with nanobrew:

  ```sh
  nb install cmake ninja pkg-config sdl2 openal-soft mpg123
  ```

- Node.js: the build generates the Direct3D 9 base classes of the subset from `d3d9.h`, and the string table of `CRes`.
- The retail Tron 2.0 data, for example in `~/games/tron2`. The build never copies it.

The first CMake run downloads pinned files and checks their SHA-256 (`cmake/macos-deps.cmake`):

- the Direct3D 9 headers of dxvk-native `native-1.9.2b` (headers only);
- the Khronos GL ES 3 and KHR headers, at fixed commits;
- ANGLE (`libEGL.dylib`, `libGLESv2.dylib`) from the Electron v43.8.12 darwin-arm64 release.
  CMake copies both files to `build-macos/OUT`, next to `Lithtech`.
- the FFmpeg 9.1 source (`ffmpeg.org`), for the startup movies. CMake builds it once with
  `docker/linux/ffmpeg-bink.sh` (a few minutes) into `build-macos/_deps/ffmpeg-bink`, and copies
  `libavformat`, `libavcodec` and `libavutil` to `build-macos/OUT`. See [Startup movies](#startup-movies).

## Build

From the repository root:

```sh
cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TRON=ON -DBUILD_NOLF2=OFF
ninja -C build-macos
```

The build logs its git commit at start and writes it next to each save. To add a save version,
append one line to `TRON/Shared/TronSaveVersionList.h`. Read `TRON/docs/save-versions.md`.

## Run

Link the build and the retail data into a run dir. The script makes links and copies the
configuration files only:

```sh
tools/macos/tron-rundir.sh build-macos ~/games/tron2 build-macos/rundir
cd build-macos/rundir
./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez
```

To start a level directly, add `+runworld worlds/retailsingleplayer/m01-01`.

At start, the game window comes to the front. Set `LT_NO_RAISE=1` to keep it behind the other
windows, for example in test runs that must not take the focus.

The run dir links the retail `Movies` folder for the startup movies. A run dir made before this
link plays no movie: run `tron-rundir.sh` again.

### Application bundle

To start the game from the Finder or the Dock, make a `Tron.app` after the run dir:

```sh
tools/macos/tron-app.sh build-macos ~/games/tron2 build-macos/rundir
open build-macos/Tron.app
```

The bundle holds links to the build, a launcher that starts the game in the run dir, and an icon
that the script makes from the retail data with `sips` and `iconutil`. The 16 and 32 pixel sizes use
the 32x32 icon of `Tron.exe`. The larger sizes use the disc of the help image `HelpImg_Disc.dtx`
in `Game.rez` (`tools/macos/rez-dtx.mjs`).
Nothing of the retail data goes into the repository. Make the bundle again if you move the run dir.
Arguments after `open build-macos/Tron.app --args` go to the game.

### Retina displays

ANGLE makes the drawable in pixels, so on a Retina display
it is twice the window size. The window size in points is the resolution of the display menu, and
the engine keeps all its sizes in points. The shim gives the back buffer and its depth buffer the
pixel size of the window, and it scales the viewport, the scissor, `Clear`, `ColorFill` and
`StretchRect` to pixels. So the 3D view, the HUD and the menus are sharp to the pixel.

- The shim measures the scale once, from the first back buffer. It uses only an integer scale.
  Another scale logs a line and keeps the size in points.
- `LockRect` on the back buffer reads a copy at the size in points. Its unlock writes back only the
  locked rect, so the rest of the picture stays sharp.
- `LT_GL_NO_HIDPI=1` keeps the back buffer at the size in points.

## Window and fullscreen

The retail display menu has a resolution list and no window option. Retail reads the engine console
variable `Windowed`. The port uses this variable and one more:

| Variable | Values | Default |
|---|---|---|
| `Windowed` | 1 = a window of the resolution size, 0 = fullscreen | 1 |
| `BorderlessFullscreen` | 1 = fullscreen at the desktop resolution, 0 = fullscreen with a change of the display mode | 1 |

- **Command line:** `+windowed 0` starts in fullscreen, `+windowed 1` in a window. `+BorderlessFullscreen 0`
  picks the display mode change. The command line wins over `display.cfg`, and the game saves the value.
- **At run time:** Alt+Enter, or Command+Enter, switches between the window and fullscreen. The game
  saves the choice in `display.cfg`, as it saves the resolution of the display menu.
- **Resolution:** the display menu works in each mode. In fullscreen, the shim draws the picture at
  the resolution of the menu, scales it with its aspect to the screen, and draws black bars at the sides.
  The mouse positions go through the same scale, so the menus react under the cursor.
- **Borderless fullscreen** covers the screen in the current Space, below the notch, with no
  animation. `SDL_VIDEO_MAC_FULLSCREEN_SPACES=1` gives the macOS fullscreen Space.
- **Display mode change** (`BorderlessFullscreen 0`) uses the display mode nearest to the resolution
  and logs it, for example "the display has no 1024x768 mode. It uses 1280x800". The bars stay.
- **Retina:** the shim measures the scale on the window, before the fullscreen change, because macOS
  changes the window size later. The picture stays sharp in each mode.
- If macOS refuses the fullscreen change, the game logs it, stays in a window and tries again for
  about 2 seconds.
- The mouse is captured in play (relative mode) in each mode. In the menus, the cursor is free.
- `LT_GL_DUMP_WINDOW=<file.ppm>` writes the picture that the window shows, bars included.

## Speed up the game for play tests

`TimeScale` runs the whole game faster. It is off (1) by default, and the game does not save it.

```sh
./Lithtech -rez GameDLL.rez ... +TimeScale 4 +runworld worlds/retailsingleplayer/m01-01
LT_TIMESCALE=2 ./Lithtech -rez GameDLL.rez ...
```

`LT_TIMESCALE` sets the start value. `+TimeScale` on the command line comes after it and wins. The engine
limits the scale to 16.

The scale applies to:

- the server: AI, scripts and their delays, physics, projectiles, keyframers, the game time;
- the client: model and sprite animations, particles, ClientFX, the player movement and its
  prediction, the camera, the HUD timers and the subtitles, the head and aim tracking;
- the sounds: they play at a pitch equal to the scale and end in game time, so that a cutscene that
  waits for a voice line also runs faster. The voices sound high.

Above 1, the server splits each frame into several steps. Each step is not longer than a step at
scale 1 with the same frame rate (or 60 Hz, if the frame is shorter). The 0.2 s limit on the real
frame time stays. The client takes one step per frame. The game limits the player step to 0.1 s, so
the player movement keeps the scale only if a frame takes less than 0.1 s divided by the scale
(25 ms at x4).

With a scale other than 1, `LT_DEBUG_FPS` also prints the game time that the client and the server
counted per second of real time: `timescale=4.00 client_x=4.00 server_x=3.97`. `server_x` changes from
one line to the next, but its mean stays at the scale.

A save made at x4 loads at x1. The menus, the loading screen and the interface ClientFX use the real
time. The network timeouts too.

## Debug traces

| Variable | Effect |
|---|---|
| `LT_DEBUG_GL=1` | Logs each GL error with the name of the operation, and each new generated program. |
| `LT_DEBUG_GL_FRAME=<n>` | Logs each draw of frame `n`: vertex format, states, texture stages. |
| `LT_DEBUG_GL_TRIGGER=<file>` | Logs each draw of the next frame after you create the file (`touch <file>`). The game deletes the file. |
| `LT_DEBUG_GL_SOLID=1` | Draws all transformed geometry in magenta, to separate geometry problems from texture problems. |
| `LT_GL_DUMP=<file.ppm>` | Writes the back buffer to the file every `LT_GL_DUMP_EVERY` frames (default 60). |
| `LT_GL_DUMP_WINDOW=<file.ppm>` | Writes the picture of the window (bars included) to the file every `LT_GL_DUMP_EVERY` frames. |
| `LT_DEBUG_GL_HITCH=<ms>` | Logs each frame longer than `ms`, with the programs built and the texture uploads of that frame, and their time. |
| `LT_GL_PROGRAM_LIST=<file>` | Sets the program list file (see below). `0` turns the list off. |
| `LT_DEBUG_FPS=<seconds>` | Logs the frame rate (engine trace, as on Linux). With `TimeScale`, also the game time per real second. |
| `LT_TIMESCALE=<n>` | Runs the game `n` times faster (see above). |
| `LT_GL_SWAP_INTERVAL=<n>` | Overrides the swap interval of the presentation parameters. ANGLE on Metal still syncs to the display with 0. |
| `LT_GL_NO_PRESENT=1` | Benchmark: `Present` waits for the GPU with `glFinish` and does not swap, so the display sync does not cap the frame rate. The window shows nothing new. |
| `LT_DEBUG_INPUTFILE=<file>` | Reads each line of the file as an input event, then deletes the file: `keydown <SDL key name>` (`_` for a space, for example `Left_Ctrl`), `keyup <name>`, `mousedown 1\|3`, `mouseup 1\|3`, `motion <dx> <dy>`, `moveto <x> <y>` (window position, also used by the next button events), `wheel <dy>` (a mouse wheel event: positive is up), `console <command>` (an engine console command, for example `console ResizeScreen 1280 800`), `text <string>` (text input events with the rest of the line, as typed characters: edit boxes take them). A key line keeps the modifier keys of the file, so `keydown Left_Option` then `keydown Return` is Alt+Enter. On macOS, SDL names Alt `Left Option`. Tests use it to play a game window that does not have the focus. The game renames the file before it reads it, so a line written during the read stays for the next frame. A key name gives the key of the current keyboard layout: on AZERTY, `q` presses the key in the A position. `keydown #<SDL scancode>` presses a physical key, for example `#52` for the key right of `;` (`ù` on AZERTY). |
| `LT_TESTBOT=<file>` | Turns on the test bot. It reads commands from the file (see Test bot below). |
| `LT_DEBUG_DISC=1` | Logs `LTDISC thrown`, `recall sent` and `returned` with the game time. |
| `LT_DEBUG_DAMAGEFX=1` | Logs `LT_DEBUG_DAMAGEFX <game time> start\|stop <DamageFX>` for each screen damage effect of the player, and `nofx <ClientFX>` when its effect is not in the FX data. |
| `ANGLE_DEFAULT_PLATFORM` | The game sets `metal` if the variable is empty. Set `gl` to try the ANGLE OpenGL back end. |

## Light cycle autopilot (test tool)

The autopilot rides the local light cycle without a person at the keys, so a test can run a light cycle level to its end. It is off by default. The class is `CLightCycleAutopilot` (`TRON/ClientShellDLL/LightCycleAutopilot.h`). Other tools (for example a `ride-route` command of a test bot) build on it: keep its interface and the route file format below stable. Add new route features only as new optional parts, so that old route files load without a change.

| Variable | Effect |
|---|---|
| `LT_LC_AUTOPILOT=1` | Turns the autopilot on. Without a route, it rides with sensors like the AI riders and goes to the waypoints of `LTAutopilotGoal`. |
| `LT_LC_ROUTE=<file>` | Follows the route file. Give an absolute path: the game runs in its run dir. The route starts at the start point of the level. After a retry (a ride from a checkpoint), the route stops. |
| `LT_DEBUG_LIGHTCYCLE=1` | Logs the light cycle events (`LTCYCLE ...`), the autopilot plans and turns among them. `nocrash` also keeps the local cycle alive. |

Console variables (set them with `LT_DEBUG_INPUTFILE`, line `console LTAutopilotLeg "gate5"`):

| Variable | Effect |
|---|---|
| `LTAutopilotLeg` | The name of an `exit` leg. The autopilot leaves its loop or hold and follows that leg. The game clears it at the start of each ride. |
| `LTAutopilotGoal` | `x z [x z ...]`: waypoints of the autopilot without a route. A reached waypoint (400 units) is dropped from the list. |

Interface of `CLightCycleAutopilot`:

- `static bool IsEnabled()`: true with `LT_LC_AUTOPILOT=1`, a bot route, or a bot ride.
- `static void SetBotRide(bool)`: the test bot turns the autopilot on without a route.
- `void Reset()`: call it when a ride starts (a race or a retry). It loads the route file at the first ride.
- `void Update(CLightCycleClientMgr&)`: call it once each frame while the local cycle rides. It turns the cycle with the left and right commands, and uses a held powerup at once.

### Route file

A text file, one line for each part: `<name>|<data>`. The legs run in the order of the file.

| Line | Meaning |
|---|---|
| `grid\|<file>` | The clearance grid of the planner (absolute path). Required. |
| `<name>\|x z x z ...` | A path: turn points on the floor. Each part between two points is along the x axis or the z axis. The first point is the start of the leg. |
| `<name>\|loop x z x z ...` | A closed hold loop. The leg before it is the approach and ends at the first loop point. The loop must be longer than the trail. |
| `<name>\|hold x0 z0 x1 z1` | A hold without a loop in the rectangle. |
| `<name>\|exit x z x z ...` | A path that starts only when `LTAutopilotLeg` names it. If its first point is a point of the loop, the cycle rides the loop to it. Else the planner plans a way to it. |

After the points, each leg can have parts, each one after a `;`:

- `; closed x0 z0 x1 z1 [x0 z0 x1 z1 ...]`: boxes of closed gates. The plans of the leg do not cross them.
- `; region x0 z0 x1 z1`: the rectangle of the hold that replaces a cut loop.
- `; riders-down` (exit legs only): the leg starts by itself when the last rider of the race crashed (at least one rider rode in this ride, and none rides now). The test bot cannot set `LTAutopilotLeg` during `ride-route`, so a race that ends when its riders derez uses this part.

The autopilot logs an unknown part, a leg with bad points and a file that it cannot read, and then it does not use them.

Headings: 0 is +x, 1 is +z, 2 is -x, 3 is -z. If a trail blocks the route, the planner (`LightCyclePlanner.cpp`, without engine types) plans a detour to a later point of the route, or holds in the region and comes back to the route later.

Grid file (`LCG1`): the 4 bytes `LCG1`, two `int32` (cells along x, cells along z), three `float` (x and z of the corner, cell size), then one byte for each cell, row by row along x: the distance to the nearest map obstacle in steps of 8 units. The route tools (`plan.mjs`, `verify.mjs`, the `sim` simulator) are outside the repository: they read the retail world files, which the repository must not contain.
## Test bot

`LT_TESTBOT=<command file>` turns on a bot that plays the player, for test agents. It is off by default,
and only the Tron build has it. The bot reads command lines from the file, runs them one after the other,
and writes one result line for each command. It drives the player with the game commands (forward, jump,
fire, activate, the choice keys) and the view angles, so the normal movement, weapon and activation code
runs, and the triggers and the scripts of the level act as in real play. It never teleports the player,
except with `setpos`.

- **Command file:** the game renames the file before it reads it, as `LT_DEBUG_INPUTFILE`. Append lines to
  it at any time. A line `@<id> <command>` gives the id of the result line; without it the bot numbers
  the commands `b1`, `b2`... A line that starts with `#` is a comment. `abort` acts at once: it stops the
  running command and empties the queue.
- **Results:** `<file>.log` gets `LTBOT <id> start <command>`, then `LTBOT <id> ok <text>` or
  `LTBOT <id> fail <reason>`, and `info` lines (for example the path of a walk). The game log gets the
  same lines. A failure empties the queue: the next commands expect its result. A dead player fails each
  command except `load`, `quickload`, `state`, `log` and `wait`.
- **Status:** `<file>.status.json` is written 4 times a second: time, game state, screen, world, position,
  view, health, energy, weapons, the target of the reticle, the open decision window or archive bin, the
  characters with a talk icon, the open walk-in triggers, the running command and the last result. `nav` counts
  the walks on an AI path (`aiPaths`), the grid fallbacks (`fallbacks`), the failed walks (`pathFails`) and the deaths
  since the start. The log has a line for each: `fallback to the grid`, `path failure`, `death`. Outside a fight, each loss of health has a log line with the last damager on the server and the damage type (`<n> health lost, last damager <name>`).
- **Timeouts:** each command has a timeout in game seconds (60 by default, more for `goto`, `fight`, `load`
  and `ride-route`). `timeout <s>` at the end of a command sets it.

### Driver

`TRON/tools/test/testbot.mjs` starts a silent game (`ALSOFT_DRIVERS=null`, `LT_NO_RAISE=1`), sends a script of
commands and waits for the result of each one. It stops at the first failure and stops the game at the end. The command file appears whole, by a rename, after the bot took the last one: a line appended while the bot reads the file would be lost.

```sh
node TRON/tools/test/testbot.mjs --rundir /tmp/run --world m01-01 --out /tmp/out script.txt
```

`--attach <command file>` drives a game that runs already, `--timescale <n>` speeds the game up, and
`--docker arm64|amd64` runs the Linux build in its Docker image (`TRON/linux/tron-bot.sh`; the logs go
to `<build dir>/bot-<script name>`). To start from a save, start a world and use `load`. On Linux with
lavapipe (about 15 fps), use TimeScale 1: at 2, a lift ride can drop the player. The script also takes the driver lines `wait-for log <regex>`,
`use-dumps [radius] [items]` (uses each core dump in the radius, default 600, the nearest first: a core dump gives back health and energy that decay with time; with `items`, only the core dumps that hold items, as the permission set that a dead AI drops), `refill [radius] [energy [<n>]] [health [<n>]]` (while the energy or the health is under `n`, default the maximum, uses the patch routines and the core dumps that give it, the nearest first, default radius 1200; the transcript gives each use with the health and the energy before and after; without a target it refills the energy), `grab <regex>` (the groups on the last result become `$1` to `$9`; after a failed command `grab` fails, and a
line with an empty `$n` is skipped), `grab-all <regex>` (as `grab`, but it fails also if a line failed since the last `grab` or `grab-all`: the check at the end of a stage of `?` lines that a load retries), `!$<n> <line>` (runs the line only if `$n` is empty: a retry after a failed `ride-route`), `expect <regex>`, `shot <name>` (with
`LT_GL_DUMP`) and `?<command>` (a failure does not stop the script). The transcript is `<out>/run.txt`.

### Commands

Objects are level object names (`DS1.End`, `Byte`), or `<x> <y> <z>`.

| Command | What it does |
|---|---|
| `goto <object> [radius] [straight\|grid] [walk]` | Walks there on the AI path of the game: the server plans on the AI volume graph as `CAIPathMgr` does (path weights, door locks, JumpUp, JumpOver and Ladder volumes, entry points a character width from the corners), with the player limits of `climb` and `gap`. A start or a goal off the volumes goes to the nearest volume, and the first or the last leg walks off the volumes. Each walk of the path is tested with a dry run of the player mover: an object with the flags and the dims of the player object moves with MoveObject and falls after each step, so the engine does the stair steps and the player blockers. A ledge up to `climb` or a gap up to `gap` adds jump points, a corner on the line adds a point to the side, and a damage volume that is on blocks the walk. A character and a world model (a door, a gate, a platform that the level moves) do not block the dry run: the real walk tests them, and a walk without progress excludes the link. The server also marks a walk through an unlocked door as a door leg. A blocked walk excludes its volume link, and the server plans again (6 plans at most). Only then, or where the level has no AI volume, the bot searches a path on the world grid, and the log says `fallback to the grid: <reason>`. On the grid, rays find the floors, the walls, the ledges to jump up and the gaps to jump over (see `climb`). It avoids the damage volumes: pus, fire, endless falls, and the volume brushes that the server says damage (a power stream). Before a damage volume that is on, it waits 8 s for it to turn off, then plans around it. It lands only on a firm floor, stops before a short jump to a small block and steers in the air. Before a high ledge it backs up and takes a run-up. It never walks off a ledge into a pit (a crack narrower than the player box is not a pit): on the AI path it excludes the link, else it plans the leg again on the grid or fails. Without progress, it does the same, then jumps, presses activate (a door) and steps aside. A teleport at the goal is an arrival. A floor point is reached on the ground, within 48 units of height; an object only from less than 200 above its centre. `straight` walks in a line; `grid` uses only the grid. |
| `enter <trigger>` | Walks into a trigger box and waits until it fires (it also sees a fire since the last action). While the trigger is locked, it waits. If it does not fire, the bot jumps, then walks out and back in. If the way is closed (a door, a moving platform), it plans again every 2 s until the timeout. |
| `face <object>`, `look <pitch>`, `turn <degrees>` | Turns the view to an object, sets the pitch (degrees, up is positive), or turns. |
| `move forward\|back\|left\|right <s>`, `press <command>[+<command>...] [s]` | Holds a movement, or game commands by name (`jump`, `crouch`, `activate`, `fire`, `defend`, `run`...) or by id. The `run` key inverts the "Always run" option of the profile (on by default): with it, `press forward+jump 1` is a running jump and `press forward+run+jump 1` a walking one. `press` reports the highest rise of the feet and the length of a jump. `press jump` sets `climb` to the measured rise, and a jump with `forward` sets the gap length to the measured length less 20. |
| `speed walk\|run\|crouch` | `walk` (the default) holds the run key as the first scripts did: with the "Always run" option on, the player walks. `run` makes the player run whatever the option. The m01-02 jumps need `run`. `crouch` walks with the crouch key held (not on a jump point): the retail footstep volume of a crouch is the lowest. |
| `climb <units> [gap <units>]` | The highest ledge that the path search climbs with a jump (default 70), and the longest gap that it jumps (default 64). A plain jump rises 82, 106 with YAmp alpha, 144 with YAmp beta; a running jump with YAmp beta covers about 200 to 270. Use `climb 140 gap 160` after the YAmp beta of m01-02. |
| `use [object] [hold <s>]` | If the player lacks the permission sets of a world model (a switch), `use` fails at once with the sets of each. Walks into reach, aims until the reticle targets the object (or a visible part of it, as the Active model of a switch), and presses activate. It follows a moving object. It aims at the centre and up and down (at least 24 units), then turns up to 24 degrees to each side (the model of a bin can be far from its centre). On the target but out of reach, it walks closer. If the aim fails, it tries again from the two faces of the thin side, then from the two other faces (a binary bit shows only one open side of its socket). An object that takes energy (a binary bit) must take the activation itself: a part of its socket does not count. A download presses activate again if no bin window opens in 3 s. It holds the key during an energy transfer (bits), for `hold` seconds, and at a patch routine until the health or the energy stops rising for 0.5 s (the patch is empty or the player is full). If the health or the energy changed, the result gives both before and after. Without an object, it activates the target of the reticle. If the object opens an item window (a core dump), the bot takes each item, then closes the window; it stops at 10 s or when the player loses health. |
| `talk [character]` | Like `use`. If the reticle targets the character already (behind a counter), it talks from there. Without a name, it waits for a character with a talk icon and talks to it. |
| `answer <n>`, `answer yes\|no` | Picks choice `n` of the open decision window, or answers the yes/no message box (for example "Retry light cycles?"). The status shows `"messageBox":true` while one is open. |
| `download <bin> <slot or item>` | Opens the archive bin, downloads the slot (number or item name) and closes the window. If the window of this bin is open already, it downloads from it; the window of another object (a core dump) it closes first. A slot that the command chose before a guard fight counts as downloaded. |
| `install <subroutine>`, `optimize <subroutine>`, `escape` | Opens the subroutines screen and installs a subroutine of the library in free system memory (the right click of the screen), then compiles and closes. `optimize` drops a subroutine on the optimizer of a screen that an `Optimizer` opened (`use Optimizer01` first). `escape` closes the open screen; it presses Escape again while a help window of the screen eats it. |
| `rate <rating> <points> [<rating> <points>...]` | Spends build points on the upgrade screen (F1, the ratings of the subroutines screen): `health`, `energy`, `accuracy`, `stealth`, `efficiency`. It clicks the right arrow of each rating, as a player does, then compiles and closes. It fails if the points run out first. For a level started with `+runworld`, `cmd msg player IDEALLOADOUT` gives the retail loadout of the level, with its build points (216 in m02-02 are 7 points). |
| `weapon <name>`, `fire [at <object>] [s]`, `hold-fire [s]`, `release`, `recall`, `throw-disc at <object>` | Weapons. `weapon` without a name reports the weapon in the hand, its ammo and the selection of an open weapon chooser. `hold-fire` without a time holds the fire key until `release`. `recall` calls the disc back. |
| `fight [radius] [nochase] [norezzer] [chasewithin <r>] [minhealth <percent>] [areakeep <units>] [lead flight] [nocone] [classic]` | Fights on the retail AI data of the server (5 times a second): the hostile AIs, whether their `CAITarget` is the player and sees it from the weapon, the weapon, ammo, range status, velocity and state of their brain, their projectiles, the core dumps and patch routines with the health and energy that they give now, the security rezzers, and the cover nodes that no AI sees (and, while the player has no disc, no Finder in range). The log shows the retail data once for each AI type (`retail AI ...`, as `aidata`), the weapons of the player and each rezzer. **Weapon classes:** each AI weapon has a class from its retail data: disc (the held block stops it), area (its ammo damages an area: the block does not stop it), hitscan (no projectile), melee, other projectile. The Finder sentries are hitscan threats too (`F` lines). The goals come in this order. **Low health:** below `minhealth` plus 1.5 times the largest hit seen (40 % at least), it goes to the nearest core dump or health patch routine within 900 that still gives 5 health or more, aims at it until the reticle targets it and uses it, or hides at a cover node within 500 for 5 s. It also takes that cover when an enemy can shoot the player for 4 s while the bot has no target (no line of fire back, for example a Launcher over a ledge; log: `no line of fire back`), or a Finder hits the player for 1.5 s and the client ray to it is blocked (a Finder sees through glass; log: `no line to the Finder`). Without the disc, a Finder hit sends the player to cover at once, also while an IC is the target (log: `a Finder hits and the player has no disc`): no other weapon destroys a Finder. With a weapon that needs energy (the PRod) and no energy over the reserve, it goes to a core dump or an energy patch routine that still gives 5 energy or more. At a patch routine it holds activate until the patch stops giving. The log gives each use with the health and the energy before and after (`used <item>: health a -> b, energy c -> d`). **Rezzers:** a security rezzer brings ICs until the player disables it (`SecRezzer`): the fight goes to a rezzer within 1200 that is idle and whose permission sets the player has, and uses it; while a rezzer spawns and the bot sees it, the rezzer is the target of the disc. **Attack:** the target is the enemy with the highest threat (it can shoot the player, the class of its weapon: hitscan 2, area 1.5, projectile 1.2, disc 1, melee 0.7, times 1 plus the health that it took from the player in this fight divided by 30 (the server gives the last damager), it is wounded, it is near). A Finder within the fight radius that sees the player comes first: the disc can destroy it, and the aim leads a moving Finder with its velocity from the last two reports. With another weapon in the hand, the fight changes to the free weapon with the most damage (the disc) first. The target must have a clear line of fire: the aim takes the first part of the hit box (chest, head, hips, legs) that no wall and no other character hides, and leads a moving target with its server velocity for the flight of the projectile and the release delay of the throw (measured, about 0.25 s; `lead flight`: the flight only). The weapon is the disc; against an enemy that can shoot the player, and while no IC disc can hit the player (the disc in the hand blocks), the energy weapon with the most damage for each point of energy, while the energy stays over the reserve (`reserve`); a weapon that a change does not select in 2 s is not tried again. **Block:** the held block stops all the disc damage that comes from the front half (`CTronPlayerObj::GetDefensePercentage`), not the balls of the Z-Lots. Between throws the view faces the middle of the ICs that throw discs at the player, and the bot backs away if they spread wider than 160 degrees. A press holds the fire key, without the block, until the disc leaves the hand (1 s at most): the pre-fire animation starts only after the block or the last post-fire animation ends, and throws only if the key is still down at its end. It throws while the discs of those ICs fly (an IC waits for its disc), and waits at most 2.5 s (1.25 s against more than two ICs). **IC block:** an IC blocks a disc from any side, but only with a disc in its clip (`CAIGoalDeflect`), and a blocking AI takes no disc damage. The server gives the clip and the block of each AI. The bot throws at an IC only if the IC cannot block when the disc arrives: no disc in the clip, and the disc of the IC on the server does not come back first (the release delay and the flight of the throw). It waits at most 5 s, and the target choice prefers an IC that cannot block. An IC that keeps its block on without a disc in the clip, out of the deflect state, for 6 s, is not part of the fight (log: `keeps its block without a disc in the clip`). **Recall:** after an impact of its disc, or after a miss, the bot presses defend (the retail recall): a disc that an IC blocks stays away up to 3.5 s, and without the disc in the hand the player cannot block. The block between throws is held only while a disc shooter can hit the player. A walk to a core dump or to cover stops while an IC throw is locked at the player: the bot faces the IC and blocks (a disc at 3000 comes faster than one answer of the server). **Line of fire:** before each disc throw, the server tests the line from the eye (the fire position of the player) and from one step of 80 to each side with the rules of the projectile (`fireline`: a point against the world, the solid or ray-hit objects and the character boxes, through the invisible surfaces; a hostile character is clear). If it is not clear, the throw waits at most 2 s and the strafe goes to a clear side. **Fire cones:** a locked AI throw goes along its torso if the player is more than 30 degrees off it: the bot runs out of a 40 degree cone, and for an area weapon also out of a lane of the area radius plus 72 along the torso line (`nocone`: no run). It blocks a disc that comes in less than 0.45 s and faces it, and steps aside from other projectiles long enough to leave their area. Against a weapon without a disc the view stays 25 degrees off the target between shots (an AI shuffles aside when the player faces it within 18 degrees, `CAIBrain::CharacterIsAimingAtMe`). **Distance:** the disc keeps 320 to 420 from the target; from an AI whose ammo damages an area, the distance at which the projectile flies long enough for the player to run out of the area radius (at most `areakeep`, default 600); from a melee weapon the melee range plus 250. Out of range with no floor on the straight line, and no IC disc that can hit the player, it walks the AI path between throws. It strafes 1.6 to 2.6 s in one direction while an enemy can shoot the player (the AIs aim without a lead), backs off and strafes only within 500 of its start, never onto a teleport pad (`hazards`), and steps away from an edge within 80 (a hit pushes the player). With a short-range weapon (the PRod, range 130, 10 energy each second), it walks in and holds the fire key in reach and over the reserve. It walks on the AI path to the nearest enemy that it cannot see, unless `nochase`; a fight walk without a path waits 3 s and never walks a straight line. It ends when no enemy is left, when the world changes (a level exit during the fight; a guard fight then ends its walk too), or, with `nochase`, when nothing can shoot the player for 3 s, or fails when the health is under `minhealth` (default 25). The result counts the target changes, shots, hits (health drops of the enemies on the server), damage dealt, health lost, time, release delay, aim error at the release, waits for an IC disc, blocks, dodges, retreats and rezzers disabled, cone dodges, ball escapes, the first impact of each disc on the server (wall, enemy, other character), releases, throws held for the line, lock blocks, throws at a Finder, the holds for a ready block (the target IC could block), the recalls, and the health lost to each enemy weapon. `norezzer`: no walk to a rezzer (an idle rezzer brings no IC, and the walk can wake a patrol). `chasewithin <r>`: an enemy that cannot shoot the player and is more than `r` from the start of the fight is not part of the fight: no chase to it. `classic` uses the round 7 rules (the block against each shooter, the cone run for discs only, no line test, no Finder), for an A/B on one build. |
| `sneak on\|off` | Off by default. With `sneak on`, a walk (not a fight walk) waits while a hostile AI or a Finder would see the player on the next 320 units of its path (`seen`, 5 times a second). It does not wait while an AI sees the player already: a stop does not help then. The log has `sneak: wait at ..., the way ahead is in the view of <name>`, `sneak: go after <s> s` and `sneak: seen at ... by <name>`. A wait spot is safe only if no patrol comes into view of it: a script waits for a patrol at a far point first (`wait-for enemy`). |
| `guard on\|off [radius]` | Off by default. `guard on <radius> norezzer`: the guard fights take the `norezzer` option. With `guard on` (radius 1500), a walk (`goto`, `enter`, `use`, `talk`, `download`, and the uses of `use-dumps`) stops while a hostile AI or a Finder within the radius can shoot the player: the bot runs `fight <radius> nochase minhealth 10` (id `<id>g`), then starts the walk again. A Finder counts only while the player has the disc: no other weapon destroys it, and a stop under its fire only adds hits. The fight time does not count in the timeout of the walk; a lost fight fails the walk. The guard fight also ends after 10 s without a target (an AI at the edge of its sight), and the guard then waits 12 s. The walk logs each loss of health with the last damager on the server and the damage type (`health lost on the walk`). |
| `cinematics on\|off` | `off` by default: the bot skips each in-engine cinematic that the player can skip. While a `Camera` with `CanSkip` is on, it presses Space once a second, as the retail key path does (`CPlayerMgr::OnKeyDown`: an activation, and the server sends `SKIP` to each Camera that is on). The log has `skip cinematic <camera>`, then `cinematic end after <s> s`. A Camera without `CanSkip` plays, with `cinematic <camera> cannot be skipped`. While the player rides a light cycle, the bot never skips: if the skip stops the last Camera, the server goes on with the same activation, and it takes the player off a vehicle. `cinematics on` plays each cinematic (`cinematic <camera> plays`), for a test of the cinematic itself. Retail has no key that skips a dialogue line, so the bot waits for each line. The skip saves about 44 game seconds in m01-01 (the exit cinematic), 15 in m01-02 (the outro) and 83 at the start of m02-01 (the intro). |
| `reserve <energy>` | The energy that the fights keep for the level, for example 10 for RommieBit in m02-02: no energy weapon and no PRod fire under it. Default 0. |
| `wait <s>` | Waits in game time. |
| `wait-for msg <text>` | A level message that contains the text, for example `wait-for msg PickupDisc hidden 0`. It also sees the messages since the start of the last action, so an event that the action caused is not lost. |
| `wait-for trigger <name>` | A message from this object (for a trigger: its commands). |
| `wait-for talk`, `wait-for walkin` | A character with a talk icon; a walk-in trigger that unlocked since the last action (the newest first). |
| `wait-for still [s]` | The player does not move for `s` seconds, for example at the end of a lift. |
| `wait-for health <n>` | The health of the player is `n` or more. With `timeout 1`, a check: a script that retries a part from a save fails the try when the player is too hurt. |
| `wait-for objective <id> [done\|current\|optional]`, `wait-for object <name> gone\|exists\|dead\|alive\|hidden\|visible\|near <d>\|far <d> [from <x> <y> <z>]` | Server state. `near` and `far` measure from the player, or from the point; the log gives the object every 2 s. |
| `wait-for enemy [finder] near\|far <d> from <x> <y> <z> [within <r>] [for <s>] [since <s>] [and ...]` | A hostile AI (within 5000 of the player, and within `r` of the point) is near the point, or each one is far from it. Without a hostile AI within 5000, the clause is true. For a patrol: the AI names change from run to run. `finder` tests the Finders instead (within 5000 here). `for <s>`: the clause held for `s` seconds (a patrol stays at its point). `since <s>`: the clause was true in a reply of the last `s` seconds (a patrol left its point a short time ago). With `and`, all the clauses must be true in the same reply: for example in m02-02, the corridor IC at its west-end stop, the ring IC that leaves its south stop to the west, and Finder01 on the south-west of its ring. The log gives the AIs every 2 s. |
| `wait-for decision\|bin\|playing\|idle`, `wait-for world <name>`, `wait-for screen <name>` | Client state. |
| `newgame [easy\|normal\|hard\|insane]` | On the main menu, picks New Game and the difficulty (default `normal`) with the commands of the menu items, as a click does. It ends when the player plays in the first world, `intro`. The intro then asks to continue or skip the basic training (`answer 2` skips it, then `enter Exit_Trigger` goes to m01-01). Start the driver without `--world`. |
| `save <slot>`, `load <slot>`, `quicksave`, `quickload` | The same calls as the menus and the keys. `save` waits until the game accepts a save (not during a cutscene). `load` ends when the player is in the world again. A save of the macOS build loads in the Linux build. |
| `state [radius]` | Writes `<file>.state.json`: the status, and from the server the player (health, energy, permission sets), the objectives, and the objects near the player (name, class, position, distance, line of sight, alignment, health, trigger lock, the item count of a core dump). |
| `ride-route <file>` | Light cycles: rides the next race (or a race that waits for the rez-in of the player, as after `answer yes`) with the autopilot on a route file of `LT_LC_ROUTE`, and ends with the race. A crash fails it. |
| `ride [goal <x> <z> ...] [after <text>]` | Light cycles without a route: the autopilot rides the next race (or the race that runs) with its sensors. After a level message with the text (at once without `after`), it rides to the goal points (`LTAutopilotGoal`). It ends with the race; a crash fails it (then `answer yes` retries). |
| `drop <units>` | Debug: moves the player up by the units, in the air, without the floor snap of `setpos`. A fall test measures the landing from there. |
| `seen [why] [<x> <y> <z> ...]` | Debug: for each floor point (default: the feet), the hostile AIs that would see the player there now, with the retail sight test of each AI (`CAI::IsObjectPositionVisibleFromEye`: the SeeEnemy sense distance, the FOV of 140 degrees, 180 when alert, the see-through filters, on a 3 by 3 grid of the body), and each Finder in range with a clear line (`~`: the Finder does not face the point now; it still counts). One `;`-separated item for each point, `-` if none. `why` adds the sight data of each AI for the feet: range, facing, alert, the first object on the centre ray, target and state. In m02-02, an IC that walks past a security rezzer gets the player as its target at the first sample (0.4 s) where `seen` finds a clear ray: the rezzer blocks the sight, and the sense agrees with `seen`. Keep a command line under 4096 characters. |
| `hazards [radius]` | Debug: the damage volumes that the server knows, with their boxes and `on`/`off`, and the teleport pads (`pad`, a box around each TeleportPoint). |
| `aivolumes [<x> <y> <z>] [radius]` | Debug: the AI volumes near the point (default: the feet of the player, radius 500), with their boxes, type, path weight, doors and neighbours. |
| `aidata [radius]` | Debug: the retail data of each hostile AI near the player: template (accuracy, hit points, run speed), brain (ranged, thrown and melee ranges, vector and projectile dodge, block chance, cover times), weapon (AI weapon type, burst), ammo (damage, area radius, projectile speed), goal set and goals with their importance; then the player weapon (range, fire delay, energy, ammo, the hold block data). |
| `weapons` | Debug: the energy, `available [...]` (the weapons with their primitive and installed subroutine, which the player can pick), then every weapon of the arsenal with its data (range, fire delay, ammo, damage, area, speed, energy for each shot at efficiency 0 and 100). As retail, each inventory reset puts every player weapon in the arsenal. |
| `checkleg <x0> <y0> <z0> <x1> <y1> <z1>` | Debug: the dry run of one walk (see `goto`), with each step in the log: the result, the end point and the points that the dry run adds. |
| `scan <x0> <z0> <x1> <z1> <step> [top]`, `string <id>` | Debug: a map of floor heights in the log; the text of a string id. |
| `console <command>`, `cmd <level command>`, `asplayer <level command>`, `setpos <x> <y> <z>` | Escapes that skip the rules of play. Do not use them in a proof. |

A trigger sends its commands with the player as sender: the bot reads the trigger as the owner of the
message. The talk icons and the walk-in triggers come from level messages, so a load starts both lists
again empty.

## Startup movies

At start, the game plays the three retail logo movies in order: `Movies\DisnLogo.bik`,
`Movies\lithLogo.bik` and `Movies\nvidia.bik` (Bink 1, 640x480, about 27 s together), then
the main menu shows. One key or one left or right mouse click skips the current movie.
`+DisableMovies 1` turns them off. `+runworld` and `+skiptitle 1` do not play them.

The decoder is FFmpeg 9.1 (LGPL 2.1 or later), built with the Bink demuxer and the Bink video
and audio decoders only, and no GPL part (`docker/linux/ffmpeg-bink.sh`). The engine links the
three shared libraries. `Lithtech` finds them next to itself through its `@executable_path`
rpath. The rpath list also has `/opt/homebrew/lib`, where Homebrew can have an FFmpeg of the same
version with GPL parts, so keep the three files in `build-macos/OUT`.

- The picture goes to a Direct3D 9 render target texture, and `StretchRect` scales it to the
  screen with the aspect ratio of the movie. A blit needs no shader. A fixed-function quad needs a
  new program, and at start that program waits behind the program warm-up for about 20 s.
- The sound goes to the OpenAL context of the sound driver. The played sound sets the movie
  clock. Without sound, the clock follows the real time but stops during a game frame longer
  than 0.25 s.
- If a movie file is missing, the game logs `Video: <name> not found` and goes to the main menu,
  as retail does when a movie does not start.
- The log has one line when each movie starts, stops (skip) or ends, with the frames, the sound
  and the play time.

## Program warm-up

ANGLE on Metal builds each generated fixed-function program in about 1 ms when the Metal shader
cache has it, and in 30 to 50 ms when it does not. A new program at the first draw that needs it
makes the frame wait. The first seconds of the intro cutscene need about 80 programs.

The shim writes the key of each new program to `~/Library/Application Support/LithTech/d3dgl/programs.bin`.
At the next start, the device starts the build of all the programs of the list, with
`GL_KHR_parallel_shader_compile`, and does not wait for them. A draw waits only if its program
is still in the build. The game logs `program warm-up: <n> programs started`.

- The list grows with each program that a game session needs for the first time.
- A list with another format (header or key size) is replaced by a new list. The game logs it.
- The first start without a list builds each program at its first draw, as before.
- A program with a pixel shader is not in the list: the shader exists only after the engine creates it.
- A new key format (this version adds the pixel shader to the key) replaces the old list once.

The subset always logs, once each, the Direct3D methods, states and formats that it does not
support (lines that start with `d3dgl: unsupported`). It does not hide a missing feature.

## What the Direct3D 9 subset supports

- Device: creation on the SDL window, `Reset`, `Clear`, `Present`, viewport, scissor, all render
  states stored and read back, Direct3D default states.
- Render targets: an off-screen back buffer in Direct3D row order (flipped once in `Present`),
  render target textures, depth-stencil surfaces, `StretchRect`, `ColorFill`, read back with `LockRect`.
- Multisampling: `MultiSampleType` 2, 4 or 8 (powers of two up to the GPU limit, as DXVK; ANGLE on
  Metal has 4). Draws to the back buffer go to multisampled render buffers. Each read of the back
  buffer (`Present`, `LockRect`, `StretchRect`) resolves them first. The game turns it on with the
  console variable `AntiAliasFSOverSample` (for example `+AntiAliasFSOverSample 4`); no menu sets it.
  Render target textures keep one sample.
- Textures: 2D and cube, all mip levels, DXT1/3/5 through the S3TC extensions,
  A8R8G8B8, X8R8G8B8, R5G6B5, A1R5G5B5, X1R5G5B5, A4R4G4B4, A8, L8, A8L8 (converted on the CPU),
  and the bump formats V8U8, Q8W8V8U8 and X8L8V8U8 (signed U and V, unsigned L, as DXVK).
- Filters: point, linear, anisotropic (`EXT_texture_filter_anisotropic`, up to 16 samples, only
  with an anisotropic min or mag filter, as DXVK).
- Buffers: vertex and index buffers with a CPU copy, uploaded on `Unlock`; 16-bit and 32-bit indices.
- Draws: `DrawPrimitive`, `DrawIndexedPrimitive` (the base vertex moves the attribute offsets),
  `DrawPrimitiveUP`, `DrawIndexedPrimitiveUP`, all six primitive types.
- Fixed-function pipeline, generated as GLSL from a hashed state key:
  `XYZRHW` and transformed vertices, the Direct3D half-pixel offset, vertex blending with up to
  4 matrices, lighting (directional, point, spot, material sources), texture coordinate
  generation (camera-space normal, position, reflection vector, sphere map), texture transforms and
  projection, 8 texture stages with all texture ops except `PREMODULATE` (the bump env-map ops offset
  the coordinates of the next stage, as DXVK), `TEMP` result, mip LOD bias, alpha test, vertex and
  table fog, specular add.
- Pixel shaders 1.0 to 1.3, translated from the byte code to GLSL: `tex`, `texcoord`, `texkill`,
  the arithmetic instructions, `def`, coissue, modifiers. The vertex part stays fixed-function, and
  fog and alpha test apply after the shader. Retail Tron has one shader in use, `ps\screenglow.ps`
  (the blur of the screen glow). Another version fails `CreatePixelShader` with a log line, so the
  engine takes its fallback.
- Gamma ramp (the brightness slider): `Present` draws the back buffer through a 256-entry lookup
  texture. With the identity ramp (gamma 1.0), `Present` does a plain blit and the pass costs nothing.
  The shader always normalizes normals, so `D3DRS_NORMALIZENORMALS` has no effect.

Not supported (logged): vertex shaders, pixel shaders 1.4 and later, vertex declarations, streams
other than 0, `PREMODULATE`, user clip planes, point sprites, indexed vertex blending, wireframe,
two-sided stencil, border and mirror-once addressing, automatic mipmaps, sRGB, multisampled render
target textures, queries other than events.
The device caps report these features as missing, so the engine takes its own fallbacks.
The retail data has no vertex shader in use: the `.vsh` files of the render styles are in `Game.rez`,
but the game code never registers them, on any platform.

The caps follow DXVK, so the engine takes the same paths on the Mac as on Linux:

- `VertexTextureFilterCaps` has no anisotropic filter. The engine tests this field before it sets an
  anisotropic filter, so the option "Anisotropic" of the Performance screen filters linear on both.
- The PolyGrid water uses the cube environment map and the Fresnel alpha, as on Linux. Its bump path
  needs `ps\envbumpmap.ps`, which no retail rez has, so no platform draws it.
- The option "Environment bump mapping" writes `envbumpmapenable`, which the engine does not read.
  No retail texture has an `EnvBumpMap` command.

The retail profile turns the glow off: set `ScreenGlowEnable = 1` in `Profiles/Player.txt` of the run
dir, or use the performance menu.

`build-macos/OUT/d3dgl_pixel_test` checks the pixel shaders, the bump env-map stages, the sphere map,
anisotropy and multisampling: it draws known textures in a hidden window, reads the back buffer and
prints one PASS or FAIL line for each check.
