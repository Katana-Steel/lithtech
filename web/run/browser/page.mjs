// Start screen and engine Worker. The player picks the Tron 2.0 folder once; the Worker copies it into
// OPFS. The next visits start from that copy. The engine log goes to the console and to the page.
import { createInputBuffer, InputWriter, attachInput } from './input.mjs';
import { createAudioStateBuffer, AudioPlayer } from './audio.mjs';
import { checkCopy, comparePersist, removeCopy, writePersistEntries } from './files.mjs';
import { RETAIL_REZ } from '/run/rundir.mjs';

const $ = (id) => document.getElementById(id);
const input = $('dir');
const canvas = $('screen');
const stage = $('stage');
const logView = $('log');
const t0 = performance.now();

const query = new URLSearchParams(location.search);

// ?logpost (test hook): the log also goes to the page server, for a browser that no script can read,
// with the page visibility and its animation frame count every 10 s.
const posted = [];
if (query.has('logpost')) {
  // The test server answers "leave" when the run ends: the page then opens the cleanup page, which
  // frees the sync access handles of this tab before the copy is removed.
  setInterval(async () => {
    const response = await fetch('/log', { method: 'POST', body: posted.splice(0).join('\n') }).catch(() => null);
    if (response && (await response.text()) === 'leave') {
      // A page in the back-forward cache keeps its Worker and its handles, so stop the Worker first.
      worker?.terminate();
      location.replace('/dev/seed.html?remove');
    }
  }, 500);
  let frames = 0;
  const tick = () => { frames++; requestAnimationFrame(tick); };
  requestAnimationFrame(tick);
  setInterval(() => log(`page: visibility ${document.visibilityState}, focus ${document.hasFocus()}, ${frames} page frames`), 10000);
}

function log(line) {
  const text = `[${((performance.now() - t0) / 1000).toFixed(2).padStart(7)}] ${line}`;
  console.log(text);
  logView.textContent += `${text}\n`;
  if (query.has('logpost')) posted.push(text);
}

const gb = (bytes) => `${(bytes / 1e9).toFixed(1)} GB`;

// Messages for the player. Each names the cause and what to do.
function showProblem(title, text) {
  const box = $('problem');
  box.innerHTML = '';
  const strong = document.createElement('strong');
  strong.textContent = title;
  const p = document.createElement('p');
  p.textContent = text;
  box.append(strong, p);
  box.hidden = false;
  log(`page: problem shown: ${title}`);
}

const PHASES = {
  modules: 'Loading the engine',
  copy: 'Copying the game files into this browser',
  open: 'Opening the game files',
  engine: 'Starting the engine',
  world: 'Loading the game',
};

function setPhase(name, detail = '') {
  $('loading').hidden = false;
  if (name === 'engine') {
    stage.hidden = false;
    // A hidden element cannot take the focus, so the keyboard reaches the game only from here.
    canvas.focus();
  }
  $('phase').textContent = PHASES[name] ?? name;
  $('detail').textContent = detail;
  $('bar').removeAttribute('value');
  log(`page: phase ${name}`);
}

function finishLoading() {
  $('loading').hidden = true;
  $('toolbar').hidden = false;
}

log(`crossOriginIsolated=${self.crossOriginIsolated}`);

const inputBuffer = createInputBuffer();
const writer = new InputWriter(inputBuffer);
// mouse=adjusted: pointer lock with the OS acceleration, as in the desktop game.
const rawMouse = query.get('mouse') !== 'adjusted';
const inputControl = attachInput({ canvas, overlay: $('overlay'), writer, log, rawMouse });
// For tests: headless Chromium gives no movementX under pointer lock.
self.lithtechInput = writer;

let worker = null;

// The engine log tells the page when the game is ready, and when it fails.
function watchEngineLine(line) {
  if (line.startsWith('run dir ready')) setPhase('world');
  else if (/screen: Screen\w+|input: the engine wants the pointer|^video: start /.test(line)) finishLoading();
  else if (/^engine aborted|^engine exited with code [1-9]/.test(line)) {
    showProblem('The game stopped.', 'Reload the page to start again. The engine log below has the details.');
  } else if (/emscripten_webgl_create_context\(.*\) failed/.test(line)) {
    showProblem('This browser cannot draw the game.', 'WebGL 2 is not available. Turn on hardware acceleration, or use a recent Chrome, Edge or Firefox.');
  }
}

