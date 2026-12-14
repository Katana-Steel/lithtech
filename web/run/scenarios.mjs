// Scenarios for boot-browser.mjs. Each step can: mark (remember the log position), waitFor a log line
// (since: 'mark' looks only after the mark), wait, press keys, type text, move or click at a point of
// the canvas (0..1), click the overlay, eval in the page, and take a screenshot (shot).

const bootChecks = (text, lastFrame) => ({
  rezMounted: text.includes('run dir ready'),
  gameInitialized: /Game initialized in/.test(text),
  mainMenu: text.includes('screen: ScreenMain'),
  frameLoop60s: !!lastFrame && Number(lastFrame[3]) >= 60,
});

// +runworld, then play steps. The console goes to the log. Shots every few seconds show the level.
const playLevel = (world, steps, folder = 'retailsingleplayer') => ({
  query: `?arg=%2Brunworld&arg=worlds/${folder}/${world}&env=LT_CONSOLE_STDERR=1`,
  steps: [
    { waitFor: /input: the engine wants the pointer/, timeout: 180000 },
    { wait: 5000, shot: `${world}-1-start` },
    ...steps,
  ],
  checks: (text) => ({
    noCrash: !/RuntimeError|page crashed|The game could not start/.test(text),
    noOpenALError: !/OpenAL error/.test(text),
  }),
});

// The GL shim logs these lines when a GLSL ES program or a pixel shader fails.
const shaderChecks = (text) => ({
  noShaderCompileError: !/shader compile failed|program link failed/.test(text),
  noUnsupportedPixelShader: !/unsupported pixel shader|no pixel shader with the hash/.test(text),
  noGLError: !/GL error 0x/.test(text),
});

