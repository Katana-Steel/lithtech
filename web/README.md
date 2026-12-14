# Browser build of the engine

The engine and the Tron 2.0 game code build with Emscripten. In Chrome, Firefox and Safari, the
engine runs in a module Worker:
- it draws with WebGL 2 on a transferred `OffscreenCanvas`;
- it reads the player's own retail files from OPFS;
- it plays sound with Web Audio on the page;
- it takes keyboard and mouse input through a SharedArrayBuffer.

The main menu, a new game (`intro`) and `m01-01` run. The page needs `crossOriginIsolated`.

The toolchain runs in Docker. The host scripts drive the browsers installed on a Mac, with the
Playwright that `PLAYWRIGHT_DIR` points to.

## Build

```sh
web/build.sh            # configure on the first run, then build
web/build.sh clean      # empty the build tree first
```

- **Image and volumes:** `emscripten/emsdk:7.0.1-arm64`.
  - The build tree is in the Docker volume `web-engine-build` (`/build`), or in `WEB_BUILD_VOLUME`.
  - The Emscripten cache is in `web-engine-emcache`, the dependencies in `web-engine-deps`.
- **Dependencies:** `web/scripts/container-build.sh` builds them once:
  - mpg123 1.33.7 for wasm (`web/spikes/mp3-decode/fetch.sh`);
  - FFmpeg 9.1 with the Bink decoders only, as one side module (`docker/linux/ffmpeg-bink.sh --wasm`, see the movies below);
  - the Direct3D 9 headers of dxvk-native `native-1.9.2b` (headers only, sha256 checked).
- **Options** (environment variables of `web/build.sh`):

  | Variable | Default | Effect |
  |---|---|---|
  | `WEB_OPT` | `O3` | Optimisation level of the release build (`Os` is about 5% smaller and slower) |
  | `WEB_DEBUG` | `OFF` | `-sASSERTIONS=2 -sSTACK_OVERFLOW_CHECK=2` |
  | `WEB_NULL_RENDER` | `OFF` | Null renderer instead of WebGL 2 (Node boots); use its own `WEB_BUILD_VOLUME` |
  | `WEB_WASM_EXCEPTIONS` | `ON` | `-fwasm-exceptions` in all modules |
  | `WEB_SAFE_HEAP` | `OFF` | `-sSAFE_HEAP=2`: stops on null and out-of-bounds accesses |
  | `WEB_LINE_TABLES` | `OFF` | DWARF line tables for `emsymbolizer` |

- **Native check:** `web/scripts/linux-check.sh` builds the Linux version (DXVK) in the
  `lithtech-tron-build` image, in the volume `web-engine-linux-build`.

Outputs in `/build` (release `-O3`):

| File | Role | Size | gzip -9 | brotli 11 |
|---|---|---|---|---|
| `OUT/Lithtech.wasm` | engine, `MAIN_MODULE=2`, with CRes, `LIB_D3DRender` and the GL ES shim | 3.01 MB | 992 KB | 744 KB |
| `OUT/Lithtech.mjs` | ES module, factory `createLithtech()` | 357 KB | 78 KB | 66 KB |
| `OUT/libffmpeg-bink.so` | side module: FFmpeg, Bink demuxer and decoders (LGPL 2.1 or later) | 1.15 MB | – | 345 KB |
| `TRON/ClientShellDLL/libCShell.so` | side module | 3.16 MB | 919 KB | 673 KB |
| `TRON/ObjectDLL/libObject.lto` | side module | 4.39 MB | 1.22 MB | 870 KB |
| `TRON/ClientFxDLL/libClientFx.fxd` | side module | 255 KB | 70 KB | 54 KB |

## Startup movies

The three logos (`Movies/*.bik`) play before the main menu, as in retail Tron.
- The page copies `Movies/*.bik` (6 MB) into OPFS with the archives. Without them, the game goes to the menu and the log says so.
- `OUT/libffmpeg-bink.so` decodes them. It is a separate side module that the engine loads from its own folder, so it can be replaced: the engine wasm holds no FFmpeg code. Ship `OUT/libffmpeg-bink.COPYING.LGPLv2.1` beside it, and point to the FFmpeg source: the tarball URL and checksum in `docker/linux/ffmpeg-bink.sh`.
- Sound: `web_al.cpp` streams the queued buffers to the page, which plays them one after the other. Before a user gesture the page audio does not run, so the movies play silent.
- On WebGL, the GL shim's `StretchRect` draws instead of `glBlitFramebuffer`: Chrome on ANGLE Metal lost a blit into the back buffer at the next `Present`. `env=LT_GL_BLIT=1` uses the blit again.
- The harness starts every scenario with `+DisableMovies 1`, except `movies`.