function handleWorkerMessage(data, audio) {
  if (typeof data === 'string') {
    log(data);
    watchEngineLine(data);
  } else if (data.type === 'audio') audio.handle(data);
  else if (data.type === 'pointerLock') inputControl.wantPointerLock(data.want);
  else if (data.type === 'phase') setPhase(data.name);
  else if (data.type === 'persistEntries') writePersistEntries(data.entries, data.removed, log);
  else if (data.type === 'persistList') comparePersist(data.list, log);
  else if (data.type === 'progress') {
    $('bar').max = data.total;
    $('bar').value = data.done;
    $('detail').textContent = `${gb(data.done)} of ${gb(data.total)}`;
  } else if (data.type === 'storageError') {
    const room = data.quota ? ` The files need ${gb(data.needed)}; the browser reports ${gb(data.quota - (data.usage ?? 0))} free for this site, but refused the write.` : '';
    showProblem(
      data.name === 'QuotaExceededError' ? 'Not enough storage for the game files.' : 'The game files could not be copied.',
      `${data.name}: ${data.message}.${room} The game reads them from the folder for this visit only, more slowly, and asks for the folder again next time. Free some disk space, or allow more storage for this site, then reload.`,
    );
  } else if (data.type === 'fatal') {
    if (data.reason === 'webgl2-worker') {
      showProblem('This browser cannot run the game.', 'It has no WebGL 2 in a Worker. Use a recent Chrome, Edge or Firefox.');
    } else {
      showProblem('The game could not start.', `${data.detail ?? ''} Reload the page to try again.`);
    }
    $('loading').hidden = true;
  }
}

// The player's choice is kept in localStorage. ?panner=hrtf or ?panner=equalpower overrides it for a test.
const HRTF_KEY = 'lithtech.hrtf';
function setupHrtf(audio) {
  const box = $('hrtf');
  const forced = query.get('panner');
  if (forced) {
    box.checked = forced.toLowerCase() === 'hrtf';
    audio.setPanningModel(box.checked ? 'HRTF' : 'equalpower', `?panner=${forced}`);
  } else {
    box.checked = localStorage.getItem(HRTF_KEY) === '1';
    audio.setPanningModel(box.checked ? 'HRTF' : 'equalpower', 'the page setting');
  }
  box.addEventListener('change', () => {
    localStorage.setItem(HRTF_KEY, box.checked ? '1' : '0');
    audio.setPanningModel(box.checked ? 'HRTF' : 'equalpower', 'the player changed the setting');
    canvas.focus();
  });
}

// files and paths: from the folder pick, or null to use the copy in OPFS.
function start(files, paths) {
  if (worker) return;
  $('setup').hidden = true;
  $('problem').hidden = true;
  // The folder pick and the button click are user gestures, so the AudioContext can start here.
  const audioState = createAudioStateBuffer();
  const audio = new AudioPlayer(audioState, log);
  audio.resume();
  setupHrtf(audio);
  canvas.addEventListener('mousedown', () => audio.resume());
  worker = new Worker(new URL('engine-worker.mjs', import.meta.url), { type: 'module' });
  worker.onmessage = ({ data }) => handleWorkerMessage(data, audio);
  worker.onerror = (e) => {
    log(`worker error: ${e.message}`);
    showProblem('The game could not start.', `${e.message}. Reload the page to try again.`);
  };
  const args = query.getAll('arg');
  // env=NAME=value sets an engine environment variable, for example env=LT_DEBUG_GL=1.
  const env = Object.fromEntries(query.getAll('env').map((e) => [e.slice(0, e.indexOf('=')), e.slice(e.indexOf('=') + 1)]));
  // The engine draws with WebGL 2 in the Worker. The page keeps the element for input and layout.
  const offscreen = canvas.transferControlToOffscreen();
  worker.postMessage({ files, paths, inputBuffer, audioState, args, env, canvas: offscreen, streamCompile: !query.has('syncmodules') }, [offscreen]);
  inputControl.start();
}

// Test hook: the engine runs a console command before its next frame, for example
// lithtechConsole('cmd msg Player STARTLIGHTCYCLE').
self.lithtechConsole = (text) => {
  log(`console: test hook, ${text}`);
  worker?.postMessage({ cmd: 'console', text });
};

// Test hook: compares the player data of the Worker with IndexedDB and logs the result.
self.lithtechPersistCheck = () => {
  log('persist: test hook, comparing the Worker player data with IndexedDB');
  worker?.postMessage({ cmd: 'persistList' });
};

// Without persistence, the browser can evict the 2.5 GB copy under storage pressure. Chrome decides
// without a prompt; Firefox asks the player. Both want a user gesture.
async function askPersistence(reason) {
  if (!navigator.storage?.persist) {
    log('storage: navigator.storage.persist is not available');
    return;
  }
  if (await navigator.storage.persisted()) return;
  const granted = await navigator.storage.persist();
  log(`storage: persist() from ${reason}: ${granted ? 'granted' : 'refused'}`);
  showStorage();
}

