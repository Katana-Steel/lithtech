// Boots the engine in Chromium, in a Worker, runs a scenario and checks the log.
//   node boot-browser.mjs <build dir> <retail dir> <seconds> <log file> [scenario] [shots dir]
// A scenario (scenarios.mjs) is a list of steps: wait for a log line, press keys, click, take a screenshot.
// Environment:
//   PLAYWRIGHT_DIR   folder that holds node_modules/playwright (default /opt/pw/, the Docker image)
//   BROWSER_CDP      path of a Chrome binary: start it headed in the background (macOS `open -g`, so it
//                    does not take the focus) with BROWSER_PROFILE, and connect over CDP;
//                    HOST_WINDOW=<w>,<h> sets its window size (default 1100,900)
//   BROWSER_FIREFOX  1: the installed Firefox over WebDriver BiDi (Playwright channel moz-firefox), with
//                    BROWSER_PROFILE; HEADLESS=1 hides its window
import { createRequire } from 'node:module';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { serve } from './serve.mjs';
import { SCENARIOS } from './scenarios.mjs';

const { chromium, firefox } = createRequire(process.env.PLAYWRIGHT_DIR || '/opt/pw/')('playwright');
const [buildDir, gameDir, seconds, logFile, scenarioName = 'boot', shotsDir = path.dirname(logFile)] = process.argv.slice(2);
const here = path.dirname(new URL(import.meta.url).pathname);
const scenario = SCENARIOS[scenarioName];
if (!scenario) throw new Error(`unknown scenario ${scenarioName}: ${Object.keys(SCENARIOS).join(', ')}`);

const { server, origin } = await serve({ '/build/': buildDir, '/run/': here, '/': path.join(here, 'browser') }, Number(process.env.PAGE_PORT || 0));
// The page sends the output capture of ?audiocapture=<s> (audio.mjs) here.
server.prependListener('request', (req, res) => {
  if (req.method !== 'POST' || req.url !== '/capture') return;
  req.dontServe = true;
  const parts = [];
  req.on('data', (d) => parts.push(d));
  req.on('end', () => {
    fs.mkdirSync(shotsDir, { recursive: true });
    fs.writeFileSync(path.join(shotsDir, 'audio-capture.wav'), Buffer.concat(parts));
    console.log(`harness: wrote ${path.join(shotsDir, 'audio-capture.wav')}`);
    res.writeHead(204).end();
  });
});
const userDataDir = process.env.BROWSER_PROFILE || '';
// A scenario with noAutoplay keeps Chrome's default policy: Web Audio waits for a user gesture.
const launchArgs = [...(scenario.noAutoplay ? [] : ['--autoplay-policy=no-user-gesture-required']),
  ...(process.env.CHROMIUM_ARGS || '').split(' ').filter(Boolean)];

// A background window is occluded, and Chrome then slows its frames. These flags keep the frame rate real.
// The headed Chrome plays on the Mac speakers, so it is muted unless HOST_AUDIO=1. Web Audio still runs.
const HEADED_ARGS = ['--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding',
  '--disable-background-timer-throttling', '--no-first-run', '--no-default-browser-check',
  ...(process.env.HOST_AUDIO === '1' ? [] : ['--mute-audio'])];

async function connectBackgroundChrome(binary) {
  if (!userDataDir) throw new Error('BROWSER_CDP needs BROWSER_PROFILE');
  const port = Number(process.env.CDP_PORT || 39222);
  const app = binary.replace(/\/Contents\/MacOS\/.*$/, '');
  console.log(process.env.HOST_AUDIO === '1' ? 'harness: HOST_AUDIO=1, the page sound is on' : 'harness: Chrome starts with --mute-audio');
  execFileSync('open', ['-g', '-n', '-a', app, '--args', `--remote-debugging-port=${port}`, `--user-data-dir=${userDataDir}`,
    `--window-size=${process.env.HOST_WINDOW || '1100,900'}`, ...HEADED_ARGS, ...launchArgs, 'about:blank']);
  for (let i = 0; i < 100; i++) {
    try {
      const browser = await chromium.connectOverCDP(`http://127.0.0.1:${port}`);
      return browser.contexts()[0];
    } catch {
      await new Promise((r) => setTimeout(r, 200));
    }
  }
  throw new Error(`no CDP answer on port ${port}`);
}

