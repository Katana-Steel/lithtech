// Boots the web build in Safari on this Mac, which no script can drive through the folder picker.
//   node safari-host.mjs <build export dir> <retail dir> <seconds> <log file> [page query]
//   PAGE_PORT=<port> node safari-host.mjs --cleanup
// - serves the build, the page and, for the dev seed only, the 11 retail files that the engine needs,
//   on 127.0.0.1;
// - opens Safari in the background on web/run/dev/seed.html, which copies them into OPFS and then
//   opens the game page with ?autostart&logpost;
// - writes what the pages post to /log; at the end its /log answer sends the game tab to the cleanup
//   page, which removes the OPFS copy and the player data. That tab stays open on the cleanup page.
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { serve } from './serve.mjs';
import { RETAIL_REZ } from './rundir.mjs';

const [buildDir, gameDir, seconds, logFile, pageQuery = ''] = process.argv.slice(2);
const here = path.dirname(new URL(import.meta.url).pathname);
const SEED = [...RETAIL_REZ, 'autoexec.cfg', 'Profiles/Default.prf'];
const lines = [];
const record = (line) => { lines.push(line); console.log(line); };
let cleaned = null;
let leaving = false;

const { server, origin } = await serve({ '/build/': buildDir, '/run/': here, '/dev/': path.join(here, 'dev'), '/': path.join(here, 'browser') },
  Number(process.env.PAGE_PORT || 38780));
server.prependListener('request', (req, res) => {
  const headers = { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp',
    'Cross-Origin-Resource-Policy': 'same-origin', 'Cache-Control': 'no-store' };
  if (req.method === 'POST' && req.url === '/log') {
    let body = '';
    req.on('data', (c) => { body += c; });
    req.on('end', () => {
      for (const line of body.split('\n').filter(Boolean)) {
        record(line);
        if (line === 'seed: done') cleaned?.();
      }
    });
    req.dontServe = true;
    res.writeHead(200, { ...headers, 'Content-Type': 'text/plain' }).end(leaving ? 'leave' : '');
    return;
  }
  if (req.url === '/dev-game/list.json') {
    req.dontServe = true;
    res.writeHead(200, { ...headers, 'Content-Type': 'application/json' }).end(JSON.stringify(SEED));
    return;
  }
  const name = req.url.startsWith('/dev-game/') ? decodeURIComponent(req.url.slice('/dev-game/'.length)) : null;
  if (name !== null) {
    req.dontServe = true;
    if (!SEED.includes(name)) { res.writeHead(404, headers).end(); return; }
    const file = path.join(gameDir, name);
    const stat = fs.statSync(file);
    res.writeHead(200, { ...headers, 'Content-Length': stat.size, 'X-Last-Modified': String(Math.round(stat.mtimeMs)) });
    fs.createReadStream(file).pipe(res);
  }
});

// --cleanup as the build dir: only remove the copy and the player data of this origin, for example
// after the owner closed a game tab that held the handles.
if (buildDir === '--cleanup') {
  execFileSync('open', ['-g', '-a', 'Safari', `${origin}/dev/seed.html?remove`]);
  await Promise.race([new Promise((r) => { cleaned = r; }), new Promise((r) => setTimeout(r, 30000))]);
  record(cleaned && lines.some((l) => l === 'seed: done') ? 'safari-host: cleanup done' : 'safari-host: no answer from the cleanup page');
  server.close();
  process.exit(0);
}

const next = `/index.html?autostart&logpost${pageQuery ? `&${pageQuery}` : ''}`;
record(`safari-host: ${origin}, Safari ${execFileSync('defaults', ['read', '/Applications/Safari.app/Contents/Info.plist', 'CFBundleShortVersionString']).toString().trim()}`);
execFileSync('open', ['-g', '-a', 'Safari', `${origin}/dev/seed.html?next=${encodeURIComponent(next)}`]);
await new Promise((r) => setTimeout(r, Number(seconds) * 1000));

record('safari-host: cleaning up');
leaving = true;
await Promise.race([new Promise((r) => { cleaned = r; }), new Promise((r) => setTimeout(r, 60000))]);
fs.writeFileSync(logFile, `${lines.join('\n')}\n`);
server.close();
process.exit(0);