async function showStorage() {
  const persisted = await navigator.storage?.persisted?.().catch(() => false);
  const estimate = await navigator.storage?.estimate?.().catch(() => null);
  const text = [
    persisted ? 'The browser keeps the copied files.' : 'The browser can remove the copied files when the disk is short of space.',
    estimate?.quota ? `This site uses ${gb(estimate.usage)} of ${gb(estimate.quota)}.` : '',
  ].join(' ');
  $('storage').textContent = text;
  log(`storage: persisted ${persisted}, usage ${estimate?.usage ?? '?'} of ${estimate?.quota ?? '?'} bytes`);
}

// Drops the top folder from each path. WebKit clears webkitRelativePath in a Worker, so send it.
// Files picked one by one have no relative path: they keep their own name, and a profile goes to Profiles.
function pickedFiles() {
  const files = [...input.files];
  const loosePath = (name) => (/\.prf$/i.test(name) ? `Profiles/${name}` : name);
  const paths = files.map((f) => (f.webkitRelativePath ? f.webkitRelativePath.split('/').slice(1).join('/') : loosePath(f.name)));
  return { files, paths };
}

$('choose').addEventListener('click', () => { askPersistence('the folder button'); });

input.addEventListener('change', () => {
  const { files, paths } = pickedFiles();
  log(`picked ${files.length} files`);
  const have = new Set(paths.map((p) => p.toLowerCase()));
  const missing = RETAIL_REZ.filter((name) => !have.has(name.toLowerCase()));
  if (missing.length) {
    showProblem('This folder is not a Tron 2.0 install.', `It has no ${missing.join(', ')}. Choose the folder that holds Game.rez and Engine.REZ.`);
    input.value = '';
    return;
  }
  start(files, paths);
});

$('resume').addEventListener('click', () => {
  askPersistence('the play button');
  log('starting with the OPFS copy');
  start(null, null);
});

$('forget').addEventListener('click', async () => {
  $('forget').disabled = true;
  try {
    await removeCopy();
    log('storage: the copy of the game files is removed');
  } catch (e) {
    log(`storage: removing the copy failed (${e.name}: ${e.message})`);
  }
  await showSetup();
  $('forget').disabled = false;
});

async function showSetup() {
  if (!self.crossOriginIsolated) {
    showProblem('This page is served without cross-origin isolation.', 'The server must send the COOP and COEP headers. The game cannot start.');
  }
  const copy = await checkCopy().catch((e) => {
    log(`storage: no OPFS (${e.name}: ${e.message})`);
    return { state: 'none', missing: [], size: 0 };
  });
  $('resume').hidden = copy.state !== 'complete';
  $('forget').hidden = copy.state === 'none';
  if (copy.state === 'complete') {
    log('an OPFS copy of the game files exists');
    $('setup-text').textContent = `The game files are in this browser (${gb(copy.size)}). Play, or choose the folder again if your install changed.`;
    $('choose').classList.remove('primary');
  } else if (copy.state === 'damaged') {
    log(`storage: the OPFS copy is incomplete, ${copy.missing.length} files missing or cut: ${copy.missing.join(' ')}`);
    showProblem('The browser removed part of the game files.', 'This happens when the disk is short of space and the site storage is not persistent. Choose the Tron 2.0 folder again to copy them again.');
  }
  showStorage();
}

// Fullscreen with Keyboard Lock: Escape then goes to the game, and the player holds Escape to leave.
$('fullscreen').addEventListener('click', async () => {
  try {
    await stage.requestFullscreen({ navigationUI: 'hide' });
  } catch (e) {
    log(`fullscreen: refused (${e.name}: ${e.message})`);
    return;
  }
  if (navigator.keyboard?.lock) {
    try {
      await navigator.keyboard.lock();
      $('fullscreen-hint').textContent = 'Hold Esc to leave full screen.';
      log('fullscreen: on, keyboard locked');
    } catch (e) {
      log(`fullscreen: on, keyboard lock refused (${e.name}: ${e.message}), Escape leaves full screen`);
    }
  } else {
    log('fullscreen: on, no Keyboard Lock API, Escape leaves full screen');
  }
  canvas.focus();
});
document.addEventListener('fullscreenchange', () => {
  if (document.fullscreenElement) return;
  navigator.keyboard?.unlock?.();
  $('fullscreen-hint').textContent = '';
  log('fullscreen: off');
});

// ?autostart (test hook): start from the OPFS copy without a click. Sound and locks need a gesture.
showSetup().then(() => {
  if (query.has('autostart') && !$('resume').hidden) {
    log('page: autostart from the OPFS copy, without a user gesture');
    start(null, null);
  }
});
