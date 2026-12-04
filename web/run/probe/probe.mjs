// Checks, without a user gesture, what the web build needs from a browser, and posts the result to the
// probe server (web/run/probe-host.mjs). ?quota=<MB> also writes that much into OPFS from a Worker,
// then removes it.
const result = { userAgent: navigator.userAgent, page: {} };
const p = result.page;
p.crossOriginIsolated = self.crossOriginIsolated;
p.sharedArrayBuffer = typeof SharedArrayBuffer === 'function';
p.atomicsWait = typeof Atomics?.wait === 'function';
p.offscreenCanvas = typeof OffscreenCanvas === 'function';
p.transferControlToOffscreen = typeof HTMLCanvasElement.prototype.transferControlToOffscreen === 'function';
const gl = document.createElement('canvas').getContext('webgl2');
p.webgl2OnPage = !!gl;
p.s3tcOnPage = !!gl?.getExtension('WEBGL_compressed_texture_s3tc');
const dbg = gl?.getExtension('WEBGL_debug_renderer_info');
p.gpu = dbg ? gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) : null;
p.pointerLock = typeof Element.prototype.requestPointerLock === 'function';
p.keyboardLock = typeof navigator.keyboard?.lock === 'function';
p.fullscreen = typeof Element.prototype.requestFullscreen === 'function';
p.webkitdirectory = 'webkitdirectory' in document.createElement('input');
p.audioContext = typeof AudioContext === 'function';
p.audioListenerParams = p.audioContext ? 'positionX' in new AudioContext().listener : null;
p.storagePersist = typeof navigator.storage?.persist === 'function';
p.persisted = await navigator.storage?.persisted?.().catch((e) => `error ${e.name}`);
const est = await navigator.storage?.estimate?.().catch(() => null);
p.quotaMB = est ? Math.round(est.quota / 1e6) : null;
p.usageMB = est ? Math.round(est.usage / 1e6) : null;
p.opfsOnPage = await navigator.storage.getDirectory().then(() => true, (e) => `${e.name}: ${e.message}`);

const quotaMB = Number(new URLSearchParams(location.search).get('quota') || 0);
const worker = new Worker(new URL('probe-worker.mjs', import.meta.url), { type: 'module' });
result.worker = await new Promise((resolve) => {
  worker.onmessage = ({ data }) => resolve(data);
  worker.onerror = (e) => resolve({ error: e.message });
  const canvas = p.transferControlToOffscreen ? document.createElement('canvas').transferControlToOffscreen() : null;
  worker.postMessage({ canvas, quotaMB }, canvas ? [canvas] : []);
});
document.getElementById('out').textContent = JSON.stringify(result, null, 2);
await fetch('/probe-result', { method: 'POST', body: JSON.stringify(result) });
