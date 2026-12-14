// Streams each file into tron2/ with a sync access handle, closes every handle, then writes the manifest.
self.onmessage = async ({ data: names }) => {
  const root = await navigator.storage.getDirectory();
  const dir = await root.getDirectoryHandle('tron2', { create: true });
  const manifest = {};
  const t0 = performance.now();
  let total = 0;
  for (const name of names) {
    const response = await fetch(`/dev-game/${name}`);
    if (!response.ok) throw new Error(`${name}: HTTP ${response.status}`);
    const h = await (await dir.getFileHandle(encodeURIComponent(name), { create: true })).createSyncAccessHandle();
    h.truncate(0);
    let at = 0;
    for await (const chunk of response.body) at += h.write(chunk, { at });
    h.flush();
    h.close();
    manifest[name] = { size: at, lastModified: Number(response.headers.get('X-Last-Modified')) };
    total += at;
  }
  const mh = await (await dir.getFileHandle('manifest.json', { create: true })).createSyncAccessHandle();
  const bytes = new TextEncoder().encode(JSON.stringify(manifest));
  mh.truncate(0);
  mh.write(bytes, { at: 0 });
  mh.flush();
  mh.close();
  const s = (performance.now() - t0) / 1000;
  self.postMessage(`seeded ${names.length} files, ${(total / 1e6).toFixed(0)} MB in ${s.toFixed(1)} s`);
};
