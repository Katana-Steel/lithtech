// Serves the browser probe (web/run/probe/) on 127.0.0.1 with COOP and COEP, opens it in a macOS
// browser in the background, prints the result that the page posts, and exits.
//   node probe-host.mjs <Safari|Google Chrome|Firefox> [quota MB]
import { execFileSync } from 'node:child_process';
import path from 'node:path';
import { serve } from './serve.mjs';

const [app = 'Safari', quota = '0'] = process.argv.slice(2);
const here = path.dirname(new URL(import.meta.url).pathname);
const { server, origin } = await serve({ '/': path.join(here, 'probe') }, Number(process.env.PAGE_PORT || 38779));
server.prependListener('request', (req, res) => {
  if (req.method !== 'POST' || req.url !== '/probe-result') return;
  let body = '';
  req.on('data', (c) => { body += c; });
  req.on('end', () => {
    console.log(JSON.stringify(JSON.parse(body), null, 2));
    if (!res.headersSent) res.writeHead(204).end();
    server.close();
    process.exit(0);
  });
});
execFileSync('open', ['-g', '-a', app, `${origin}/index.html?quota=${quota}`]);
setTimeout(() => { console.log('no result within 300 s'); process.exit(1); }, 300000);
