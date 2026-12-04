// Files for the engine Worker.
// - Archives: copied once from the picked folder into the origin private file system (OPFS), then read
//   with one sync access handle per file. The client and the server open the same path, so they share
//   the handle. If OPFS fails, the File objects are read with FileReaderSync (slower), and this is logged.
// - A block cache sits in front of both, because the engine does about 425,000 small reads to boot.
// - Player data: IDBFS at /persist. The Worker loads it once at start. The page is the only writer: it
//   writes each change to IndexedDB at once (copyThroughOnClose and writePersistEntries), because a level
//   load blocks the Worker for many seconds.

const MANIFEST = 'manifest.json';
const COPY_CHUNK = 8 * 1024 * 1024;

// Only the top folder and Profiles are needed to run. The startup movies are optional.
export const wanted = (p) => !p.includes('/') || p.startsWith('Profiles/') || /^Movies\/[^/]+\.bik$/i.test(p);

async function opfsDir() {
  const root = await navigator.storage.getDirectory();
  return root.getDirectoryHandle('tron2', { create: true });
}

async function readManifest(dir) {
  try {
    const file = await (await dir.getFileHandle(MANIFEST)).getFile();
    return JSON.parse(await file.text());
  } catch {
    return null;
  }
}

async function writeManifest(dir, manifest) {
  const h = await (await dir.getFileHandle(MANIFEST, { create: true })).createSyncAccessHandle();
  const bytes = new TextEncoder().encode(JSON.stringify(manifest));
  h.truncate(0);
  h.write(bytes, { at: 0 });
  h.flush();
  h.close();
}

// OPFS has no folders here: "Profiles/Player.txt" is stored as "Profiles%2FPlayer.txt".
const opfsName = (path) => encodeURIComponent(path);

async function copyIntoOpfs(dir, entries, log, progress) {
  const reader = new FileReaderSync();
  const total = entries.reduce((n, e) => n + e.file.size, 0);
  let done = 0;
  let nextReport = 0.1;
  const t0 = performance.now();
  progress(0, total);
  for (const { name, file } of entries) {
    const h = await (await dir.getFileHandle(opfsName(name), { create: true })).createSyncAccessHandle();
    try {
      h.truncate(0);
      for (let at = 0; at < file.size; at += COPY_CHUNK) {
        const chunk = new Uint8Array(reader.readAsArrayBuffer(file.slice(at, at + COPY_CHUNK)));
        h.write(chunk, { at });
        done += chunk.length;
        progress(done, total);
        if (done / total >= nextReport) {
          log(`opfs: copied ${(done / 1e6).toFixed(0)} of ${(total / 1e6).toFixed(0)} MB`);
          nextReport += 0.1;
        }
      }
      h.flush();
    } finally {
      h.close();
    }
  }
  const s = (performance.now() - t0) / 1000;
  log(`opfs: copy done, ${(total / 1e6).toFixed(0)} MB in ${s.toFixed(1)} s (${(total / 1e6 / s).toFixed(0)} MB/s)`);
}

const describe = (entries) => Object.fromEntries(entries.map(({ name, file }) => [name, { size: file.size, lastModified: file.lastModified }]));

