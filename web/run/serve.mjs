// Static server for the browser boot. It sends the headers that give crossOriginIsolated
// (SharedArrayBuffer): Cross-Origin-Opener-Policy and Cross-Origin-Embedder-Policy.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';

const TYPES = {
  '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript',
  '.json': 'application/json', '.wasm': 'application/wasm',
  // The side modules are wasm: compileStreaming needs this type.
  '.so': 'application/wasm', '.lto': 'application/wasm', '.fxd': 'application/wasm',
};

// Logs the encoding of each file once: a browser can skip br on plain http.
const logged = new Set();
function logEncoding(file, encoding, bytes) {
  if (logged.has(file)) return;
  logged.add(file);
  console.log(`serve: ${path.basename(file)} as ${encoding}, ${bytes} bytes`);
}

// mounts: { '/url-prefix/': '/directory/' }
export function serve(mounts, port = 0, host = '127.0.0.1') {
  const server = http.createServer((req, res) => {
    // A listener added before this one answered the request.
    if (req.dontServe) return;
    const url = new URL(req.url, 'http://x');
    const pathname = decodeURIComponent(url.pathname);
    const prefix = Object.keys(mounts).find((p) => pathname.startsWith(p));
    if (!prefix) { res.writeHead(404).end(); return; }
    const root = path.resolve(mounts[prefix]);
    let file = path.resolve(root, pathname.slice(prefix.length));
    if (file !== root && !file.startsWith(root + path.sep)) { res.writeHead(403).end(); return; }
    if (fs.existsSync(file) && fs.statSync(file).isDirectory()) file = path.join(file, 'index.html');
    if (!fs.existsSync(file)) { res.writeHead(404).end(); return; }
    const headers = {
      'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream',
      'Cross-Origin-Opener-Policy': 'same-origin',
      'Cross-Origin-Embedder-Policy': 'require-corp',
      'Cross-Origin-Resource-Policy': 'same-origin',
      'Cache-Control': 'no-store',
    };
    // A brotli copy that the build wrote (web/scripts/brotli.mjs), if it is not older than the file.
    const br = `${file}.br`;
    if (process.env.SERVE_NO_BR === '1' && fs.existsSync(br)) {
      logEncoding(file, 'identity (SERVE_NO_BR=1)', fs.statSync(file).size);
    } else if (fs.existsSync(br) && fs.statSync(br).mtimeMs < fs.statSync(file).mtimeMs) {
      logEncoding(file, 'identity (the brotli copy is older than the file)', fs.statSync(file).size);
    } else if (fs.existsSync(br)) {
      headers.Vary = 'Accept-Encoding';
      if (/\bbr\b/.test(req.headers['accept-encoding'] ?? '')) {
        headers['Content-Encoding'] = 'br';
        file = br;
        logEncoding(file, 'br', fs.statSync(br).size);
      } else {
        logEncoding(file, `identity (Accept-Encoding: ${req.headers['accept-encoding'] ?? 'none'})`, fs.statSync(file).size);
      }
    }
    res.writeHead(200, headers);
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((resolve) => server.listen(port, host, () =>
    resolve({ server, origin: `http://${host}:${server.address().port}` })));
}
