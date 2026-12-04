// Runs the engine. The retail archives come from OPFS (or from the picked File objects if OPFS fails),
// mounted read-only with WORKERFS and read through a block cache. The player data is on IDBFS.
import createLithtech from '/build/OUT/Lithtech.mjs';
import { makeRunDir, REZ_ARGS } from '/run/rundir.mjs';
import { makeInputReader } from './input.mjs';
import { makeAudioBridge } from './audio.mjs';
import { wanted, prepareArchives, makeCachedRead, mountPersistent, copyThroughOnClose, listPersist, PERSISTENT_FILES } from './files.mjs';

const MODULES = {
  cshell: '/build/NOLF2/ClientShellDLL/TRON/libCShell.so',
  object: '/build/NOLF2/ObjectDLL/TRON/libObject.lto',
  clientfx: '/build/NOLF2/ClientFxDLL/libClientFx.fxd',
};

const post = (s) => self.postMessage(s);
// The page shows these to the player: a step of the start, the progress of the copy, a storage error.
const phase = (name) => self.postMessage({ type: 'phase', name });
let lastProgress = 0;
const progress = (done, total) => {
  const now = performance.now();
  if (done < total && now - lastProgress < 100) return;
  lastProgress = now;
  self.postMessage({ type: 'progress', done, total });
};
const storageError = (info) => self.postMessage({ type: 'storageError', ...info });
let persistFS = null;

async function start({ files, paths, inputBuffer, audioState, args = [], env = {}, canvas, streamCompile = true }) {
  // Safari and older browsers have an OffscreenCanvas without WebGL 2 in a Worker.
  if (!new OffscreenCanvas(1, 1).getContext('webgl2')) {
    self.postMessage({ type: 'fatal', reason: 'webgl2-worker' });
    throw new Error('no WebGL 2 on an OffscreenCanvas in this Worker');
  }
  phase('modules');
  // The side modules compile while the archives open. The run dir and the Object reload need the bytes too.
  const t0 = performance.now();
  const loads = Object.entries(MODULES).map(async ([key, url]) => {
    const response = await fetch(url);
    if (!response.ok) throw new Error(`${url}: HTTP ${response.status}`);
    const compiled = WebAssembly.compileStreaming(response.clone()).catch((e) => {
      post(`worker: compileStreaming of ${url} failed (${e?.message ?? e}); dlopen compiles the bytes`);
      return null;
    });
    return [key, new Uint8Array(await response.arrayBuffer()), compiled];
  });
  // Catch here too, so a rejection during the archive copy is not unhandled; the await below throws it.
  const loaded = Promise.all(loads);
  loaded.catch(() => {});
  const entries = files
    ? files.map((file, i) => ({ name: paths[i], file })).filter((e) => wanted(e.name))
    : null;
  phase(files ? 'copy' : 'open');
  const blobs = await prepareArchives(entries, post, progress, storageError);
  const modules = {};
  const compiledModules = {};
  for (const [key, bytes, compiled] of await loaded) {
    modules[key] = bytes;
    compiledModules[key] = await compiled;
  }
  post(`worker: side modules fetched and compiled ${(performance.now() - t0).toFixed(0)} ms after the start`);
  // streamCompile false (test hook): dlopen compiles on this thread, and the log gives the time.
  if (!streamCompile) post('worker: test hook, dlopen compiles the side modules on this thread');
  useCompiledModules(Object.keys(modules).map((key) => ({ key, bytes: modules[key], module: streamCompile ? compiledModules[key] : null })));
  phase('engine');
  // The engine writes the wasm heap size every 10 s with its frame report; this also covers long frames.
  setInterval(() => post(`worker: JS heap ${performance.memory ? (performance.memory.usedJSHeapSize / 1e6).toFixed(0) : '?'} MB`), 10000);
  post(`worker: ${blobs.length} retail files, side modules ${Object.values(modules).map((m) => m.length).join(' ')} bytes`);
  const cachedRead = makeCachedRead();
  await createLithtech({
    webInput: {
      take: makeInputReader(inputBuffer),
      wantPointerLock: (want) => self.postMessage({ type: 'pointerLock', want }),
    },
    webAudio: makeAudioBridge(audioState, (msg, transfer) => self.postMessage(msg, transfer)),
    canvas,
    arguments: [...REZ_ARGS, ...args],
    print: post,
    printErr: post,
    preRun: [(Module) => {
      Object.assign(Module.ENV, env);
      // A Worker has no document: the WebGL context finds the OffscreenCanvas by this name.
      Module.specialHTMLTargets['#canvas'] = canvas;
      if (Object.keys(env).length) post(`worker: engine environment ${JSON.stringify(env)}`);
      Module.FS.mkdir('/data');
      Module.WORKERFS.stream_ops.read = cachedRead.read;
      Module.FS.mount(Module.WORKERFS, { blobs }, '/data');
      setInterval(() => post(`file reads: ${cachedRead.stats.reads}, block reads: ${cachedRead.stats.blockReads}`), 10000);
      persistFS = Module.FS;
      engineModule = Module;
      mountPersistent(Module, post, () => {
        // Before the run dir, so the page also mirrors the first seed of the player data.
        copyThroughOnClose(Module.FS, '/run', (entries, removed) => self.postMessage({ type: 'persistEntries', entries, removed },
          entries.filter((e) => e.entry.contents).map((e) => e.entry.contents.buffer)));
        makeRunDir(Module.FS, '/data', modules, post, { persistDir: '/persist', persistentFiles: PERSISTENT_FILES });
      });
    }],
    onExit: (code) => post(`engine exited with code ${code}`),
    onAbort: (what) => post(`engine aborted: ${what}`),
  });
}