// entries: [{ name, file }] from the folder pick, or null to use the copy from an earlier visit.
// Returns the list for the WORKERFS mount: [{ name, data }], where data is a File or { size, handle }.
// progress(done, total) gets the copied bytes. storageError(info) gets a failed copy, for the page.
export async function prepareArchives(entries, log, progress = () => {}, storageError = () => {}) {
  let dir;
  try {
    dir = await opfsDir();
  } catch (e) {
    if (!entries) throw new Error(`no OPFS (${e.name}) and no picked folder`);
    log(`opfs: not available (${e.name}: ${e.message}), reading the picked files with FileReaderSync`);
    return entries.map(({ name, file }) => ({ name, data: file }));
  }

  const manifest = await readManifest(dir);
  if (entries) {
    const wantedManifest = describe(entries);
    const sameManifest = JSON.stringify(manifest) === JSON.stringify(wantedManifest);
    // An evicted or cut file keeps its manifest entry, so check the files too.
    const damaged = sameManifest ? (await checkCopy()).missing : [];
    if (!sameManifest || damaged.length) {
      let toCopy = entries;
      if (!manifest) log('opfs: no copy yet, copying the picked folder');
      else if (!sameManifest) {
        // Copy only the changed files: an older copy without the movies needs only the movies.
        const same = (e) => JSON.stringify(manifest[e.name]) === JSON.stringify(wantedManifest[e.name]);
        const { missing } = await checkCopy();
        toCopy = entries.filter((e) => !same(e) || missing.includes(e.name));
        log(`opfs: the copy differs from the picked folder, copying ${toCopy.length} of ${entries.length} files again`);
      } else {
        log(`opfs: ${damaged.length} files of the copy are missing or cut, copying them again: ${damaged.join(' ')}`);
        toCopy = entries.filter((e) => damaged.includes(e.name));
      }
      try {
        if (manifest) await dir.removeEntry(MANIFEST);
        await copyIntoOpfs(dir, toCopy, log, progress);
        await writeManifest(dir, wantedManifest);
      } catch (e) {
        log(`opfs: copy failed (${e.name}: ${e.message}), reading the picked files with FileReaderSync`);
        const estimate = await navigator.storage.estimate().catch(() => ({}));
        storageError({ name: e.name, message: e.message, needed: Object.values(wantedManifest).reduce((n, f) => n + f.size, 0),
          quota: estimate.quota, usage: estimate.usage });
        // A part copy that fills the quota leaves no room for the saves in IndexedDB.
        if (e.name === 'QuotaExceededError') {
          await removeCopy().then(() => log('opfs: removed the part copy, so the player data has room'),
            (r) => log(`opfs: could not remove the part copy (${r?.name}: ${r?.message}); saves can fail for lack of room`));
        }
        return entries.map(({ name, file }) => ({ name, data: file }));
      }
    } else {
      log('opfs: the copy matches the picked folder');
    }
  } else if (!manifest) {
    throw new Error('no copy in OPFS: pick the install folder');
  }

  const names = Object.keys(entries ? describe(entries) : manifest);
  const blobs = [];
  for (const name of names) {
    const handle = await (await dir.getFileHandle(opfsName(name))).createSyncAccessHandle();
    blobs.push({ name, data: { size: handle.getSize(), handle } });
  }
  log(`opfs: ${blobs.length} sync access handles open`);
  return blobs;
}

// Checks the copy of an earlier visit, on the page or in a Worker. A browser can evict the origin's
// storage when it is not persistent, and it can remove only a part of it.
// Returns { state: 'none' | 'complete' | 'damaged', missing: [names], size: bytes }.
export async function checkCopy() {
  let dir;
  try {
    dir = await (await navigator.storage.getDirectory()).getDirectoryHandle('tron2');
  } catch {
    return { state: 'none', missing: [], size: 0 };
  }
  const manifest = await readManifest(dir);
  if (!manifest) return { state: 'none', missing: [], size: 0 };
  const missing = [];
  let size = 0;
  for (const [name, info] of Object.entries(manifest)) {
    try {
      const file = await (await dir.getFileHandle(opfsName(name))).getFile();
      if (file.size !== info.size) missing.push(name);
      size += file.size;
    } catch {
      missing.push(name);
    }
  }
  return { state: missing.length ? 'damaged' : 'complete', missing, size };
}

export async function removeCopy() {
  const root = await navigator.storage.getDirectory();
  await root.removeEntry('tron2', { recursive: true });
}

// Replaces WORKERFS reads with block reads through a cache.
export function makeCachedRead({ blockSize = 256 * 1024, cacheBlocks = 256 } = {}) {
  const cache = new Map();
  let fileReader = null;
  const stats = { reads: 0, blockReads: 0, opens: new Map() };

  function load(contents, index) {
    const start = index * blockSize;
    const end = Math.min(contents.size, start + blockSize);
    if (contents.handle) {
      const data = new Uint8Array(end - start);
      contents.handle.read(data, { at: start });
      return data;
    }
    fileReader ??= new FileReaderSync();
    return new Uint8Array(fileReader.readAsArrayBuffer(contents.slice(start, end)));
  }

  function block(contents, index) {
    let blocks = cache.get(contents);
    if (!blocks) cache.set(contents, (blocks = new Map()));
    let data = blocks.get(index);
    if (data) {
      blocks.delete(index);
      blocks.set(index, data);
      return data;
    }
    data = load(contents, index);
    stats.blockReads++;
    blocks.set(index, data);
    let total = 0;
    for (const b of cache.values()) total += b.size;
    if (total > cacheBlocks) {
      for (const b of cache.values()) {
        if (b.size > 0) { b.delete(b.keys().next().value); break; }
      }
    }
    return data;
  }

  function read(stream, buffer, offset, length, position) {
    const contents = stream.node.contents;
    if (position >= contents.size) return 0;
    const end = Math.min(contents.size, position + length);
    stats.reads++;
    let done = 0;
    for (let pos = position; pos < end;) {
      const index = Math.floor(pos / blockSize);
      const data = block(contents, index);
      const from = pos - index * blockSize;
      const n = Math.min(end - pos, data.length - from);
      buffer.set(data.subarray(from, from + n), offset + done);
      done += n;
      pos += n;
    }
    return done;
  }

  return { read, stats };
}