## Run

```sh
web/run/boot-browser.sh 75 [scenario]   # headless Chromium, engine in a module Worker
# Node has no WebGL: build the null renderer in its own volume, then boot it.
WEB_NULL_RENDER=ON WEB_BUILD_VOLUME=web-engine-build-null web/build.sh
WEB_BUILD_VOLUME=web-engine-build-null web/run/boot-node.sh 75
```

- The retail install is `~/games/tron2` (set `TRON_GAME_DIR` to change it). It is mounted
  read-only. The page server listens on 127.0.0.1 inside the container; no port is published.
- `boot-browser.mjs` runs a scenario from `web/run/scenarios.mjs`. A step waits for a log line, presses keys, clicks a point of the canvas or the overlay, or takes a screenshot.
- The log and the screenshots go to `web/run/out/<scenario>/`.
- Retail Tron starts a single player level only after a key on the post-load screen. The harness presses Space 1 s after each `screen: ScreenPostload` line; a scenario with `holdPostload: true` presses no key.

| Scenario | What it shows |
|---|---|
| `boot` | main menu, frame loop for 60 s |
| `menu-keys` | the keyboard opens `ScreenSingle` and Escape goes back |
| `menu-sound` | music and menu sounds reach the page output (RMS on the master bus) |
| `menu-gl` | the menu on WebGL 2 with `LT_DEBUG_GL=1`; the cursor follows the mouse |
| `reload` | click, new game, leave, new game again (Object module reset) |
| `m0101` | `+runworld worlds/retailsingleplayer/m01-01`, then play input under pointer lock |
| `persist-1`, `persist-2` | OPFS copy and player data across two browser sessions |

- The persistence scenarios need a persistent browser profile and a fixed origin:
  `WEB_PROFILE_VOLUME=web-engine-profile BROWSER_PROFILE=/profile/chromium PAGE_PORT=38777`.
- Without a persistent profile, Chromium gives the context too little quota. The OPFS copy then fails with `QuotaExceededError` and the Worker reads the picked files with `FileReaderSync`, as logged.
- Page query parameters:
  - `arg=<engine argument>` (repeat it);
  - `env=NAME=value` for engine environment variables, for example `env=LT_DEBUG_GL=1`;
  - `audiotrace` to log each long sound, the lead of each streamed buffer, and each second the
    output level per channel and the live Web Audio nodes (`sample` or `stream`, loop, gain, age);
  - `audiocapture=<s>`: the first seconds of the output as a WAV file. The harness writes it as
    `audio-capture.wav` beside the shots;
  - `mouse=adjusted`: pointer lock with the OS acceleration (the default asks for raw motion);
  - test hooks: `autostart` (start from the OPFS copy without a click), `logpost` (post the log to the
    test server).
- `LT_DEBUG_GL_HITCH=<ms>` logs each slower frame with its GL work, including the user-pointer draws.
- Each user-pointer draw writes its own vertex buffer from a pool, and a pool is used again 4 frames later.
  `LT_GL_NO_UP_POOL=1` puts back one `glBufferData` per draw, to compare. (A single ring buffer with
  `glBufferSubData` halved the frame rate on SwiftShader: ANGLE waits when a draw updates a buffer that the
  render pass still reads.)
- `LT_DEBUG_GL_DRAWCOST=<frames>` waits for the GPU (a 1×1 `glReadPixels`) before and after each draw, clear
  and Present, and logs the GPU time per kind of draw every `<frames>` frames. The frame becomes many times
  slower: use it to compare kinds of draws, not to measure the frame rate.
- `LT_DEBUG_GL=1` calls `glGetError` after each GL call. In WebGL each call waits for the GPU process,
  so do not measure frame rates with it (it costs about 18 ms per frame in `m01-01`).

Tests that need a person (Safari, a real mouse, headphones, a weak GPU, the native build) are in
[`MANUAL-TESTS.md`](MANUAL-TESTS.md). `web/run/serve-host.sh [port]` serves the build on 127.0.0.1 for them.