// CPU profile of the engine Worker for ms milliseconds, over the browser's CDP endpoint (BROWSER_CDP only).
// Playwright gives no CDP session for a Worker, so this attaches to the Worker target directly.
async function browserCdp(onEvent = () => {}) {
  const port = Number(process.env.CDP_PORT || 39222);
  const { webSocketDebuggerUrl } = await (await fetch(`http://127.0.0.1:${port}/json/version`)).json();
  const ws = new WebSocket(webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let id = 0;
  const pending = new Map();
  ws.onmessage = ({ data }) => {
    const m = JSON.parse(data);
    if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); } else if (m.method) onEvent(m);
  };
  const send = (method, params = {}, sessionId) => new Promise((r) => {
    pending.set(++id, r);
    ws.send(JSON.stringify({ id, method, params, ...(sessionId ? { sessionId } : {}) }));
  });
  return { ws, send };
}

async function profileWorker(ms, top = 40) {
  const { ws, send } = await browserCdp();
  const { result: { targetInfos } } = await send('Target.getTargets');
  const target = targetInfos.find((t) => t.type === 'worker' && t.url.includes('engine-worker'));
  if (!target) throw new Error('no engine worker target');
  const { result: { sessionId } } = await send('Target.attachToTarget', { targetId: target.targetId, flatten: true });
  await send('Profiler.enable', {}, sessionId);
  await send('Profiler.setSamplingInterval', { interval: 200 }, sessionId);
  await send('Profiler.start', {}, sessionId);
  await new Promise((r) => setTimeout(r, ms));
  const { result: { profile } } = await send('Profiler.stop', {}, sessionId);
  ws.close();
  // Self time per function name, from the sample counts.
  const byId = new Map(profile.nodes.map((n) => [n.id, n]));
  const counts = new Map();
  for (const s of profile.samples) counts.set(s, (counts.get(s) ?? 0) + 1);
  const self = new Map();
  for (const [nodeId, n] of counts) {
    const name = byId.get(nodeId).callFrame.functionName || '(anonymous)';
    self.set(name, (self.get(name) ?? 0) + n);
  }
  const total = profile.samples.length;
  record(`profile: ${total} samples over ${ms} ms in the engine Worker, self time:`);
  for (const [name, n] of [...self].sort((a, b) => b[1] - a[1]).slice(0, top)) {
    record(`profile: ${(100 * n / total).toFixed(1).padStart(5)}%  ${name}`);
  }
  return profile;
}

// Chrome trace of the whole browser for ms milliseconds (BROWSER_CDP only). Logs the busy time of each
// thread and the slowest event names of the GPU process, and writes the trace for chrome://tracing.
async function traceBrowser(ms, file, top = 25) {
  const events = [];
  let done;
  const finished = new Promise((r) => { done = r; });
  const { ws, send } = await browserCdp((m) => {
    if (m.method === 'Tracing.dataCollected') events.push(...m.params.value);
    if (m.method === 'Tracing.tracingComplete') done();
  });
  const categories = ['toplevel', 'gpu', 'gpu.angle', 'gpu.service', 'viz', 'cc', 'blink', 'v8',
    'disabled-by-default-gpu.service', 'disabled-by-default-devtools.timeline'];
  await send('Tracing.start', { transferMode: 'ReportEvents', traceConfig: { includedCategories: categories } });
  await new Promise((r) => setTimeout(r, ms));
  await send('Tracing.end');
  await finished;
  ws.close();
  fs.writeFileSync(file, JSON.stringify({ traceEvents: events }));
  const names = new Map();
  for (const e of events) {
    if (e.ph === 'M' && e.name === 'thread_name') names.set(`${e.pid}:${e.tid}`, e.args.name);
    if (e.ph === 'M' && e.name === 'process_name') names.set(`${e.pid}`, e.args.name);
  }
  // Busy time of a thread: the sum of its outermost complete events.
  const byThread = new Map();
  for (const e of events.filter((x) => x.ph === 'X' && x.dur).sort((a, b) => a.ts - b.ts)) {
    const key = `${e.pid}:${e.tid}`;
    const t = byThread.get(key) ?? { end: 0, busy: 0, byName: new Map() };
    if (e.ts >= t.end) { t.busy += e.dur; t.end = e.ts + e.dur; }
    t.byName.set(e.name, (t.byName.get(e.name) ?? 0) + e.dur);
    byThread.set(key, t);
  }
  record(`trace: ${events.length} events over ${ms} ms, busy time per thread:`);
  const threads = [...byThread].sort((a, b) => b[1].busy - a[1].busy).slice(0, 8);
  for (const [key, t] of threads) {
    const label = `${names.get(key.split(':')[0]) ?? '?'}/${names.get(key) ?? key}`;
    record(`trace: ${(100 * t.busy / 1000 / ms).toFixed(1).padStart(5)}%  ${label}`);
  }
  for (const [key, t] of threads.slice(0, 3)) {
    const label = `${names.get(key.split(':')[0]) ?? '?'}/${names.get(key) ?? key}`;
    for (const [name, us] of [...t.byName].sort((a, b) => b[1] - a[1]).slice(0, top)) {
      record(`trace: ${label} ${(us / 1000).toFixed(0).padStart(7)} ms  ${name}`);
    }
  }
}

