#!/usr/bin/env node
// Lists the symbols that side modules import and do not define themselves.
//
//   side-imports.mjs --exports OUT.json side1.so side2.so ...
//       writes the MAIN_MODULE=2 export list (JSON, with the leading underscore)
//   side-imports.mjs --unresolved MAIN.wasm side1.so ...
//       prints the imports that neither the main module nor the side module itself defines
import { readFileSync, writeFileSync } from "node:fs";

// Emscripten's dynamic linker gives these itself.
const LINKER_SYMBOLS = new Set(["memory", "__memory_base", "__table_base", "__stack_pointer",
  "__indirect_function_table", "__tls_base", "__heap_base"]);

function importsExports(path) {
  const b = readFileSync(path);
  let i = 8;
  const leb = () => {
    let r = 0n;
    let s = 0n;
    for (;;) {
      const x = b[i++];
      r |= BigInt(x & 0x7f) << s;
      s += 7n;
      if (x < 0x80) return Number(r);
    }
  };
  const name = () => {
    const n = leb();
    const s = b.toString("utf8", i, i + n);
    i += n;
    return s;
  };
  const limits = () => {
    const flags = leb();
    leb();
    if (flags & 1) leb();
  };
  const imports = [];
  const exports = new Set();
  while (i < b.length) {
    const sid = b[i++];
    const size = leb();
    const end = i + size;
    if (sid === 2) {
      for (let cnt = leb(); cnt > 0; cnt--) {
        const mod = name();
        const nm = name();
        const kind = b[i++];
        if (kind === 0) leb();
        else if (kind === 1) {
          i++;
          limits();
        } else if (kind === 2) limits();
        else if (kind === 3) i += 2;
        else if (kind === 4) {
          i++;
          leb();
        }
        imports.push([mod, nm]);
      }
    } else if (sid === 7) {
      for (let cnt = leb(); cnt > 0; cnt--) {
        exports.add(name());
        i++;
        leb();
      }
    }
    i = end;
  }
  return { imports, exports };
}

function needed(path) {
  const { imports, exports } = importsExports(path);
  const names = new Set();
  for (const [m, n] of imports) {
    if (["env", "GOT.mem", "GOT.func"].includes(m) && !exports.has(n) && !LINKER_SYMBOLS.has(n)) names.add(n);
  }
  return names;
}

const sorted = (set) => [...set].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
const [mode, target, ...sides] = process.argv.slice(2);
if (mode === "--exports") {
  const names = new Set();
  for (const side of sides) for (const n of needed(side)) names.add(n);
  // main, and the CRes string lookup that CShell finds with dlsym.
  names.add("main");
  names.add("LoadString");
  // The side modules import __stack_pointer. Without assertions, wasm-metadce keeps only the
  // exports in this list (the side modules are not on the link line), and drops it.
  names.add("__stack_pointer");
  const list = sorted(names).map((n) => JSON.stringify("_" + n));
  writeFileSync(target, `[\n${list.join(",\n")}\n]`);
} else if (mode === "--unresolved") {
  const mainExports = importsExports(target).exports;
  for (const side of sides) {
    for (const n of sorted(needed(side))) if (!mainExports.has(n)) console.log(`${side}: ${n}`);
  }
} else {
  console.error("usage: side-imports.mjs --exports OUT.json side.so ... | --unresolved MAIN.wasm side.so ...");
  process.exit(2);
}
