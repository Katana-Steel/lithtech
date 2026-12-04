import { createRequire } from "node:module";
const { chromium, firefox, webkit } = createRequire("/opt/pw/")("playwright");
import fs from 'node:fs';

export const ENGINES = { chromium, firefox, webkit };

const LAUNCH = {
  chromium: {
    args: ['--autoplay-policy=no-user-gesture-required', '--enable-unsafe-swiftshader',
      '--use-angle=swiftshader', '--ignore-gpu-blocklist'],
    // Chromium's own fake audio output starts at once; on PulseAudio it stalls about 1.5 s.
    env: { ...process.env, PULSE_SERVER: 'unix:/nonexistent' },
  },
  firefox: {
    firefoxUserPrefs: {
      'media.autoplay.default': 0,
      'media.autoplay.block-webaudio': false,
      'webgl.force-enabled': true,
    },
  },
  webkit: {},
};

// Persistent profile: a default context is ephemeral and can have a smaller quota.
export async function open(engine, { persistent = true, headless = true, profile } = {}) {
  const type = ENGINES[engine];
  const opts = { headless, ...LAUNCH[engine] };
  if (persistent) {
    const dir = profile || `/data/profiles/${engine}`;
    fs.mkdirSync(dir, { recursive: true });
    const context = await type.launchPersistentContext(dir, opts);
    return { context, version: context.browser()?.version() ?? '(persistent)', close: () => context.close() };
  }
  const browser = await type.launch(opts);
  const context = await browser.newContext();
  return { context, version: browser.version(), close: () => browser.close() };
}

export async function engineVersion(engine) {
  const b = await ENGINES[engine].launch(LAUNCH[engine]);
  const v = b.version();
  await b.close();
  return v;
}

export function pipeConsole(page, tag) {
  page.on('console', (m) => { if (process.env.VERBOSE) console.log(`[${tag}] ${m.text()}`); });
  page.on('pageerror', (e) => console.log(`[${tag}] pageerror: ${e.message}`));
}
