// Boots the engine in Node with the retail files on NODEFS (read-only).
//   node boot-node.mjs <build dir> <retail dir> [extra engine arguments...]
import { pathToFileURL } from 'node:url';
import { readFileSync } from 'node:fs';
import { makeRunDir, REZ_ARGS } from './rundir.mjs';

const [buildDir, gameDir, ...extra] = process.argv.slice(2);
const t0 = Date.now();
const stamp = () => ((Date.now() - t0) / 1000).toFixed(2).padStart(7);
const log = (s) => console.log(`[${stamp()}] ${s}`);
process.on('uncaughtException', (e) => {
  console.error(`[${stamp()}] uncaught: ${String(e?.stack ?? e).slice(0, 4000)}`);
  process.exit(1);
});
const read = (p) => new Uint8Array(readFileSync(`${buildDir}/${p}`));

const moduleArg = {
  arguments: [...REZ_ARGS, ...extra],
  print: (s) => console.log(`[${stamp()}] ${s}`),
  printErr: (s) => console.error(`[${stamp()}] ${s}`),
  preRun: [(Module) => {
    const FS = Module.FS;
    FS.mkdir('/data');
    FS.mount(Module.NODEFS, { root: gameDir }, '/data');
    makeRunDir(FS, '/data', {
      cshell: read('NOLF2/ClientShellDLL/TRON/libCShell.so'),
      object: read('NOLF2/ObjectDLL/TRON/libObject.lto'),
      clientfx: read('NOLF2/ClientFxDLL/libClientFx.fxd'),
    }, log);
  }],
  onExit: (code) => log(`engine exited with code ${code}`),
  onAbort: (what) => log(`engine aborted: ${what}`),
};

const { default: createLithtech } = await import(pathToFileURL(`${buildDir}/OUT/Lithtech.mjs`).href);
await createLithtech(moduleArg);