// CPU time per frame of each browser process type, over `windows` frame loop reports (BROWSER_CDP only).
// A software renderer runs in the GPU process. Its CPU time per frame still grows with the load of the
// machine (contended worker threads), so compare runs made at the same time.
async function cpuPerFrame(windows) {
  const { ws, send } = await browserCdp();
  const sample = async () => {
    const { result } = await send('SystemInfo.getProcessInfo');
    const byType = {};
    for (const p of result.processInfo) byType[p.type] = (byType[p.type] ?? 0) + p.cpuTime;
    return byType;
  };
  const frameCount = (line) => Number(/frame loop: (\d+) frames/.exec(line)[1]);
  let line = await waitFor(/frame loop: \d+ frames/, 30000, lines.length);
  let before = await sample();
  for (let i = 0; i < windows; i++) {
    const next = await waitFor(/frame loop: \d+ frames/, 30000, lines.length);
    const after = await sample();
    const frames = frameCount(next) - frameCount(line);
    const parts = Object.keys(after).sort().map((t) => `${t} ${(1000 * (after[t] - (before[t] ?? 0)) / frames).toFixed(1)}`);
    record(`cpu: ${frames} frames, CPU ms per frame: ${parts.join(', ')}`);
    line = next;
    before = after;
  }
  ws.close();
}

let context;
if (process.env.BROWSER_FIREFOX) {
  context = await firefox.launchPersistentContext(userDataDir, {
    channel: 'moz-firefox', headless: process.env.HEADLESS === '1', viewport: { width: 1100, height: 900 },
    // FIREFOX_PREFS: more prefs as JSON, for example the test answer of the storage prompt.
    // media.volume_scale 0 mutes the page, as --mute-audio does in Chrome, unless HOST_AUDIO=1.
    firefoxUserPrefs: { 'media.autoplay.default': 0, ...(process.env.HOST_AUDIO === '1' ? {} : { 'media.volume_scale': '0.0' }),
      ...JSON.parse(process.env.FIREFOX_PREFS ?? '{}') },
  });
} else if (process.env.BROWSER_CDP) context = await connectBackgroundChrome(process.env.BROWSER_CDP);
else if (userDataDir) context = await chromium.launchPersistentContext(userDataDir, { headless: true, args: launchArgs, viewport: { width: 1100, height: 900 } });
else context = await (await chromium.launch({ headless: true, args: launchArgs })).newContext({ viewport: { width: 1100, height: 900 } });
const page = context.pages()[0] ?? await context.newPage();
const lines = [];
const waiters = [];
const record = (s) => {
  lines.push(s);
  console.log(s);
  for (const w of [...waiters]) if (w.re.test(s)) { waiters.splice(waiters.indexOf(w), 1); w.resolve(s); }
  if (/screen: ScreenPostload$/.test(s) && !scenario.holdPostload) pressPostloadKey();
};
// Retail Tron starts a single player level only after a key on the post-load screen. The harness presses Space,
// as the native test bot does. A scenario with holdPostload: true presses no key.
function pressPostloadKey() {
  setTimeout(() => {
    record('harness: post-load screen, pressing Space');
    page.keyboard.press('Space').catch(() => {});
  }, 1000);
}
page.on('console', (m) => record(m.text()));
page.on('pageerror', (e) => record(`pageerror: ${e.message}`));
page.on('crash', () => record('page crashed'));
page.on('close', () => record('harness: page closed'));
// A beforeunload prompt: log it and stay on the page.
page.on('dialog', (d) => { record(`harness: dialog ${d.type()} shown`); d.dismiss().catch(() => {}); });