// Player data. The run dir links Profiles and Save to /persist, and copies the files below there after
// each write, because a file that does not exist yet cannot be a link.
export const PERSISTENT_FILES = ['LithTech.reg.json', 'autoexec.cfg', 'display.cfg'];
export const PERSISTENT_DIRS = ['Profiles', 'Save'];

// The Worker never writes IndexedDB. A Worker sync (IDBFS syncfs) could delete a save that the page wrote
// during the sync, and it reports success after a failed write.
export function mountPersistent(Module, log, onLoaded) {
  const { FS, IDBFS } = Module;
  FS.mkdir('/persist');
  FS.mount(IDBFS, { autoPersist: false }, '/persist');
  log('persist: the Worker loads the player data once; the page writes each change');
  Module.addRunDependency('persist');
  FS.syncfs(true, (err) => {
    if (err) log(`persist: load failed (${err}), the player data starts empty`);
    else log(`persist: loaded ${FS.readdir('/persist').filter((n) => n[0] !== '.').join(' ') || '(empty)'}`);
    try {
      onLoaded();
    } finally {
      Module.removeRunDependency('persist');
    }
  });
}

// Copies the persistent files of the run dir to /persist when a write closes them. Each file that a
// write closes under /persist also goes to mirror(), with its parent folders: the page writes it to
// IndexedDB at once, because a level load can block the Worker's own sync for many seconds.
export function copyThroughOnClose(FS, runDir, mirror) {
  const tracked = new Set(PERSISTENT_FILES.map((n) => `${runDir}/${n}`));
  const close = FS.close;
  FS.close = (stream) => {
    const path = stream.path;
    const written = (stream.flags & 3) !== 0;
    close(stream);
    if (!written) return;
    if (tracked.has(path)) {
      FS.writeFile(`/persist/${path.slice(runDir.length + 1)}`, FS.readFile(path));
      return;
    }
    const real = FS.getPath(stream.node);
    if (mirror && real.startsWith('/persist/')) mirror(persistEntries(FS, real), []);
  };
  if (!mirror) return;
  // The page also removes what the engine removes, so a stale save file cannot come back after a close.
  const realPath = (path) => `${FS.getPath(FS.lookupPath(path, { parent: true }).node)}/${path.slice(path.lastIndexOf('/') + 1)}`;
  for (const name of ['unlink', 'rmdir']) {
    const original = FS[name];
    FS[name] = (path) => {
      const real = realPath(path);
      original(path);
      if (real.startsWith('/persist/')) mirror([], [real]);
    };
  }
  // An empty folder counts too: the engine refuses to load a save whose Working folder is missing.
  const mkdir = FS.mkdir;
  FS.mkdir = (path, mode) => {
    const node = mkdir(path, mode);
    const real = FS.getPath(node);
    if (real.startsWith('/persist/')) mirror(folderEntries(FS, `${real}/`), []);
    return node;
  };
  const rename = FS.rename;
  FS.rename = (from, to) => {
    const realFrom = realPath(from);
    rename(from, to);
    const realTo = FS.getPath(FS.lookupPath(to).node);
    if (!realFrom.startsWith('/persist/') && !realTo.startsWith('/persist/')) return;
    // The page removes the old path and everything below it, then writes the new tree.
    mirror(realTo.startsWith('/persist/') ? treeEntries(FS, realTo) : [], realFrom.startsWith('/persist/') ? [realFrom] : []);
  };
}

// The entries of a path below /persist, of its folders, and of everything below it.
function treeEntries(FS, path) {
  if (FS.isFile(FS.stat(path).mode)) return persistEntries(FS, path);
  const entries = folderEntries(FS, `${path}/`);
  const walk = (dir) => {
    for (const name of FS.readdir(dir)) {
      if (name === '.' || name === '..') continue;
      const child = `${dir}/${name}`;
      const stat = FS.stat(child);
      if (FS.isDir(stat.mode)) {
        entries.push({ path: child, entry: { timestamp: stat.mtime, mode: stat.mode } });
        walk(child);
      } else entries.push({ path: child, entry: { timestamp: stat.mtime, mode: stat.mode, contents: FS.readFile(child) } });
    }
  };
  walk(path);
  return entries;
}

