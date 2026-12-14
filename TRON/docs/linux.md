# Linux build of Tron 2.0 in Docker

The toolchain and the game run in the `lithtech-tron-build` image (Debian trixie, dxvk-native
`native-1.9.2b`, Mesa lavapipe software Vulkan, Xvfb, PulseAudio, x11vnc and noVNC).
The image builds for `linux/amd64` and `linux/arm64` from the same `Dockerfile`.

The image also has FFmpeg 9.1 with the Bink decoders only, in `/opt/ffmpeg-bink`, for the startup
movies (see [Startup movies](#startup-movies)). An image made before this layer has no FFmpeg:
build the image again, then run CMake again. Without FFmpeg, the build works and the game logs
one line and goes to the menu.

On an Apple Silicon Mac, use the arm64 image and build: the game then runs natively, without Rosetta.

The retail game data stays outside the repository and the images. The scripts mount it read-only
from `~/games/tron2` (set `TRON_GAME_DIR` to change it).

## Architectures

| `TRON_ARCH` | Image                       | Build dir          |
|-------------|-----------------------------|--------------------|
| `arm64`     | `lithtech-tron-build:arm64` | `build-tron-arm64` |
| `amd64`     | `lithtech-tron-build`       | `build-tron`       |

The scripts `tron-play.sh`, `tron-session.sh`, `tron-run.sh` and `tron-rundir.sh` use the CPU of the
machine when `TRON_ARCH` is not set: arm64 on an Apple Silicon Mac. `TRON_IMAGE` overrides the image.

## Play natively on an Apple Silicon Mac

Run these commands from the repository root.

1. Build the arm64 image:

   ```sh
   docker build --platform linux/arm64 -t lithtech-tron-build:arm64 docker/linux
   ```

2. Build the engine and Tron:

   ```sh
   docker run --rm --platform linux/arm64 -e LT_GIT_COMMIT="$(TRON/tools/build/git-commit.sh)" -v "$PWD":/src -w /src \
     lithtech-tron-build:arm64 bash -c '
     cmake -S . -B build-tron-arm64 -DBUILD_TRON=ON -G Ninja -DCMAKE_BUILD_TYPE=Release &&
     ninja -C build-tron-arm64'
   ```

   `LT_GIT_COMMIT` gives the commit of the build: git in the container cannot read the `.git` of a
   worktree. The game logs the commit and writes it next to each save (`TRON/docs/save-versions.md`).

3. Link the build and the retail data into a run dir (`build-tron-arm64/rundir`):

   ```sh
   docker run --rm --platform linux/arm64 -v "$PWD":/src -v "$HOME/games/tron2":/game:ro \
     lithtech-tron-build:arm64 /src/TRON/linux/tron-rundir.sh
   ```

4. Play in the browser:

   ```sh
   TRON/linux/tron-play.sh start
   ```

   The script opens the picture at <http://localhost:6080/vnc.html> and the sound at
   <http://localhost:6080/sound.html>. The sound is about 1-2 s behind the picture.
   Stop the game with `TRON/linux/tron-play.sh stop`.

To start a level directly, add game arguments with `TRON_ARGS`:

```sh
TRON_ARGS="+runworld worlds/retailsingleplayer/m01-01" TRON/linux/tron-play.sh start
```

## Speed up the game for play tests

`TimeScale` runs the whole game 2 or 4 times faster: server, client, animations, FX, player movement,
HUD timers and sounds (higher pitch). It is off by default. Give it on the command line or with
`LT_TIMESCALE`, which `tron-play.sh` and `tron-session.sh` pass to the game:

```sh
TRON_ARGS="+TimeScale 4 +runworld worlds/retailsingleplayer/m01-01" TRON/linux/tron-play.sh start
LT_TIMESCALE=2 TRON/linux/tron-session.sh start
```

The details are in `docs/macos.md`. With lavapipe, the frame takes about 60 ms: the game limits the
player step to 0.1 s and the server to 0.2 s of real time per frame, so at x4 the player and the world
run slower than x4 when the machine is slow. `LT_DEBUG_FPS` shows the real factor of the client and the
server (`client_x`, `server_x`).

## Window and fullscreen

The game uses the retail console variable `Windowed` (1 = window, the default; 0 = fullscreen) and
`BorderlessFullscreen` (1 = fullscreen at the desktop resolution, the default; 0 = change of the
display mode). Details are in `docs/macos.md`.

```sh
TRON_ARGS="+windowed 0" TRON/linux/tron-play.sh start
TRON_ARGS="+windowed 0 +BorderlessFullscreen 0" TRON/linux/tron-play.sh start
```

- Alt+Enter switches between the window and fullscreen at run time. The game saves the choice in
  `display.cfg`, with the resolution of the display menu.
- dxvk-native 1.9.2 does not scale the picture to a larger window. In borderless fullscreen, a
  resolution smaller than the screen shows in the middle with black bars, at its own size, and the
  game logs it. Pick the screen resolution in the display menu, or use `BorderlessFullscreen 0`.
  The mouse positions follow the centered picture.
- dxvk lists only the display modes. The renderer adds the common window sizes up to the largest
  display mode, so a screen with few modes (Xvfb) still accepts the 1024x768 default.
- The Xvfb screen of `tron-play.sh` and `tron-session.sh` is 1024x768 with one mode, so a display
  mode change cannot happen there.

## Startup movies

At start, the game plays the retail logo movies `DisnLogo`, `lithLogo` and `nvidia` (about 27 s),
then shows the main menu. A key or a left or right mouse click skips one movie.
`+DisableMovies 1` turns them off; `+runworld` and `+skiptitle 1` do not play them.
`tron-rundir.sh` links the retail `Movies` folder into the run dir. Run it again on an older run dir.
The game finds `Movies\DisnLogo.bik` without case, so the retail lower case names work.

- Decoder: FFmpeg 9.1, LGPL 2.1 or later, built by `ffmpeg-bink.sh` from the release tarball
  (SHA-256 checked) with `--disable-everything`, the Bink demuxer, the `bink`, `binkaudio_rdft` and
  `binkaudio_dct` decoders, shared libraries only, no `--enable-gpl` or `--enable-nonfree`.
  The licence text is in `/opt/ffmpeg-bink/share/ffmpeg/COPYING.LGPLv2.1`.
- `Lithtech` links `libavformat.so.63`, `libavcodec.so.63` and `libavutil.so.61` with the runpath
  `/opt/ffmpeg-bink/lib`. The Debian FFmpeg of the image (`libavcodec.so.61`) is another library.
- On amd64 the build uses `--disable-x86asm` (no `nasm` in the image). Bink at 640x480 does not need it.
- The picture goes through dxvk (`StretchRect` of a render target texture), the sound through
  OpenAL. The log has a `Video:` line when each movie starts, stops or ends.

## The amd64 build

The amd64 build stays available, for example under Rosetta on a Mac or on an x86 Linux machine:

```sh
docker build --platform linux/amd64 -t lithtech-tron-build docker/linux
TRON_ARCH=amd64 TRON/linux/tron-play.sh start
```

## Debug traces

These environment variables go to the game in `tron-play.sh` and `tron-session.sh`:

- `LT_DEBUG_FPS=<seconds>` prints the frame rate and the slowest frame of each period to the log:
  `LTFPS fps=17.1 frames=86 avg_ms=58.5 worst_ms=85`.
- `LT_DEBUG_ERRORS`, `LT_DEBUG_CRASH`, `LT_DEBUG_INPUT` and the other `LT_DEBUG_*` variables:
  see `tron-session.sh`.
- `LT_DEBUG_CMDFILE=<file>` (`tron-session.sh` only) runs each line of `<file>` as a level command,
  then deletes the file. The path is relative to the run dir. Example:
  `echo 'msg TrainingSpawner SPAWN' > build-tron-arm64/rundir/cmd.txt` with `LT_DEBUG_CMDFILE=cmd.txt`.
  `msg player (TELEPORT x,y,z)` moves the player.
- `LT_DEBUG_INPUTFILE=<file>` (`tron-session.sh` only) reads input events and console lines from `<file>`, then deletes
  the file. The path is relative to the run dir. Example: `echo 'console LTAutopilotLeg "gate5"' > build-tron-arm64/rundir/in.txt`
  with `LT_DEBUG_INPUTFILE=in.txt`. The line format is in `runtime/client/src/clientmgr.cpp`.
- `LT_DEBUG_DAMAGE=1` (`tron-session.sh` only) logs each damage to a destructible object:
  `LTDMG Player <- zA type=42 dmg=23.7 ...`, then the final damage and the hit points.
- `LT_DEBUG_AI=<names>` (`tron-session.sh` only) turns on AI traces by name, separated by commas,
  for example `AIShowGoals,AIShowStates,AIShowAnimation`. The names are the `AITRACE` console variables.
- `LT_DEBUG_CLIENTFX=1` (`tron-session.sh` only) logs the start and the end of each ClientFX instance.
- `LT_LC_AUTOPILOT=1` steers the player light cycle for tests, `LT_DEBUG_LC_HALFLENGTH=<units>` replaces the AI half length.
- `LT_DEBUG_UTILITY=1` (`tron-session.sh` only) logs the utility subroutines: the installed state on the client and
  the server, the footstep scale of Fuzzy_signature, the Profiler text and the Triangulate zoom levels.
- In the `LT_DEBUG_CMDFILE` file, the line `dumpobjects <x> <y> <z> <radius>` logs the class, name, position,
  half dims and flags of each server object near the point (`LTDUMP` lines), active and inactive.
  The line `playerstate` logs the permission sets of the player and the objective ids (`LTSTATE` line).
- In the same file, `face <x> <y> <z>` turns the player camera to a point and `faceobj <name>` to a named object.
  `asplayer <command>` runs a level command with the player as sender, for example
  `asplayer msg DBit01.BinaryBit ACTIVATE` starts an energy transfer with no key held. These lines work on the Mac
  too (set `LT_DEBUG_CMDFILE` in the environment of `Lithtech`), where a test must not take the focus.

On arm64, `tron-session.sh bt` reads the core file with gdb. On amd64 under Rosetta, gdb cannot
read the core, and `rosetta-core-frames.mjs` reads it instead.

Where gdb cannot attach, `tron-run.sh` preloads a crash tracer if `CRASHTRACE` gives its path. On a fatal
signal it prints the stack of the faulting thread; `CRASHTRACE_MODULES=1` also prints the load address of
each module, for addr2line. Build it in the container:
`gcc -shared -fPIC -o build-tron-arm64/crashtrace.so TRON/linux/crashtrace.c`.

## dxvk-native patches

The `Dockerfile` applies every `dxvk-native-*.patch` to dxvk-native:

- `dxvk-native-aarch64.patch`: portable code instead of the x86 SSE intrinsics and the x86 `asm`.
  The x86 code stays the same.
- `dxvk-native-descriptor-pool-limit.patch` and `dxvk-native-lavapipe-vertex-buffer-leak.patch`:
  stop the memory leaks with lavapipe.