// dlopen copies a library into the heap and calls new WebAssembly.Module() on the copy, which compiles
// on this thread. For the bytes of a side module, return the module compiled while the archives opened.
function useCompiledModules(compiled) {
  const Original = WebAssembly.Module;
  const used = new Set();
  const same = (a, b) => {
    if (a.length !== b.length) return false;
    const n = a.length >> 2;
    const a32 = new Uint32Array(a.buffer, a.byteOffset, n), b32 = new Uint32Array(b.buffer, b.byteOffset, n);
    for (let i = 0; i < n; ++i) if (a32[i] !== b32[i]) return false;
    for (let i = n << 2; i < a.length; ++i) if (a[i] !== b[i]) return false;
    return true;
  };
  function Module(bytes, ...rest) {
    const view = ArrayBuffer.isView(bytes) ? new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength) : new Uint8Array(bytes);
    // Uint32Array needs a 4-byte aligned offset; a heap slice starts at 0.
    const hit = view.byteOffset % 4 === 0 ? compiled.find((c) => c.module && same(c.bytes, view)) : undefined;
    if (hit) {
      if (!used.has(hit.key)) post(`worker: dlopen of ${hit.key} uses the module compiled while the archives opened`);
      used.add(hit.key);
      return hit.module;
    }
    const t0 = performance.now();
    const module = new Original(bytes, ...rest);
    // Emscripten also compiles tiny helper modules here; log only a library-sized miss.
    if (view.length >= 65536) post(`worker: compiled ${view.length} bytes on this thread in ${(performance.now() - t0).toFixed(0)} ms`);
    return module;
  }
  Module.prototype = Original.prototype;
  Object.setPrototypeOf(Module, Original);
  WebAssembly.Module = Module;
}

// A thrown value that is not an Error shows as "[object Object]" in the page's worker error.
const describeError = (e) => e?.stack ?? (typeof e === 'object' ? JSON.stringify(e, Object.getOwnPropertyNames(e ?? {})) : String(e));
self.addEventListener('error', (e) => post(`worker: uncaught ${describeError(e.error ?? e.message)}`));
self.addEventListener('unhandledrejection', (e) => post(`worker: unhandled rejection ${describeError(e.reason)}`));

let engineModule = null;
self.onmessage = async ({ data }) => {
  if (data.cmd === 'console') {
    if (!engineModule) return post('console: test hook before the engine started; the command is dropped');
    engineModule._web_console_command(engineModule.stringToNewUTF8(data.text));
    return;
  }
  if (data.cmd === 'persistList') {
    self.postMessage({ type: 'persistList', list: persistFS ? listPersist(persistFS) : [] });
    return;
  }
  try {
    await start(data);
  } catch (e) {
    post(`engine failed: ${e?.stack ?? e}`);
    self.postMessage({ type: 'fatal', reason: 'start', detail: String(e?.message ?? e) });
  }
};
