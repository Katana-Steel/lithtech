// Writes a brotli copy (quality 11) next to each file that the page loads, if the copy is older.
// The page server sends the copy with Content-Encoding: br. Retail files never get a copy.
//   node web/scripts/brotli.mjs <build dir>
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

export const PAGE_FILES = ['OUT/Lithtech.mjs', 'OUT/Lithtech.wasm', 'OUT/libffmpeg-bink.so', 'NOLF2/ClientShellDLL/TRON/libCShell.so',
  'NOLF2/ObjectDLL/TRON/libObject.lto', 'NOLF2/ClientFxDLL/libClientFx.fxd'];

const build = process.argv[2];
for (const name of PAGE_FILES) {
  const file = path.join(build, name);
  if (!fs.existsSync(file)) { console.log(`brotli: ${name} is missing, no copy`); continue; }
  const br = `${file}.br`;
  if (fs.existsSync(br) && fs.statSync(br).mtimeMs >= fs.statSync(file).mtimeMs) continue;
  const data = fs.readFileSync(file);
  const t0 = Date.now();
  const out = zlib.brotliCompressSync(data, { params: {
    [zlib.constants.BROTLI_PARAM_QUALITY]: 11, [zlib.constants.BROTLI_PARAM_SIZE_HINT]: data.length } });
  fs.writeFileSync(br, out);
  console.log(`brotli: ${name} ${data.length} -> ${out.length} bytes (${(100 * out.length / data.length).toFixed(1)}%) in ${Date.now() - t0} ms`);
}