// Resolves with the first log line (already seen after `from`, or future) that matches re.
function waitFor(re, timeoutMs, from = 0) {
  const seen = lines.slice(from).find((l) => re.test(l));
  if (seen) return Promise.resolve(seen);
  return new Promise((resolve, reject) => {
    const w = { re, resolve };
    waiters.push(w);
    setTimeout(() => {
      const i = waiters.indexOf(w);
      if (i >= 0) { waiters.splice(i, 1); reject(new Error(`timeout waiting for ${re}`)); }
    }, timeoutMs);
  });
}

record(`browser ${await page.evaluate(() => navigator.userAgent)}, ${origin}, scenario ${scenarioName}`);
// PAGE_QUERY adds parameters to the scenario's query, for example `env=LT_GL_NO_UP_RING=1`.
const extraQuery = process.env.PAGE_QUERY ?? '';
// The startup movies add about 27 s to each boot; only the scenarios with movies: true play them.
const noMovies = scenario.movies ? '' : 'arg=%2BDisableMovies&arg=1';
const query = [scenario.query ?? '', noMovies, extraQuery].filter(Boolean).join('&').replace(/^[?&]?/, '?');
if (extraQuery) console.log(`harness: PAGE_QUERY adds ${extraQuery}`);
// NET_THROTTLE=<download kbit/s>,<latency ms>: Chrome's DevTools network throttling, set before the page loads.
if (process.env.NET_THROTTLE) {
  const [kbps, latency] = process.env.NET_THROTTLE.split(',').map(Number);
  const cdp = await context.newCDPSession(page);
  await cdp.send('Network.enable');
  await cdp.send('Network.emulateNetworkConditions', { offline: false, latency, downloadThroughput: kbps * 125, uploadThroughput: kbps * 125 });
  console.log(`harness: network throttled to ${kbps} kbit/s with ${latency} ms latency`);
}
await page.goto(`${origin}/index.html${query === '?' ? '' : query}`);
if (scenario.before) for (const step of scenario.before) await page.waitForTimeout(step.wait ?? 0).then(() => step.pageShot && page.screenshot({ path: path.join(shotsDir, `${step.pageShot}.png`) }));
// WebDriver BiDi has no folder upload: pick the top-level files on a plain file input instead.
async function pickGameFiles() {
  if (!process.env.BROWSER_FIREFOX) return page.setInputFiles('#dir', gameDir);
  await page.evaluate(() => document.getElementById('dir').removeAttribute('webkitdirectory'));
  const files = fs.readdirSync(gameDir).map((n) => path.join(gameDir, n)).filter((f) => fs.statSync(f).isFile());
  files.push(path.join(gameDir, 'Profiles', 'Default.prf'));
  return page.setInputFiles('#dir', files);
}
if (!scenario.noPick) await pickGameFiles();

