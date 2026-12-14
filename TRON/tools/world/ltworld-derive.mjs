// Derives a sandbox world from a retail world: it rewrites only the object section with a filter and keeps
// the geometry, the render data and the other sections byte for byte.
//
// Usage:
//   node ltworld-derive.mjs <world.dat | short name> <filter.json> <out.dat>   (a short name, for example m02-03,
//        is read from the .rez files of the game data: TRON_GAME_DIR, default ~/games/tron2)
//   node ltworld-derive.mjs --roundtrip <world.dat | short name>...           (read, write with no change, compare;
//        once with the raw objects, once with each property decoded and encoded again)
//
// Filter (JSON). The first rule that matches an object decides:
//   "keepTemplates": true keeps each object with Template set (the templates of spawn and of the Spawners).
//   Then dropNames, keepNames, dropClasses, keepClasses, then "default" ("drop" or "keep", default "drop").
//   Names and classes are exact, globs with * and ?, or "/regex/".
//   "set": { "<object name>": { "<property>": <value> } } changes properties of kept objects (the type stays).
//   "add": [ objects in the format of ltworld-build.mjs ] appends objects.
//   "include": "<other filter.json>" reads that filter first; the lists of this filter come after its lists.
// The output holds retail data: write it outside the repository.
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { readWorld } from "./ltworld-read.mjs";
import { encodeObject, encodeObjectRaw, encodeProp } from "./ltworld-build.mjs";
import { defaultGameDir, findRetailWorld } from "./rez.mjs";

const TYPE_OF_CODE = ["string", "vector", "color", "real", "flags", "bool", "longint", "rotation"];
// The header offsets after the object section: blind data, light grid, collision, particle blockers, render data.
const LATER_OFFSETS = [8, 12, 16, 20, 24];

function matcher(pattern) {
  if (pattern.length > 2 && pattern.startsWith("/") && pattern.endsWith("/")) return new RegExp(pattern.slice(1, -1));
  return new RegExp("^" + pattern.replace(/[.+^${}()|[\]\\]/g, "\\$&").replace(/\*/g, ".*").replace(/\?/g, ".") + "$", "i");
}

export function loadFilter(path) {
  const f = JSON.parse(readFileSync(path, "utf8"));
  if (!f.include) return f;
  const base = loadFilter(resolve(dirname(path), f.include));
  const out = { ...base, ...f };
  for (const k of ["dropNames", "keepNames", "dropClasses", "keepClasses", "add"]) out[k] = [...(base[k] ?? []), ...(f[k] ?? [])];
  out.set = { ...(base.set ?? {}), ...(f.set ?? {}) };
  delete out.include;
  return out;
}

const nameOf = (o) => (o.props.Name && o.props.Name.code === 0 ? o.props.Name.v : "");

