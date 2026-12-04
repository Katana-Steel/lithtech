// Worker side of the probe: WebGL 2 on a transferred OffscreenCanvas, OPFS sync access handles, and an
// optional quota write.
self.onmessage = async ({ data: { canvas, quotaMB } }) => {
  const r = {};
  const gl = canvas?.getContext('webgl2') ?? null;
  r.webgl2OnTransferredCanvas = !!gl;
  r.webgl2OnNewOffscreenCanvas = typeof OffscreenCanvas === 'function' && !!new OffscreenCanvas(1, 1).getContext('webgl2');
  r.s3tc = !!gl?.getExtension('WEBGL_compressed_texture_s3tc');
  const dbg = gl?.getExtension('WEBGL_debug_renderer_info');
  r.gpu = dbg ? gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) : null;
  r.fileReaderSync = typeof FileReaderSync === 'function';
  r.requestAnimationFrame = typeof self.requestAnimationFrame === 'function';
  try {
    const root = await navigator.storage.getDirectory();
    const dir = await root.getDirectoryHandle('probe', { create: true });
    const h = await (await dir.getFileHandle('probe.bin', { create: true })).createSyncAccessHandle();
    r.syncAccessHandle = true;
    if (quotaMB) {
      const chunk = new Uint8Array(8 * 1024 * 1024).fill(7);
      const t0 = performance.now();
      let written = 0;
      try {
        while (written < quotaMB * 1e6) written += h.write(chunk, { at: written });
        h.flush();
        r.quotaWrite = `ok, ${Math.round(written / 1e6)} MB in ${((performance.now() - t0) / 1000).toFixed(1)} s`;
      } catch (e) {
        r.quotaWrite = `${e.name} after ${Math.round(written / 1e6)} MB: ${e.message}`;
      }
      const est = await navigator.storage.estimate();
      r.quotaAfterWriteMB = Math.round(est.quota / 1e6);
      r.usageAfterWriteMB = Math.round(est.usage / 1e6);
    }
    h.close();
    await root.removeEntry('probe', { recursive: true });
  } catch (e) {
    r.syncAccessHandle = `${e.name}: ${e.message}`;
  }
  self.postMessage(r);
};