const results = [];
const t0 = Date.now();
const canvasPoint = async (fx, fy) => {
  const box = await page.locator('#screen').boundingBox();
  return [box.x + fx * box.width, box.y + fy * box.height];
};
let mark = 0;
for (const step of scenario.steps) {
  const label = JSON.stringify(step, (k, v) => (v instanceof RegExp ? v.toString() : v));
  try {
    if (step.mark) mark = lines.length;
    if (step.waitFor) await waitFor(step.waitFor, step.timeout ?? 60000, step.since === 'mark' ? mark : 0);
    if (step.wait) await page.waitForTimeout(step.wait);
    if (lines.includes('page crashed')) throw new Error('page crashed');
    if (step.press) for (const key of [].concat(step.press)) { await page.keyboard.press(key); await page.waitForTimeout(step.gap ?? 150); }
    if (step.type) await page.keyboard.type(step.type, { delay: 80 });
    // Opens the menu item that leads to step.menu (a screen name). The items before it change with the
    // player data (Continue shows only with a save), so this tries Down x k, Enter, and goes back with
    // Escape from a wrong screen. A menu selects its first item again after Escape. If Enter opens no
    // screen, Up x k goes back to the first item.
    if (step.menu) {
      const target = new RegExp(`screen: ${step.menu}$`);
      let reached = false;
      for (let k = 0; k < 8 && !reached; k++) {
        const from = lines.length;
        for (let i = 0; i < k; i++) { await page.keyboard.press('ArrowDown'); await page.waitForTimeout(200); }
        await page.keyboard.press('Enter');
        const line = await waitFor(/screen: \w+$/, 4000, from).catch(() => null);
        if (line && target.test(line)) { record(`harness: menu ${step.menu} after ${k} Down`); reached = true; break; }
        if (line && /screen: ScreenPreload$/.test(line)) throw new Error(`menu: item ${k} started a game on the way to ${step.menu}`);
        if (!line) {
          for (let i = 0; i < k; i++) { await page.keyboard.press('ArrowUp'); await page.waitForTimeout(200); }
          continue;
        }
        const back = lines.length;
        await page.keyboard.press('Escape');
        await waitFor(/screen: \w+$/, 4000, back).catch(() => null);
        await page.waitForTimeout(600);
      }
      if (!reached) throw new Error(`menu: no item leads to ${step.menu}`);
    }
    if (step.down) await page.keyboard.down(step.down);
    if (step.up) await page.keyboard.up(step.up);
    if (step.move) { const [x, y] = await canvasPoint(...step.move); await page.mouse.move(x, y, { steps: 5 }); }
    if (step.click) {
      const [x, y] = await canvasPoint(...step.click);
      await page.mouse.move(x, y, { steps: 5 });
      await page.waitForTimeout(100);
      await page.mouse.down();
      await page.waitForTimeout(step.hold ?? 80);
      await page.mouse.up();
    }
    if (step.clickOverlay) await page.click('#overlay');
    if (step.clickSelector) await page.click(step.clickSelector);
    if (step.reload) await page.reload();
    // Closes the tab as the browser does after the player confirms: no prompt, the Worker dies with it.
    if (step.closePage) { record('harness: closing the page'); await page.close({ runBeforeUnload: false }); }
    if (step.pick) await pickGameFiles();
    if (step.chooseFolder) {
      // A trusted click on the folder button, as a player does; Playwright answers the file chooser.
      const [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.click('#choose')]);
      await chooser.setFiles(gameDir);
    }
    if (step.front) await page.bringToFront();
    if (step.profile) {
      const profile = await profileWorker(step.profile);
      fs.writeFileSync(path.join(shotsDir, 'worker.cpuprofile'), JSON.stringify(profile));
    }
    if (step.cpu) await cpuPerFrame(step.cpu);
    if (step.trace) await traceBrowser(step.trace, path.join(shotsDir, 'browser.trace.json'));
    if (step.exec) record(`harness: exec ${step.exec.join(' ')}: ${execFileSync(step.exec[0], step.exec.slice(1)).toString().trim()}`);
    if (step.eval) {
      const value = await page.evaluate(step.eval);
      if (value !== undefined) record(`harness: eval ${JSON.stringify(value)}`);
    }
    if (step.pageShot) {
      fs.mkdirSync(shotsDir, { recursive: true });
      await page.screenshot({ path: path.join(shotsDir, `${step.pageShot}.png`) });
      record(`harness: screenshot ${step.pageShot}.png`);
    }
    if (step.shot) {
      fs.mkdirSync(shotsDir, { recursive: true });
      await page.locator('#stage').screenshot({ path: path.join(shotsDir, `${step.shot}.png`) });
      record(`harness: screenshot ${step.shot}.png`);
    }
    results.push({ step: label, ok: true });
  } catch (e) {
    record(`harness: step failed ${label}: ${e.message}`);
    results.push({ step: label, ok: false, error: e.message });
    if (!step.optional) break;
  }
}
const remaining = Number(seconds) * 1000 - (Date.now() - t0);
if (remaining > 0 && scenario.runFull) await page.waitForTimeout(remaining).catch((e) => record(`harness: ${e.message}`));

fs.writeFileSync(logFile, `${lines.join('\n')}\n`);
if (process.env.BROWSER_CDP) {
  // close() only disconnects from a browser that connectOverCDP found, so ask Chrome to quit.
  const cdp = await context.browser().newBrowserCDPSession();
  await cdp.send('Browser.close').catch(() => {});
}
else await context.close();
server.close();

const text = lines.join('\n');
const frameLines = [...text.matchAll(/frame loop: (\d+) frames, ([\d.]+) fps over the last [\d.]+ s, ([\d.]+) s since start/g)];
const lastFrame = frameLines.at(-1);
const checks = {
  crossOriginIsolated: text.includes('crossOriginIsolated=true'),
  steps: results.every((r) => r.ok),
  noCrash: !/engine aborted|engine failed|pageerror|page crashed|worker error/.test(text),
  ...(scenario.checks ? scenario.checks(text, lastFrame) : {}),
};
console.log(JSON.stringify({ scenario: scenarioName, checks, frames: lastFrame?.[1], fps: lastFrame?.[2], seconds: lastFrame?.[3] }));
process.exit(Object.values(checks).every(Boolean) ? 0 : 1);