export function deriveWorld(buf, filter = {}) {
  const w = readWorld(buf);
  for (const s of w.sections) if (!s.ok) throw new Error(`section ${s.name} ends at ${s.actual}, the header says ${s.expected}`);
  const rules = [
    ["dropNames", "drop", nameOf],
    ["keepNames", "keep", nameOf],
    ["dropClasses", "drop", (o) => o.cls],
    ["keepClasses", "keep", (o) => o.cls],
  ].map(([key, verdict, get]) => ({ key, verdict, get, res: (filter[key] ?? []).map(matcher) }));
  const verdictDefault = filter.default ?? "drop";
  const set = filter.set ?? {};
  const unusedSet = new Set(Object.keys(set));
  const chunks = [];
  const report = { kept: {}, dropped: {}, changed: [], added: [] };
  for (const o of w.objects) {
    let verdict = verdictDefault;
    const isTemplate = filter.keepTemplates && o.props.Template && o.props.Template.v === 1;
    if (isTemplate) verdict = "keep";
    for (const r of isTemplate ? [] : rules) {
      const v = r.get(o);
      if (r.res.some((re) => re.test(v))) {
        verdict = r.verdict;
        break;
      }
    }
    const count = verdict === "keep" ? report.kept : report.dropped;
    count[o.cls] = (count[o.cls] ?? 0) + 1;
    if (verdict !== "keep") continue;
    const name = nameOf(o);
    const changes = filter.reencode ? Object.fromEntries(Object.entries(o.props).map(([k, p]) => [k, p.v])) : set[name];
    if (!changes) {
      chunks.push(buf.subarray(o.start, o.end));
      continue;
    }
    unusedSet.delete(name);
    const record = !filter.reencode;
    const props = Object.entries(o.props).map(([pname, p]) => {
      if (!(pname in changes)) return buf.subarray(p.at, p.end);
      if (record) report.changed.push(`${name}.${pname}`);
      return encodeProp(pname, TYPE_OF_CODE[p.code], changes[pname], p.flags);
    });
    for (const pname of Object.keys(changes)) if (!(pname in o.props)) throw new Error(`set: ${name} has no property ${pname}`);
    const nameLen = buf.readUInt16LE(o.start + 2);
    chunks.push(encodeObjectRaw(buf.toString("latin1", o.start + 4, o.start + 4 + nameLen), props));
  }
  if (unusedSet.size) throw new Error(`set: no kept object named ${[...unusedSet].join(", ")}`);
  for (const o of filter.add ?? []) {
    chunks.push(encodeObject(o));
    report.added.push(`${o.class} ${o.props.Name ? o.props.Name[1] : ""}`.trim());
  }
  const count = Buffer.alloc(4);
  count.writeUInt32LE(chunks.length);
  const objects = Buffer.concat([count, ...chunks]);
  const oldStart = w.header.objectDataPos, oldEnd = w.header.blindObjectDataPos;
  const out = Buffer.concat([buf.subarray(0, oldStart), objects, buf.subarray(oldEnd)]);
  const delta = objects.length - (oldEnd - oldStart);
  for (const at of LATER_OFFSETS) out.writeUInt32LE(buf.readUInt32LE(at) + delta, at);
  report.objects = chunks.length;
  return { buf: out, report };
}

// Reads a world file path, or a retail world by name from the game data.
export function loadWorld(nameOrPath, gameDir = defaultGameDir()) {
  if (/\.dat$/i.test(nameOrPath)) return { buf: readFileSync(nameOrPath), from: nameOrPath };
  const found = findRetailWorld(gameDir, nameOrPath);
  if (!found) throw new Error(`no world ${nameOrPath} in the .rez files of ${gameDir}`);
  return { buf: found.data, from: `${found.file}:${found.entry.path}` };
}

if (process.argv[1] && process.argv[1].endsWith("ltworld-derive.mjs")) {
  const args = process.argv.slice(2);
  if (args[0] === "--roundtrip") {
    let bad = 0;
    for (const name of args.slice(1)) {
      const { buf, from } = loadWorld(name);
      // Once with the raw bytes of each object, once with each property decoded and encoded again.
      for (const reencode of [false, true]) {
        const out = deriveWorld(buf, { default: "keep", reencode }).buf;
        const same = out.equals(buf);
        if (!same) bad++;
        console.log(`${same ? "ok" : "DIFFERENT"} ${reencode ? "encoded" : "raw"} ${from}: ${buf.length} bytes in, ${out.length} out`);
      }
    }
    process.exit(bad ? 1 : 0);
  }
  const [input, filterPath, output] = args;
  if (!input || !filterPath || !output) {
    console.error("usage: ltworld-derive.mjs <world.dat | name> <filter.json> <out.dat> | --roundtrip <world>...");
    process.exit(2);
  }
  const { buf, from } = loadWorld(input);
  const { buf: out, report } = deriveWorld(buf, loadFilter(filterPath));
  writeFileSync(output, out);
  console.log(`${output}: ${out.length} bytes from ${from}`);
  console.log(`kept ${JSON.stringify(report.kept)}`);
  console.log(`dropped ${JSON.stringify(report.dropped)}`);
  if (report.changed.length) console.log(`changed ${report.changed.join(" ")}`);
  if (report.added.length) console.log(`added ${report.added.join(", ")}`);
}