const fnv1a = (bytes) => {
  let h = 0x811c9dc5;
  for (let i = 0; i < bytes.length; i++) h = Math.imul(h ^ bytes[i], 0x01000193) >>> 0;
  return h;
};

// Test hook: what the Worker holds under /persist, to compare with IndexedDB (comparePersist).
export function listPersist(FS) {
  return treeEntries(FS, '/persist').filter((e) => e.path !== '/persist').map(({ path, entry }) => ({
    path, dir: !entry.contents, size: entry.contents?.length ?? 0, hash: entry.contents ? fnv1a(entry.contents) : 0,
  }));
}

export async function comparePersist(list, log) {
  const db = await openPersistDb();
  const [keys, values] = await new Promise((resolve, reject) => {
    const store = db.transaction(['FILE_DATA'], 'readonly').objectStore('FILE_DATA');
    const k = store.getAllKeys();
    const v = store.getAll();
    v.onsuccess = () => resolve([k.result, v.result]);
    v.onerror = () => reject(v.error);
  });
  const stored = new Map(keys.map((key, i) => [key, values[i]]));
  const problems = [];
  for (const e of list) {
    const s = stored.get(e.path);
    if (!s) problems.push(`missing in IndexedDB: ${e.path}`);
    else if (e.dir !== !s.contents) problems.push(`file or folder differs: ${e.path}`);
    else if (!e.dir && (s.contents.length !== e.size || fnv1a(s.contents) !== e.hash)) problems.push(`contents differ: ${e.path}`);
    stored.delete(e.path);
  }
  for (const key of stored.keys()) problems.push(`only in IndexedDB: ${key}`);
  log(problems.length
    ? `persist check: ${problems.length} differences between the Worker and IndexedDB: ${problems.slice(0, 20).join('; ')}`
    : `persist check: the ${list.length} entries of the Worker and IndexedDB match`);
}

// The entries of the folders of a path below /persist, in the format of Emscripten's IDBFS.
function folderEntries(FS, path) {
  const entries = [];
  for (let dir = path.slice(0, path.lastIndexOf('/')); dir !== '/persist'; dir = dir.slice(0, dir.lastIndexOf('/'))) {
    const stat = FS.stat(dir);
    entries.unshift({ path: dir, entry: { timestamp: stat.mtime, mode: stat.mode } });
  }
  return entries;
}

// The entries of a file and of its folders.
function persistEntries(FS, path) {
  const entries = folderEntries(FS, path);
  const stat = FS.stat(path);
  entries.push({ path, entry: { timestamp: stat.mtime, mode: stat.mode, contents: FS.readFile(path) } });
  return entries;
}

// Page side of the mirror: writes IDBFS entries into the database of the /persist mount. The page is
// not blocked by the engine, so the write ends in milliseconds; a tab closed after it loses nothing.
let persistDb = null;
function openPersistDb() {
  persistDb ??= new Promise((resolve, reject) => {
    const req = indexedDB.open('/persist', 21);
    req.onupgradeneeded = () => {
      const store = req.result.objectStoreNames.contains('FILE_DATA')
        ? req.transaction.objectStore('FILE_DATA')
        : req.result.createObjectStore('FILE_DATA');
      if (!store.indexNames.contains('timestamp')) store.createIndex('timestamp', 'timestamp', { unique: false });
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
  return persistDb;
}

export function writePersistEntries(entries, removed, log) {
  const t0 = performance.now();
  const last = entries[entries.length - 1];
  const wrote = !last ? '' : last.entry.contents ? `wrote ${last.path} (${last.entry.contents.length} bytes)` : `made the folder ${last.path}`;
  const what = [removed.length ? `removed ${removed.join(' ')}` : '', wrote, entries.length > 1 && removed.length ? `(${entries.length} entries)` : ''].filter(Boolean).join(', ');
  return openPersistDb().then((db) => new Promise((resolve, reject) => {
    const tx = db.transaction(['FILE_DATA'], 'readwrite');
    const store = tx.objectStore('FILE_DATA');
    for (const path of removed) {
      store.delete(path);
      store.delete(IDBKeyRange.bound(`${path}/`, `${path}/\uffff`));
    }
    for (const { path, entry } of entries) store.put(entry, path);
    tx.oncomplete = () => {
      log(`persist: page ${what} in ${(performance.now() - t0).toFixed(1)} ms`);
      resolve();
    };
    tx.onerror = tx.onabort = () => reject(tx.error);
  })).catch((e) => log(`persist: ERROR the page could not do "${what}" (${e}); this change is not saved`));
}