### On the Mac GPU (host browsers)

```sh
export PLAYWRIGHT_DIR=<folder above node_modules/playwright>/   # Playwright 1.63.0; keep the last slash
web/run/boot-host.sh 60 m0101-perf                    # installed Chrome, headed, in the background
HOST_BROWSER=firefox web/run/boot-host.sh 60 menu-gl  # installed Firefox over WebDriver BiDi
node web/run/safari-host.mjs /tmp/web-engine-host-build ~/games/tron2 75 /tmp/safari.log
node web/run/probe-host.mjs Safari 2600               # what a browser offers, no gesture needed
```

- `boot-host.sh` copies the build out of the volume to `/tmp/web-engine-host-build` and serves it on
  127.0.0.1.
  - Chrome starts with `open -g` and its own profile (`/tmp/web-engine-chrome-profile`), so it does not take the focus. It starts with `--mute-audio` unless `HOST_AUDIO=1`.
  - Firefox takes the focus unless `HEADLESS=1`. Headless Firefox on a Mac still uses the GPU.
  - WebDriver BiDi has no folder upload, so for Firefox the harness picks the files one by one.
- `safari-host.mjs` fills Safari's OPFS from the 11 needed retail files (`web/run/dev/seed.html`), because
  no script can use Safari's folder picker. At the end it sends the game tab to the cleanup page,
  which removes the copy and the player data.
- A window without focus gets no pointer lock. Scenarios that play need the screen
  (`screen-session`, `escape-windowed`) or headless Chromium in Docker (`reload-save`, `reload-mouse`).

| Scenario | What it shows |
|---|---|
| `m0101-perf` | `m01-01` frame rate without the GL error trace |
| `profile-m0101` | Chrome only: a 10 s CPU profile of the engine Worker (`worker.cpuprofile`) |
| `start-ui`, `start-resume`, `choose-click` | the start screen: copy and progress, Play from the copy, `persist()` from the folder button |
| `evict-check` | a removed archive: the page sees it, and the next pick copies back only that file |
| `screen-session` | needs the screen: pointer lock and mouse look, Cmd+W prompt, fullscreen Escape with and without Keyboard Lock |
| `escape-windowed` | needs the screen: Escape in windowed play opens the game menu |
| `reload-save` | Docker: three sessions, a quick save loaded in session 2 |
| `reload-mouse` | Docker: three new games, each left with the mouse |
| `close-save-1`, `close-save-2` | Docker, one profile volume: quick save and close the tab as soon as the page wrote it, then F9 on the next visit |
| `intro-gpu` | New game from the main menu: the `intro` scene and its frame rate |
| `menu-shot`, `gamma-menu`, `gamma-m0101`, `gamma-perf` | the gamma pass: the same menu at gamma 1.0 and 1.6, its pixels (`LT_DEBUG_GAMMA=1`) and its cost |
| `m0102-perf` | `m01-02` frame rate |
| `play-session` | `m01-01`: F1 subroutines screen, F5 quick save, F9 quick load with the "Yes" click |
| `keys-layout` | the Configure screen with the key names of the layout (French AZERTY keydowns where the browser has no layout map) |
| `profile-name`, `host-name` | text input: a new profile name; the host session name with an `é`; Join and Join LAN open with no server directory |
| `persist-ops` | quick save, quick load, quick save, then `lithtechPersistCheck()`: IndexedDB must match the Worker |
| `persist-profile` | new browser profile, after `persist-ops`: profile rename (moves the save folder) and delete (removes it), each followed by the check |
| `brightness` | the brightness slider of the Display screen turns the gamma pass on and off |
| `m0201-play`, `m0202-play`, `m0501-play` | play steps in `m02-01` (on foot), `m02-02` and the Seeker level `m05-01` |
| `lc0101-play` | the first light cycle race: `lithtechConsole` sends `STARTLIGHTCYCLE`, then the camera keys by position (`M`, `Ù` on AZERTY), a turn, a crash |
| `hrtf-toggle` | the Headphones (HRTF) checkbox in `m01-01`: the live panners change, the sound goes on |
| `load-time` | the time to the main menu, for `NET_THROTTLE`, `SERVE_NO_BR=1` and `PAGE_QUERY=syncmodules` |
| `boot-syncmodules` | the side modules compiled on the engine thread (`?syncmodules`), to measure the streaming compile |