export const SCENARIOS = {
  boot: {
    runFull: true,
    steps: [{ waitFor: /screen: ScreenMain/ }],
    checks: (text, lastFrame) => ({ ...bootChecks(text, lastFrame), ...shaderChecks(text) }),
  },

  // The three startup movies (FFmpeg side module, sound through Web Audio), then the main menu.
  movies: {
    movies: true,
    query: '?env=LT_CONSOLE_STDERR=1',
    runFull: true,
    steps: [
      { waitFor: /Video: start .*DisnLogo/i, timeout: 180000 },
      { wait: 2000, shot: 'movie-1-disney' },
      { waitFor: /Video: start .*lithLogo/i, timeout: 20000 },
      { wait: 9000, shot: 'movie-2-lithtech' },
      { waitFor: /Video: start .*nvidia/i, timeout: 30000 },
      { wait: 2500, shot: 'movie-3-nvidia' },
      { waitFor: /screen: ScreenMain/, timeout: 20000 },
      { wait: 3000, shot: 'movie-4-menu' },
    ],
    checks: (text) => {
      const ends = [...text.matchAll(/Video: end \S+ \(last frame\) after ([\d.]+) s/g)].map((m) => Number(m[1]));
      return {
        moduleLoaded: !/libffmpeg-bink\.so.*(failed|not found)|no movie player/i.test(text),
        threeStarts: (text.match(/Video: start /g) ?? []).length === 3,
        soundOn: (text.match(/Video: start .*sound OpenAL/g) ?? []).length === 3,
        lengths: ends.length === 3 && Math.abs(ends[0] - 4.0) < 1 && Math.abs(ends[1] - 18.1) < 1 && Math.abs(ends[2] - 5.0) < 1,
        soundReachedOutput: /audio: .*output rms max 0\.0*[1-9]/.test(text),
        ...shaderChecks(text),
      };
    },
  },

  // The movies without a user gesture: start from the OPFS copy of an earlier run (autostart), with
  // Chrome's default autoplay policy. The page audio does not run, so the movies play silent, on time.
  'movies-nogesture': {
    movies: true,
    noPick: true,
    noAutoplay: true,
    query: '?autostart&env=LT_CONSOLE_STDERR=1',
    runFull: true,
    steps: [
      { waitFor: /Video: start .*DisnLogo/i, timeout: 60000 },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
    ],
    checks: (text) => {
      const ends = [...text.matchAll(/Video: end \S+ \(last frame\) after ([\d.]+) s/g)].map((m) => Number(m[1]));
      return {
        noContextLogged: /web al: the page audio does not run yet/.test(text),
        threeSilentStarts: (text.match(/Video: start .*sound off \(no OpenAL context\)/g) ?? []).length === 3,
        lengths: ends.length === 3 && Math.abs(ends[0] - 4.0) < 1 && Math.abs(ends[1] - 18.1) < 1 && Math.abs(ends[2] - 5.0) < 1,
        ...shaderChecks(text),
      };
    },
  },

  // The movies on a second visit, as a player starts them: Chrome's default autoplay policy, the OPFS
  // copy of an earlier run, and a real click on Play (the user gesture that starts the page audio).
  'movies-click': {
    movies: true,
    noPick: true,
    noAutoplay: true,
    query: '?audiotrace&env=LT_CONSOLE_STDERR=1',
    runFull: true,
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { clickSelector: '#resume' },
      { waitFor: /Video: start .*DisnLogo/i, timeout: 60000 },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
    ],
    checks: (text) => {
      const ends = [...text.matchAll(/Video: end \S+ \(last frame\) after [\d.]+ s, \d+ frames, (\d+) of them not drawn, [\d.]+ s of sound, (\d+) sound underruns/g)];
      return {
        soundOn: (text.match(/Video: start .*sound OpenAL/g) ?? []).length === 3,
        threeEnds: ends.length === 3,
        allFramesDrawn: ends.every((m) => m[1] === '0'),
        noUnderrun: ends.every((m) => m[2] === '0'),
        noStreamGap: !/audio trace: stream .*\(gap\)/.test(text),
      };
    },
  },

  // Sound in the main menu: music and the menu sounds must reach the output.
  'menu-sound': {
    query: '?audiotrace',
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/ },
      { waitFor: /audio: .*output rms max 0\.0*[1-9]/, timeout: 30000 },
      { mark: true, press: ['ArrowDown', 'ArrowDown', 'ArrowUp'] },
      { waitFor: /audio: /, since: 'mark', timeout: 15000 },
    ],
    checks: (text) => ({
      noSoundStop: !/sound: the 3D listener did not open|no sound buffer, the sound manager is not initialized/.test(text),
    }),
  },

  // The level loops (ambient drones, Byte) must stop when the player leaves m01-01 for the main menu.
  // audiotrace logs the live Web Audio nodes each second (audio.mjs); the last line is in the menu.
  'sound-leave': {
    query: '?audiotrace&arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 12000, clickOverlay: true, optional: true },
      { waitFor: /audio level: .* \d+ live: .*loop/, timeout: 10000 },
      { wait: 2000, mark: true, press: 'Escape' },
      { wait: 4000, move: [0.5875, 0.34] },
      { wait: 1000, click: [0.5875, 0.34], hold: 400 },
      { wait: 3000, move: [0.459, 0.538] },
      { wait: 1000, click: [0.459, 0.538], hold: 400 },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 30000 },
      { wait: 15000, shot: 'sl-menu' },
    ],
    checks: (text) => {
      const menu = text.slice(text.lastIndexOf('screen: ScreenMain'));
      const levels = [...menu.matchAll(/audio level: .*/g)].map((m) => m[0]);
      return {
        levelLoopsBefore: /audio level: .*loop/.test(text.slice(0, text.lastIndexOf('screen: ScreenMain'))),
        menuLevelLines: levels.length >= 10,
        noLoopInMenu: levels.slice(-5).every((l) => !/ loop /.test(l)),
      };
    },
  },

  // Persistence, run 1: pick the folder (copy into OPFS), quit from the main menu so that the engine
  // writes its config and registry, then let IDBFS sync.
  'persist-1': {
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 180000 },
      { wait: 2000 },
      { press: ['ArrowUp', 'Enter'], gap: 400 },
      { wait: 1000, press: ['Enter'] },
      { waitFor: /engine exited/, timeout: 15000 },
      { wait: 3000 },
    ],
    checks: (text) => ({
      opfsCopy: /opfs: copy done|opfs: the copy matches/.test(text),
      handles: /opfs: \d+ sync access handles open/.test(text),
      written: /persist: page wrote \/persist\/LithTech\.reg\.json/.test(text),
    }),
  },

  // Persistence, run 2, same browser profile: start without a pick, from OPFS and IDBFS.
  'persist-2': {
    noPick: true,
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { eval: () => document.getElementById('resume').click() },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 12000 },
    ],
    checks: (text) => ({
      fromOpfs: /opfs: \d+ sync access handles open/.test(text) && !/FileReaderSync/.test(text),
      persisted: /persist: loaded .*LithTech\.reg\.json/.test(text),
      notSeededAgain: !/run dir: seeded/.test(text),
    }),
  },

  // Object reload: new game, back to the menu, new game again. The first screen change is a mouse click.
  reload: {
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, mark: true, click: [0.40, 0.337] },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { wait: 2000, shot: 'reload-0-single' },
      { mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
      { wait: 40000, shot: 'reload-1-game' },
      { clickOverlay: true, optional: true },
      { wait: 3000, shot: 'reload-1b-locked' },
      { mark: true, press: 'Escape' },
      { wait: 4000, shot: 'reload-1c-escape' },
      { click: [0.5875, 0.34] },
      { wait: 3000, shot: 'reload-1d-leave' },
      { click: [0.459, 0.538] },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 20000 },
      { wait: 2000, shot: 'reload-2-menu' },
      { mark: true, click: [0.40, 0.337] },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { wait: 1000, mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
      { wait: 40000, shot: 'reload-3-game' },
    ],
  },

  // A level loaded from the command line, with GL errors traced.
  m0101: {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&env=LT_DEBUG_GL=1',
    runFull: true,
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 20000, shot: 'm0101-1' },
      { clickOverlay: true, optional: true },
      { eval: () => self.lithtechInput.move(300, 0) },
      { down: 'KeyW' },
      { wait: 4000 },
      { up: 'KeyW', shot: 'm0101-2-moved' },
    ],
    checks: (text) => ({ noGLError: !/d3dgl: GL error/.test(text) }),
  },

  // The gamma ramp: m01-01 with a gamma of 1.6, GL errors traced. Compare the shot with m0101-1.
  'gamma-m0101': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&arg=%2BGammaR&arg=1.6&arg=%2BGammaG&arg=1.6&arg=%2BGammaB&arg=1.6&env=LT_DEBUG_GL=1',
    runFull: true,
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 20000, shot: 'gamma-m0101-1' },
    ],
    checks: (text) => ({
      gammaPass: /draws through the gamma lookup texture/.test(text) && !/gamma pass is not available/.test(text),
      noGLError: !/d3dgl: GL error/.test(text),
    }),
  },
  // The same main menu shot with the identity ramp and with a gamma of 1.6. The profile saves the gamma,
  // so both set it.
  'menu-shot': {
    query: '?arg=%2BGammaR&arg=1&arg=%2BGammaG&arg=1&arg=%2BGammaB&arg=1',
    steps: [{ waitFor: /screen: ScreenMain/, timeout: 60000 }, { wait: 6000, shot: 'menu-shot' }],
  },
  'gamma-menu': {
    query: '?arg=%2BGammaR&arg=1.6&arg=%2BGammaG&arg=1.6&arg=%2BGammaB&arg=1.6&env=LT_DEBUG_GL=1&env=LT_DEBUG_GAMMA=1',
    steps: [{ waitFor: /screen: ScreenMain/, timeout: 60000 }, { wait: 6000, shot: 'gamma-menu' }],
    checks: (text) => ({ gammaPass: /draws through the gamma lookup texture/.test(text), noGLError: !/d3dgl: GL error/.test(text) }),
  },
  // The cost of the gamma pass, without the GL error trace. Compare with m0101-perf.
  'gamma-perf': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&arg=%2BGammaR&arg=1.6&arg=%2BGammaG&arg=1.6&arg=%2BGammaB&arg=1.6',
    runFull: true,
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 120000 }],
    checks: (text) => ({ gammaPass: /draws through the gamma lookup texture/.test(text) }),
  },

  // New game from the main menu: the intro scene, on the host GPU. The frame lines give its frame rate.
  'intro-gpu': {
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 2000, mark: true, click: [0.40, 0.337], hold: 200 },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { wait: 1000, mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
      { wait: 15000, shot: 'intro-gpu' },
    ],
  },

  // The Headphones (HRTF) checkbox: the live panners change at once, the sound keeps playing, and the
  // choice stays in localStorage. It ends unchecked, so later runs of the profile start with equalpower.
  'hrtf-toggle': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { waitFor: /audio: 3D panning model equalpower \(the page setting\)/, timeout: 1000 },
      { wait: 12000, mark: true, clickSelector: '#hrtf' },
      { waitFor: /audio: 3D panning model HRTF \(the player changed the setting\), [1-9]\d* live panners changed/, since: 'mark', timeout: 3000 },
      { mark: true, eval: "localStorage.getItem('lithtech.hrtf')" },
      // The next 10 s audio report comes after the switch: the HRTF panners give sound.
      { waitFor: /audio: \d+ batches.*output rms max 0\.0*[1-9]/, since: 'mark', timeout: 15000 },
      { wait: 1000, mark: true, clickSelector: '#hrtf' },
      { waitFor: /audio: 3D panning model equalpower \(the player changed the setting\)/, since: 'mark', timeout: 3000 },
    ],
    checks: (text) => ({ noAudioError: !/audio: unknown panning model|OpenAL error/.test(text) }),
  },

  // Load time to the main menu. Use with NET_THROTTLE, SERVE_NO_BR=1 and PAGE_QUERY=syncmodules.
  'load-time': {
    steps: [{ waitFor: /screen: ScreenMain/, timeout: 300000 }],
  },

  // The side modules compiled on the engine thread (test hook), to measure what the streaming compile saves.
  'boot-syncmodules': {
    query: '?syncmodules',
    steps: [{ waitFor: /screen: ScreenMain/ }],
  },

  // Main menu on the WebGL 2 renderer, with GL errors traced.
  'menu-gl': {
    query: '?env=LT_DEBUG_GL=1',
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 6000, shot: 'menu-gl-1-main' },
      { move: [0.5, 0.5] },
      { wait: 1000, shot: 'menu-gl-2-cursor' },
    ],
    checks: (text) => ({ noGLError: !/d3dgl: GL error/.test(text) }),
  },

  // The start screen: the first visit (or a copy that matches), the copy, the loading steps, the game.
  'start-ui': {
    before: [{ wait: 1500, pageShot: 'start-0-setup' }],
    steps: [
      { waitFor: /page: phase (copy|open)/, timeout: 20000 },
      { wait: 1500, pageShot: 'start-1-copy' },
      { waitFor: /page: phase world/, timeout: 180000 },
      { wait: 200, pageShot: 'start-2-world' },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, pageShot: 'start-3-menu' },
    ],
  },

  // A second visit: the Play button starts from the OPFS copy, with no folder pick.
  'start-resume': {
    noPick: true,
    before: [{ wait: 1500, pageShot: 'resume-0-setup' }],
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { clickSelector: '#resume' },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, pageShot: 'resume-1-menu' },
    ],
    checks: (text) => ({ fromOpfs: /opfs: \d+ sync access handles open/.test(text) }),
  },

  // Eviction: the browser removed one archive of the copy. The page must see it and ask for the folder.
  'evict-check': {
    noPick: true,
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { eval: async () => (await (await navigator.storage.getDirectory()).getDirectoryHandle('tron2')).removeEntry('Sound.rez') },
      { mark: true, reload: true },
      { waitFor: /the OPFS copy is incomplete/, since: 'mark', timeout: 10000 },
      { wait: 500, pageShot: 'evict-1-damaged' },
      { mark: true, pick: true },
      { waitFor: /opfs: 1 files of the copy are missing or cut, copying them again: Sound\.rez/, since: 'mark', timeout: 10000 },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 120000 },
    ],
    checks: (text) => ({ copiedAgain: /opfs: copy done/.test(text) }),
  },

  // Host only (boot-host.sh), and it needs the screen for about a minute: real OS input in m01-01.
  // - pointer lock with mouse deltas from web/run/mac/mouse-delta (built to /tmp/web-engine-mouse-delta);
  // - Cmd+W must show the beforeunload prompt;
  // - fullscreen: a control without Keyboard Lock (Escape must leave), then the page button
  //   (Escape must stay with the game).
  'screen-session': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&mouse=adjusted',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 8000, front: true },
      { wait: 1000, mark: true, clickOverlay: true },
      { waitFor: /input: pointer locked/, since: 'mark', timeout: 5000 },
      { eval: () => { self.motion = { x: 0, y: 0, n: 0 }; addEventListener('pointermove', (e) => { self.motion.x += e.movementX; self.motion.y += e.movementY; self.motion.n++; }); } },
      { wait: 1000, shot: 'screen-1-before-look' },
      { exec: ['/tmp/web-engine-mouse-delta', '8', '0', '60'] },
      { wait: 1000, shot: 'screen-2-after-look', eval: () => self.motion },
      { eval: () => document.exitPointerLock() },
      { wait: 500, eval: () => { const b = document.createElement('button'); b.id = 'fs-control'; b.textContent = 'control'; b.onclick = () => document.getElementById('stage').requestFullscreen().catch((e) => console.log(`control: fullscreen refused (${e.name}: ${e.message})`)); document.getElementById('toolbar').append(b); } },
      { clickSelector: '#fs-control' },
      { wait: 1500, eval: () => ({ control: 'fullscreen without lock', fullscreen: !!document.fullscreenElement }) },
      { exec: ['osascript', '-e', 'tell application "System Events" to key code 53'] },
      { wait: 1500, eval: () => ({ control: 'after Escape', fullscreen: !!document.fullscreenElement }) },
      { mark: true, exec: ['osascript', '-e', 'tell application "System Events" to keystroke "w" using command down'] },
      { wait: 1500, optional: true, waitFor: /harness: dialog beforeunload shown/, since: 'mark', timeout: 3000 },
      { eval: () => ({ stillOpen: true, locked: !!document.pointerLockElement }) },
      { clickSelector: '#fullscreen' },
      { wait: 1500, eval: () => ({ test: 'fullscreen with Keyboard Lock', fullscreen: !!document.fullscreenElement }) },
      { mark: true, exec: ['osascript', '-e', 'tell application "System Events" to key code 53'] },
      { wait: 1500, eval: () => ({ test: 'after Escape', fullscreen: !!document.fullscreenElement }), shot: 'screen-3-escape-in-fullscreen' },
      { eval: () => document.exitFullscreen().then(() => 'left fullscreen') },
      { wait: 1500, exec: ['osascript', '-e', 'tell application "iTerm2" to activate'] },
    ],
    checks: (text) => ({
      locked: /input: pointer locked/.test(text),
      beforeunload: /harness: dialog beforeunload shown/.test(text),
      controlLeft: /"control":"after Escape","fullscreen":false/.test(text),
      lockKept: /"test":"after Escape","fullscreen":true/.test(text),
    }),
  },

  // Frame rate in m01-01 without the GL error trace. LT_DEBUG_GL calls glGetError after each GL call,
  // and in WebGL each call waits for the GPU process: it costs about 18 ms per frame in m01-01.
  'm0101-perf': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    runFull: true,
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 120000 }],
    checks: (text) => shaderChecks(text),
  },

  // CPU time per frame of each Chrome process (BROWSER_CDP only), over three 10 s windows after 15 s.
  'menu-cpu': {
    steps: [{ waitFor: /screen: ScreenMain/ }, { wait: 15000, cpu: 3 }],
  },
  'm0101-cpu': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 180000 }, { wait: 15000, cpu: 3 }],
  },
  'm0102-cpu': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-02',
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 180000 }, { wait: 15000, cpu: 3 }],
  },

  // A 5 s Chrome trace (BROWSER_CDP only) in the menu, m01-01 and m01-02: busy time of each browser
  // thread and the slowest GPU process events. For a software renderer, see web/README.md.
  'menu-trace': {
    runFull: true,
    steps: [{ waitFor: /screen: ScreenMain/ }, { wait: 20000, trace: 5000 }],
  },
  'm0101-trace': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    runFull: true,
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 180000 }, { wait: 20000, trace: 5000 }],
  },
  'm0102-trace': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-02',
    runFull: true,
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 180000 }, { wait: 20000, trace: 5000 }],
  },

  'm0102-perf': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-02',
    runFull: true,
    steps: [{ waitFor: /input: the engine wants the pointer/, timeout: 180000 }, { wait: 15000, shot: 'm0102' }],
    checks: (text) => shaderChecks(text),
  },

  // m02-01, the light cycle race start: the rez-in holds the cycle 4 s. Shots during and after it.
  // The screen glow draws with the ps.1.1 blur shader translated to GLSL ES 3.00.
  'm0201-perf': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m02-01',
    runFull: true,
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 180000 },
      { wait: 1000, shot: 'm0201-1-rezin' },
      { wait: 4000, shot: 'm0201-2-after-rezin' },
      { wait: 15000, shot: 'm0201-3-race' },
    ],
    checks: (text) => shaderChecks(text),
  },

  // The profile turns the glow off at load, so the console turns it on in the level.
  'm0201-glow': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m02-01',
    runFull: true,
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 180000 },
      { eval: "lithtechConsole('ScreenGlowEnable 1'); document.getElementById('overlay').hidden = true" },
      ...Array.from({ length: 25 }, (_, i) => ({ wait: 1000, shot: `glow-${String(i + 1).padStart(2, '0')}` })),
    ],
    checks: (text) => ({ ...shaderChecks(text), glowOn: !/cannot load the glow pixel shader/.test(text) }),
  },

  // m01-01: F1 opens the subroutines screen (default binding of the Subroutines action), Escape goes back,
  // then a quick save (F5) and a quick load (F9) in the level.
  'play-session': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&env=LT_CONSOLE_STDERR=1',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 10000, clickOverlay: true, optional: true },
      { wait: 1000, mark: true, press: 'F1' },
      { waitFor: /screen: ScreenSubroutines/, since: 'mark', timeout: 10000 },
      { wait: 3000, shot: 'play-1-subroutines' },
      { mark: true, press: 'Escape' },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 10000 },
      { wait: 3000, mark: true, press: 'F5' },
      { waitFor: /persist: page wrote \/persist\/Save\/Player\/SinglePlayer\/Quick\.sav/, since: 'mark', timeout: 20000 },
      { wait: 3000, shot: 'play-2-saved', mark: true, press: 'F9' },
      { waitFor: /input: the engine frees the pointer/, since: 'mark', timeout: 10000 },
      { wait: 1500, shot: 'play-3-confirm', move: [0.459, 0.538] },
      { wait: 1000, click: [0.459, 0.538], hold: 400 },
      { waitFor: /screen: ScreenPreload|LoadSaveFile/, since: 'mark', timeout: 20000 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 120000 },
      { wait: 8000, shot: 'play-4-loaded' },
    ],
    checks: (text) => ({
      quickLoad: !/FinishStartGameFromQuickSave: .* failed|LoadSaveFile: /.test(text),
      noGLError: !/d3dgl: GL error/.test(text),
    }),
  },

  // Host Chrome only: a CPU profile of the engine Worker in m01-01 after the level settles.
  'profile-m0101': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 30000, profile: 10000 },
    ],
  },

  // Three game sessions in one page, with an Object module reset between them:
  // 1. m01-01 from the command line, quick save (F5), leave;
  // 2. load the quick save with F9 from the main menu, leave;
  // 3. new game (intro).
  // ClientFx stays loaded: the client frees it only at exit (CClientFXDB::Term), as on Windows.
  'reload-save': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 12000, clickOverlay: true, optional: true },
      { wait: 2000, mark: true, press: 'F5' },
      { waitFor: /persist: page wrote \/persist\/Save\/.*Quick\.sav/, since: 'mark', timeout: 20000 },
      { wait: 2000, shot: 'rs-1-saved' },
      { mark: true, press: 'Escape' },
      { wait: 4000, move: [0.5875, 0.34] },
      { wait: 1000, click: [0.5875, 0.34], hold: 400 },
      { wait: 3000, move: [0.459, 0.538] },
      { wait: 1000, click: [0.459, 0.538], hold: 400 },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 30000 },
      { waitFor: /web reload: .*libObject.lto: \d+ static destructors run/, since: 'mark', timeout: 10000 },

      { wait: 3000, mark: true, press: 'F9' },
      { waitFor: /web reload: libObject.lto: relocations applied/, since: 'mark', timeout: 60000 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 120000 },
      { wait: 15000, shot: 'rs-3-loaded' },
      { clickOverlay: true, optional: true },
      { wait: 2000, mark: true, press: 'Escape' },
      { wait: 4000, move: [0.5875, 0.34] },
      { wait: 1000, click: [0.5875, 0.34], hold: 400 },
      { wait: 3000, shot: 'rs-3b-after-leave', move: [0.459, 0.538] },
      { wait: 1000, click: [0.459, 0.538], hold: 400 },
      { wait: 3000, shot: 'rs-3c-after-yes' },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 30000 },
      { waitFor: /web reload: .*libObject.lto: \d+ static destructors run/, since: 'mark', timeout: 10000 },

      { wait: 2000, mark: true, click: [0.40, 0.337], hold: 400 },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { wait: 1000, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { wait: 1500, shot: 'rs-4a-difficulty', press: 'Enter' },
      { waitFor: /web reload: libObject.lto: relocations applied/, since: 'mark', timeout: 60000 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 120000 },
      { wait: 30000, shot: 'rs-4-session3' },
    ],
    checks: (text) => ({
      objectResets: (text.match(/static constructors run again/g) ?? []).length >= 2,
      clientFxNeverClosed: !/web reload: .*ClientFx/.test(text),
    }),
  },

  // Save sync on a tab close, run 1: quick save in m01-01, then close the tab as soon as the page has
  // written the save to IndexedDB. The page is the only writer of the player data. Run 2 (same profile)
  // loads that save with F9.
  'close-save-1': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 180000 },
      { wait: 12000, clickOverlay: true, optional: true },
      { wait: 2000, mark: true, press: 'F5' },
      { waitFor: /persist: page wrote \/persist\/Save\//, since: 'mark', timeout: 20000, closePage: true },
    ],
  },
  'close-save-2': {
    query: '?env=LT_CONSOLE_STDERR=1',
    noPick: true,
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { eval: () => document.getElementById('resume').click() },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, mark: true, press: 'F9' },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 120000 },
      { wait: 10000, shot: 'close-save-2-loaded' },
    ],
    checks: (text) => ({ quickLoad: !/FinishStartGameFromQuickSave: .* failed|LoadSaveFile: /.test(text) }),
  },

  // Three new games, each left with the mouse, to tell a reload problem from a quick-load problem.
  'reload-mouse': {
    query: '?env=LT_DEBUG_GUI=1',
    steps: [1, 2].flatMap((n) => [
      { waitFor: /screen: ScreenMain/, timeout: 60000, since: 'mark' },
      { wait: 3000, mark: true, click: [0.40, 0.337], hold: 400 },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
      { wait: 20000, clickOverlay: true, optional: true },
      { wait: 2000, mark: true, press: 'Escape' },
      { wait: 4000, move: [0.5875, 0.34] },
      { wait: 1000, click: [0.5875, 0.34], hold: 400 },
      { wait: 3000, move: [0.459, 0.538] },
      { wait: 1000, click: [0.459, 0.538], hold: 400 },
      { wait: 3000, shot: `rm-${n}-after-yes` },
    ]).concat([
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 30000 },
      { wait: 3000, mark: true, click: [0.40, 0.337], hold: 400 },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
    ]),
    checks: (text) => ({ resets: (text.match(/static destructors run/g) ?? []).length >= 2 }),
  },

  // Host only, needs the screen for about 25 s: a real Escape in windowed play, under pointer lock.
  // The browser takes that Escape to leave pointer lock; the engine must still open its system menu.
  'escape-windowed': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&mouse=adjusted',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 6000, front: true },
      { wait: 1000, mark: true, clickOverlay: true },
      { waitFor: /input: pointer locked/, since: 'mark', timeout: 5000 },
      { wait: 2000, mark: true, exec: ['osascript', '-e', 'tell application "System Events" to key code 53'] },
      { wait: 3000, shot: 'esc-1-after-escape', eval: () => ({ locked: !!document.pointerLockElement, overlay: !document.getElementById('overlay').hidden }) },
      { waitFor: /input: the engine frees the pointer/, since: 'mark', timeout: 3000 },
      { exec: ['osascript', '-e', 'tell application "iTerm2" to activate'] },
    ],
  },

  // Key names of the layout on the Configure screen. Chrome gives the layout map of the OS. In a browser
  // without one, the page sends French AZERTY keydowns (code KeyQ, key "a"; code Semicolon, key "m";
  // code Quote, key "ù"), as a player's first presses would.
  'keys-layout': {
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 2000, eval: () => {
        if (navigator.keyboard?.getLayoutMap) return 'layout map';
        const azerty = { KeyQ: 'a', KeyW: 'z', KeyA: 'q', KeyZ: 'w', Semicolon: 'm', Quote: 'ù', KeyM: ',', Comma: ';', Period: ':', Slash: '!', BracketLeft: '^', BracketRight: '$', Backslash: '*', Backquote: '@', IntlBackslash: '<', Minus: ')', Equal: '=' };
        document.getElementById('screen').focus();
        for (const [code, key] of Object.entries(azerty)) {
          window.dispatchEvent(new KeyboardEvent('keydown', { code, key }));
          window.dispatchEvent(new KeyboardEvent('keyup', { code, key }));
        }
        return Object.keys(azerty).length;
      } },
      // A numpad key must keep its name ("Numpad +"), whatever character it types.
      { wait: 1000, shot: 'keys-0-main', press: ['NumpadAdd', 'NumpadSubtract', 'Space'] },
      { mark: true, press: ['ArrowUp', 'ArrowUp', 'ArrowUp', 'Enter'], gap: 300 },
      { waitFor: /screen: ScreenOptions/, since: 'mark', timeout: 5000 },
      { wait: 1000, menu: 'ScreenControls' },
      { wait: 1000, menu: 'ScreenConfigure' },
      { wait: 2000, shot: 'keys-1-configure' },
      { press: ['ArrowDown', 'ArrowDown', 'Enter'], gap: 300 },
      { wait: 1000, shot: 'keys-2-view' },
      { press: ['Escape', 'ArrowUp', 'Enter'], gap: 300 },
      { wait: 1000, shot: 'keys-3-interaction' },
    ],
    checks: (text) => ({
      semicolonIsM: /web input: the key at scancode 51 \(;\) is U\+006D/.test(text),
      quoteIsU: /web input: the key at scancode 52 \('\) is U\+00F9/.test(text),
    }),
  },

  // Text input: create a profile and type its name. "é" comes as a keydown with that key, as from the
  // French "2" key. The profile file name shows what the edit control got.
  'profile-name': {
    query: '?env=LT_CONSOLE_STDERR=1',
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      // Profile is the item above Exit; Up from the first item wraps. Continue shows only with a save.
      { wait: 2000, mark: true, press: ['ArrowUp', 'ArrowUp', 'Enter'], gap: 300 },
      { waitFor: /screen: ScreenProfile/, since: 'mark', timeout: 5000 },
      { wait: 1000, shot: 'profile-0', press: ['Enter'] },
      { wait: 1000, shot: 'profile-1-edit' },
      { press: Array(16).fill('Backspace'), gap: 80 },
      { type: 'Web Testx' },
      { press: ['Backspace'] },
      { eval: () => {
        document.getElementById('screen').focus();
        window.dispatchEvent(new KeyboardEvent('keydown', { code: 'Digit2', key: 'é' }));
        window.dispatchEvent(new KeyboardEvent('keyup', { code: 'Digit2', key: 'é' }));
      } },
      { wait: 1000, shot: 'profile-2-typed', mark: true, press: ['Enter'] },
      { waitFor: /persist: page wrote \/persist\/Profiles\//, since: 'mark', timeout: 10000 },
      { wait: 2000, shot: 'profile-3-created' },
    ],
    checks: (text) => ({ profileFile: /persist: page wrote \/persist\/Profiles\/Web Test\.txt/.test(text) }),
  },

  // Text input with a Latin-1 letter: the host session name takes any character. "é" comes as a
  // keydown with that key, as from the French "2" key. On the way, Join opens and goes back: the browser
  // build has no server directory.
  'host-name': {
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      // From the first item, Up wraps: Exit, Profile, Options, Multiplayer. Continue shows only with a save.
      { wait: 2000, mark: true, press: ['ArrowUp', 'ArrowUp', 'ArrowUp', 'ArrowUp', 'Enter'], gap: 300 },
      { waitFor: /screen: ScreenMulti/, since: 'mark', timeout: 5000 },
      { wait: 1000, menu: 'ScreenJoin' },
      { wait: 3000, shot: 'host-0-join', press: ['Escape'] },
      { wait: 1500, menu: 'ScreenJoinLAN' },
      { wait: 3000, shot: 'host-1-joinlan', press: ['Escape'] },
      { wait: 1500, menu: 'ScreenHost' },
      { wait: 1000, press: ['Enter'] },
      { wait: 1000, press: Array(40).fill('Backspace'), gap: 40 },
      { type: 'Ren' },
      { eval: () => {
        document.getElementById('screen').focus();
        window.dispatchEvent(new KeyboardEvent('keydown', { code: 'Digit2', key: 'é' }));
        window.dispatchEvent(new KeyboardEvent('keyup', { code: 'Digit2', key: 'é' }));
      } },
      { wait: 1000, shot: 'host-2-typed', press: ['Enter'] },
      { wait: 1500, shot: 'host-3-done' },
    ],
  },

  // The brightness slider of the Display screen writes GammaR, GammaG and GammaB; Present then draws
  // through the gamma lookup texture. The slider goes back to its start, because the profile saves it.
  brightness: {
    query: '?env=LT_CONSOLE_STDERR=1',
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 2000, mark: true, press: ['ArrowUp', 'ArrowUp', 'ArrowUp', 'Enter'], gap: 300 },
      { waitFor: /screen: ScreenOptions/, since: 'mark', timeout: 5000 },
      { wait: 1000, menu: 'ScreenDisplay' },
      { wait: 1000, press: ['ArrowDown', 'ArrowDown'], gap: 300 },
      { wait: 1000, shot: 'bright-0-before', mark: true, press: Array(5).fill('ArrowRight'), gap: 200 },
      { waitFor: /gamma ramp: not the identity/, since: 'mark', timeout: 5000 },
      { wait: 1500, shot: 'bright-1-raised', mark: true, press: Array(5).fill('ArrowLeft'), gap: 200 },
      { waitFor: /gamma ramp: identity/, since: 'mark', timeout: 5000 },
      { wait: 1500, shot: 'bright-2-back', press: ['Escape'] },
      { wait: 2000 },
    ],
    checks: (text) => ({ gammaPass: /draws through the gamma lookup texture/.test(text) }),
  },

  // The page as the only writer of the player data: quick save, quick load, quick save again, then compare
  // IndexedDB with the Worker's /persist. In a fresh m01-01 the Working folder stays empty, so nothing is
  // removed here; persist-profile covers the removals.
  'persist-ops': {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&env=LT_CONSOLE_STDERR=1',
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 8000, mark: true, press: 'F5' },
      { waitFor: /persist: page wrote \/persist\/Save\/.*Quick\.sav/, since: 'mark', timeout: 20000 },
      { wait: 3000, mark: true, press: 'F9' },
      { waitFor: /input: the engine frees the pointer/, since: 'mark', timeout: 10000 },
      { wait: 1500, move: [0.459, 0.538] },
      { wait: 1000, click: [0.459, 0.538], hold: 400 },
      { waitFor: /screen: ScreenPreload/, since: 'mark', timeout: 20000 },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 120000 },
      { wait: 5000, mark: true, press: 'F5' },
      { waitFor: /persist: page wrote \/persist\/Save\/.*Quick\.sav/, since: 'mark', timeout: 20000 },
      { wait: 3000, mark: true, eval: () => self.lithtechPersistCheck() },
      { waitFor: /persist check: /, since: 'mark', timeout: 10000 },
    ],
    checks: (text) => ({
      matches: /persist check: the \d+ entries of the Worker and IndexedDB match/.test(text),
      noError: !/persist: ERROR/.test(text),
    }),
  },

  // Profile rename and delete, through the engine: a rename moves the Save/<profile> folder with its files,
  // a delete removes them. Run it in a new browser profile after persist-ops: the only profile, "Player",
  // then has saves. It is renamed to "Ren Four", then deleted.
  'persist-profile': {
    query: '?env=LT_CONSOLE_STDERR=1',
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      // Profile is the item above Exit; Up from the first item wraps. Continue shows only with a save.
      { wait: 2000, mark: true, press: ['ArrowUp', 'ArrowUp', 'Enter'], gap: 300 },
      { waitFor: /screen: ScreenProfile/, since: 'mark', timeout: 5000 },
      { wait: 1000, press: ['ArrowDown', 'ArrowDown', 'Enter'], gap: 300 },
      { wait: 1000, move: [0.275, 0.437] },
      { wait: 500, click: [0.275, 0.437], hold: 200 },
      { wait: 1000, press: Array(16).fill('Backspace'), gap: 60 },
      { type: 'Ren Four' },
      { wait: 500, shot: 'pr-1-rename', mark: true, press: ['Enter'] },
      { waitFor: /persist: page removed \/persist\/Save\/[^,]+, .*\/persist\/Save\/Ren Four\//, since: 'mark', timeout: 10000 },
      { wait: 2000, mark: true, eval: () => self.lithtechPersistCheck() },
      { waitFor: /persist check: /, since: 'mark', timeout: 10000 },
      { wait: 1000, shot: 'pr-2-renamed', move: [0.065, 0.596] },
      { wait: 500, click: [0.065, 0.596], hold: 200 },
      { wait: 1000, move: [0.275, 0.437] },
      { wait: 500, click: [0.275, 0.437], hold: 200 },
      { wait: 1000, shot: 'pr-3-confirm', move: [0.459, 0.522] },
      { wait: 500, mark: true, click: [0.459, 0.522], hold: 200 },
      { waitFor: /persist: page removed \/persist\/Save\/Ren Four in/, since: 'mark', timeout: 10000 },
      { wait: 2000, mark: true, eval: () => self.lithtechPersistCheck() },
      { waitFor: /persist check: /, since: 'mark', timeout: 10000 },
      { wait: 500, shot: 'pr-4-deleted' },
    ],
    checks: (text) => ({
      renamed: /persist: page removed \/persist\/Save\/[^,]+, .*Save\/Ren Four\//.test(text),
      savesDeleted: /persist: page removed \/persist\/Save\/Ren Four\/SinglePlayer\/Quick\.sav/.test(text),
      deleted: /persist: page removed \/persist\/Save\/Ren Four in/.test(text),
      matches: (text.match(/persist check: the \d+ entries of the Worker and IndexedDB match/g) ?? []).length === 2,
      noError: !/persist: ERROR/.test(text),
    }),
  },

  // The folder button: persist() runs in its click, then the pick starts the game.
  'choose-click': {
    noPick: true,
    steps: [
      { wait: 1000, chooseFolder: true },
      { waitFor: /storage: persist\(\) from the folder button/, timeout: 10000 },
      { waitFor: /screen: ScreenMain/, timeout: 120000 },
    ],
  },

  // The message box shown twice with no game session: Quit, No, Quit again, No.
  // LT_DEBUG_GUI logs the control under each click; the click is on "No" both times.
  'msgbox-twice': {
    query: '?env=LT_DEBUG_GUI=1',
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, press: ['ArrowUp', 'Enter'], gap: 400 },
      { wait: 2000, shot: 'mb-1-first', move: [0.535, 0.513] },
      { wait: 1000, click: [0.535, 0.513], hold: 400 },
      { wait: 2000, press: 'Enter' },
      { wait: 2000, shot: 'mb-2-second', move: [0.535, 0.513] },
      { wait: 1000, click: [0.535, 0.513], hold: 400 },
      { wait: 2000, shot: 'mb-3-after' },
    ],
  },

  // The light cycle race. The camera keys are found by position: Semicolon is M and Quote is Ù on French
  // AZERTY. KeyW (Z on AZERTY) accelerates, KeyA and KeyD turn.
  // Space skips a cinematic. After the intro the game opens the subroutines screen; Escape goes back.
  'm0201-play': playLevel('m02-01', [
    { press: 'Space', wait: 3000 },
    { press: 'Space', wait: 3000 },
    { waitFor: /screen: ScreenSubroutines/, timeout: 60000 },
    { wait: 2000, shot: 'm02-01-2-subroutines', mark: true, press: 'Escape' },
    { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 10000 },
    { wait: 3000, shot: 'm02-01-3' },
    { press: 'Space', wait: 3000, optional: true },
    { wait: 5000, shot: 'm02-01-4' },
    { press: 'Semicolon', wait: 1500 },
    { shot: 'm02-01-5-camera-m' },
    { press: 'Quote', wait: 1500 },
    { shot: 'm02-01-6-camera-u' },
    { down: 'KeyW', wait: 4000 },
    { shot: 'm02-01-7-accelerate', press: 'KeyA', wait: 2000 },
    { shot: 'm02-01-8-turn', press: 'KeyD', wait: 3000 },
    { up: 'KeyW', shot: 'm02-01-9' },
    { wait: 10000, shot: 'm02-01-10' },
  ]),

  // The first light cycle race, the world that m02-01 loads in the arena. Space skips its cinematic.
  // A level trigger of m02-01 puts the player on the cycle; here the console test hook sends that message.
  'lc0101-play': playLevel('lc_01s01', [
    { press: 'Space', wait: 2000 },
    { shot: 'lc-2' },
    { mark: true, eval: "lithtechConsole('cmd msg Player STARTLIGHTCYCLE')" },
    { waitFor: /LTCYCLE local trail start/, since: 'mark', timeout: 15000 },
    { wait: 1500, shot: 'lc-3-ride' },
    { mark: true, press: 'Semicolon', wait: 800 },
    { waitFor: /LTCYCLE camera manual/, since: 'mark', timeout: 3000 },
    { shot: 'lc-4-camera-m', mark: true, press: 'Quote', wait: 800 },
    { waitFor: /LTCYCLE camera third person/, since: 'mark', timeout: 3000 },
    { shot: 'lc-5-camera-u', press: 'KeyA', wait: 1000 },
    { shot: 'lc-6-turn-left', press: 'KeyD', wait: 1000 },
    { shot: 'lc-7-turn-right', down: 'ShiftLeft', wait: 1500 },
    { shot: 'lc-8-speed', up: 'ShiftLeft', wait: 8000 },
    { shot: 'lc-9' },
  ], 'retaillightcycle'),

  // An I/O node level: walk forward, use (F, the Activate key), and fire (left click).
  'm0202-play': playLevel('m02-02', [
    { press: 'Space', wait: 3000 },
    { press: 'Space', wait: 3000 },
    { wait: 4000, shot: 'm02-02-2' },
    { down: 'KeyW', wait: 3000 },
    { up: 'KeyW', press: 'KeyF', wait: 2000 },
    { shot: 'm02-02-3', click: [0.5, 0.5], hold: 300 },
    { wait: 3000, shot: 'm02-02-4' },
    { wait: 15000, shot: 'm02-02-5' },
  ]),

  // The Seeker boss level.
  'm0501-play': playLevel('m05-01', [
    { press: 'Space', wait: 3000 },
    { press: 'Space', wait: 3000 },
    { waitFor: /screen: ScreenSubroutines/, timeout: 60000, optional: true },
    { wait: 2000, mark: true, press: 'Escape' },
    { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 10000 },
    { wait: 3000, shot: 'm05-01-2' },
    { down: 'KeyW', wait: 3000 },
    { up: 'KeyW', click: [0.5, 0.5], hold: 300 },
    { wait: 3000, shot: 'm05-01-3' },
    { down: 'KeyD', wait: 1500 },
    { up: 'KeyD', click: [0.5, 0.5], hold: 300 },
    { wait: 15000, shot: 'm05-01-4' },
    { wait: 15000, shot: 'm05-01-5' },
  ]),

  // Keyboard only: open a screen from the main menu and come back with Escape.
  'menu-keys': {
    steps: [
      { waitFor: /screen: ScreenMain/ },
      { wait: 3000, shot: 'menu-keys-1-main' },
      { mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter', 'Enter'], gap: 600 },
      { waitFor: /screen: Screen(?!Main)\w+/, since: 'mark', timeout: 10000 },
      { wait: 1500, shot: 'menu-keys-2-sub' },
      { mark: true, press: 'Escape' },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 10000 },
      { wait: 1500, shot: 'menu-keys-3-back' },
    ],
    checks: (text) => ({ inputLines: !/web input: the ring was full/.test(text) }),
  },
};