**A software GPU** (Chrome's SwiftShader), to find what limits a weak GPU:

```sh
CHROMIUM_ARGS='--use-angle=swiftshader --enable-unsafe-swiftshader --force-device-scale-factor=1' \
  HOST_WINDOW=800,600 BROWSER_PROFILE=/tmp/web-engine-chrome-sw web/run/boot-host.sh 150 m0101-cpu
# Two Chromes at the same time, one per setting (profiles /tmp/web-engine-chrome-ab-{a,b}):
CHROMIUM_ARGS=... web/run/ab-host.sh 150 m0101-cpu '' 'env=LT_GL_NO_UP_POOL=1'
```

- The log names the renderer: `d3dgl: GPU ... SwiftShader Device ...`.
- SwiftShader runs in the GPU process, so the Worker time stays low and does not show the cost.
  The `*-cpu` scenarios log the CPU time per frame of each Chrome process (`cpu: ... GPU <ms>`); the `*-trace`
  scenarios log a 5 s Chrome trace (busy time per thread) and write `browser.trace.json`.
- The frame rate and the CPU time per frame change with the load of the Mac. Compare two settings with
  `ab-host.sh`, which runs both at the same time, and run it again with the arms swapped.
- `HOST_WINDOW=<w>,<h>` sets the Chrome window size (default 1100,900).

| Scenario | What it shows |
|---|---|
| `menu-cpu`, `m0101-cpu`, `m0102-cpu` | CPU time per frame of each Chrome process over three 10 s windows |
| `menu-trace`, `m0101-trace`, `m0102-trace` | a 5 s Chrome trace: busy time per thread, slowest GPU process events |

`NET_THROTTLE=<kbit/s>,<latency ms>` sets Chrome's DevTools network throttling (it covers the Worker's fetches too), and
`SERVE_NO_BR=1` makes the server ignore the brotli copies. The `load-time` scenario stops at the main menu.

`PAGE_QUERY` adds parameters to the scenario's query, for example
`PAGE_QUERY='env=LT_DEBUG_GL=1' web/run/boot-host.sh 60 m0102-perf`.

Test hooks, each logged: `self.lithtechPersistCheck()` (compares the Worker's `/persist` with IndexedDB),
`self.lithtechConsole('<command>')` (the engine runs a console command before its next frame), `?syncmodules`,
`?env=LT_CONSOLE_STDERR=1` (engine console lines in the log). `FIREFOX_PREFS='{"name":value}'` passes more
Firefox prefs, for example `dom.storageManager.prompt.testing` and `.allow` to answer the storage prompt.
The build writes a brotli copy (`.br`) of each page file; `serve.mjs` sends it when the browser accepts `br`.

## How it works

**Page and Worker** (`web/run/browser/`):
- **Start:** `page.mjs` transfers the canvas to `engine-worker.mjs` and starts the Worker. It starts from the folder pick, or from the "Start with the files copied on an earlier visit" button.
- **Input** (`input.mjs`, `web/engine/web_input.cpp`):
  - A ring carries keys (SDL scancodes from `KeyboardEvent.code`, so by physical position, as the engine binds them), text, buttons with their position, and "release all".
  - It also carries the character of each key position on the player's layout. The engine puts it in SDL's keymap, so the Configure screen shows the layout's key names (`Z`, `Q`, `M`, `Ù` on French AZERTY). Chrome gives the whole layout with `navigator.keyboard.getLayoutMap()`; other browsers learn a key at its first unshifted press. The digit row stays digits. Mouse motion and the wheel are summed in accumulators.
  - The engine drains it once per frame into SDL's event queue (`SDL_SendKeyboardKey`, `SDL_PushEvent`).
  - The engine asks for pointer lock when `CursorCenter` is 1 (play) and frees it in menus. A "Click to resume" overlay shows while the lock is wanted and missing.
  - The page prevents the browser keys while the game has focus. Ctrl+W can only be asked about (`beforeunload`).
- **Sound** (`audio.mjs`, `web/engine/web_al.cpp`):
  - The 21 OpenAL functions that the engine uses are implemented in the Worker. Each frame, their commands go to the page in one message.
  - The page plays them with Web Audio. It reports ended sounds through a SharedArrayBuffer.
  - Without the page bridge (Node), there is no sound device.
- **Files** (`files.mjs`):
  - **Archives:** copied once into OPFS (`tron2/`, with a `manifest.json` written last), then opened with one sync access handle each, behind WORKERFS. A 64 MB block cache sits in front.
  - **Player data:** `Profiles`, `Save`, `LithTech.reg.json`, `autoexec.cfg` and `display.cfg` live on IDBFS (`/persist`). The Worker loads them once at start and never writes IndexedDB. The Worker sends each change (a closed write, `mkdir`, `unlink`, `rmdir`, `rename` with its whole tree) to the page. The page writes it at once, because a level load blocks the Worker for seconds. A failed page write is logged as `persist: ERROR`.
  - **Registry:** in the browser build it is written after each change, because the static destructors never run.

**Engine:**
- **Render path:** the D3D9 code path (`USE_DXVK`), compiled against the dxvk-native headers. `LIB_D3DRender` runs on the GL ES 3 shim of `runtime/render_a/src/sys/gles` (the macOS renderer). Its platform seam has a WebGL 2 version, `d3d9_gles_platform_web.cpp`.
  - The Worker maps `#canvas` to the `OffscreenCanvas` with `specialHTMLTargets`.
  - The browser shows a frame when the Worker returns from `emscripten_set_main_loop`.
- **Modules:**
  - CShell, Object and ClientFx are side modules, linked with `-Wl,-Bsymbolic`. Each library appears once on a side module's link line, because Emscripten links them with `--whole-archive`.
  - The engine is a `MAIN_MODULE=2`. Its export list (`/build/web/main-exports.json`, from `web/scripts/side-imports.mjs`) holds what the side modules import, plus `__stack_pointer`. Without it, `wasm-metadce` drops that export in a release link.
- **Module reset** (`web/engine/web_reload.*`, `linux/ltlibraryloader.cpp`): `dlclose` does nothing in Emscripten, so at the last close of a side module the loader does what a native `dlclose`/`dlopen` does:
  1. it runs the module's static destructors (`__cxa_atexit` entries recorded per `__dso_handle`);
  2. it restores the module's data segments and zeroes its bss;
  3. at the next open, it applies the data relocations and runs the constructors again.

  The Object module goes through this after each game session.
- **CRes** is compiled into the engine. CShell finds `LoadString` with `dlsym(dlopen(NULL))`.
- **Main loop:** `RunFrame()` runs once per animation frame with `emscripten_set_main_loop`. The input is drained before the frame and the sound commands are sent after it.
- **Not built for the web:** WONAPI and ServerDir (a stub factory returns NULL and logs once), and the tests.

## Known limits

- **Frame rate** (Apple M5 Pro, 120 Hz display, 1024×768): the menu and `m01-01` run at 120 fps in
  Chrome 158 (Worker work 0.45 ms and 2.1 ms per frame) and Firefox 158 (3.1 ms in `m01-01`).
  Safari 27.2 runs `m01-01` at 60 fps (work 2.7 ms) in a background window.
  SwiftShader in Docker gives 2–30 fps. SwiftShader in Chrome on this Mac, 1024×768, with the load of other
  work on the Mac: menu 33–52 fps, `m01-01` 12–20 fps, `m01-02` about 24 fps. The limit there is the
  rasterisation of the game's own draws (536 draws per frame in `m01-01`, half of the cost in texture sampling).
- **Safari:** no Keyboard Lock, so Escape always ends fullscreen and pointer lock. The page then sends
  Escape to the game, which opens its menu. Sound, input and the player data were not tested in Safari.
- **Sound:** no Doppler effect. The panner uses `equalpower`, or `HRTF` when the player ticks "Headphones (HRTF)" (kept in `localStorage`; `?panner=hrtf` or `?panner=equalpower` overrides it). Retail on Windows used DirectSound's full HRTF on each 3D buffer. Beyond `AL_MAX_DISTANCE`, the page places the panner at the max distance in the same direction, so the gain stays as with OpenAL's default `AL_INVERSE_DISTANCE_CLAMPED`. `AL_PITCH` (the game time scale) sets `playbackRate`.
- **Gamma:** `Present` draws through a 256×1 lookup texture when the ramp is not the identity (shared with
  the macOS build). The player profile saves the gamma, so a test that sets `+GammaR` changes later runs of the
  same browser profile. `LT_DEBUG_GAMMA=1` logs one pixel before and after the pass.
