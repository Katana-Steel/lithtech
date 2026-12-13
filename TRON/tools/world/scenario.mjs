// Sandbox scenario files: a test bot script with a header of "@" lines (TRON/docs/sandbox.md).
// prepareScenario() reads the header, writes the world into the resource folder and returns the script lines
// for the driver, with the spawn aliases expanded.
import { mkdirSync, renameSync, readFileSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { buildWorld } from "./ltworld-build.mjs";
import { deriveWorld, loadFilter, loadWorld } from "./ltworld-derive.mjs";

const KEYWORDS = new Set(["at", "yaw", "name"]);

export const isScenario = (lines) => lines.some((l) => l.trim().startsWith("@"));

// Splits "at x y z yaw d name n Prop v; Prop v" into the keyword part and the property part.
function splitSpawnArgs(words) {
  let i = 0;
  const head = [];
  while (i < words.length && KEYWORDS.has(words[i])) {
    const n = words[i] === "at" ? 4 : 2;
    head.push(...words.slice(i, i + n));
    i += n;
  }
  return [head.join(" "), words.slice(i).join(" ")];
}

function expandSpawn(line, defines) {
  const words = line.trim().split(/\s+/);
  const alias = defines[words[1]];
  if (words[0] !== "spawn" || !alias) return line;
  const [head, extra] = splitSpawnArgs(words.slice(2));
  const props = [alias.props, extra].filter(Boolean).join("; ");
  return ["spawn", alias.what, head, props].filter(Boolean).join(" ");
}

// opts: { rez (folder or undefined), defaultRez, log(line) }.
// Returns { world, rez, timescale, lines, worldFile }.
export function prepareScenario(scriptPath, opts) {
  const dir = dirname(resolve(scriptPath));
  const raw = readFileSync(scriptPath, "utf8").split("\n");
  const head = { name: basename(scriptPath).replace(/\.[^.]*$/, "").toLowerCase().replace(/[^a-z0-9_-]/g, "_") };
  const defines = {};
  const lines = [];
  for (const [n, text] of raw.entries()) {
    const t = text.trim();
    if (!t.startsWith("@")) {
      lines.push(text);
      continue;
    }
    const [key, ...rest] = t.slice(1).split(/\s+/);
    const fail = (why) => { throw new Error(`${scriptPath}:${n + 1}: ${why}`); };
    if (key === "world") {
      if (!["box", "derived", "retail"].includes(rest[0])) fail("@world box <description.json> | derived <retail world> <filter.json> | retail <world>");
      head.world = rest;
    } else if (key === "name") head.name = (rest[0] ?? "").toLowerCase();
    else if (key === "rez") head.rez = resolve(dir, rest[0] ?? fail("@rez needs a folder"));
    else if (key === "timescale") head.timescale = rest[0];
    else if (key === "define") {
      if (rest.length < 2) fail("@define <alias> <template or class> [props]");
      defines[rest[0]] = { what: rest[1], props: rest.slice(2).join(" ") };
    } else if (key === "spawn") {
      lines.push(rest.length ? `spawn ${rest.join(" ")}` : fail("@spawn needs a template, a class or an alias"));
      continue;
    } else fail(`unknown header line @${key}`);
    // A header line keeps its place, so each script line keeps its id s<line number>.
    lines.push("");
  }
  if (!head.world) throw new Error(`${scriptPath}: no @world line`);
  const out = lines.map((l) => expandSpawn(l, defines));
  const [kind, a1, a2] = head.world;
  if (kind === "retail") return { world: a1.includes("/") ? a1 : `worlds/retailsingleplayer/${a1}`, rez: opts.rez, timescale: head.timescale, lines: out };

  const rez = resolve(opts.rez ?? head.rez ?? opts.defaultRez);
  const worldFile = join(rez, "worlds", "sandbox", `${head.name}.dat`);
  let buf;
  if (kind === "box") {
    if (!a1) throw new Error(`${scriptPath}: @world box needs a description file`);
    buf = buildWorld(JSON.parse(readFileSync(resolve(dir, a1), "utf8")));
    opts.log(`scenario: box world ${resolve(dir, a1)}`);
  } else {
    if (!a1 || !a2) throw new Error(`${scriptPath}: @world derived needs a retail world and a filter file`);
    const { buf: src, from } = loadWorld(a1);
    const { buf: derived, report } = deriveWorld(src, loadFilter(resolve(dir, a2)));
    buf = derived;
    opts.log(`scenario: derived world from ${from} with ${resolve(dir, a2)}: ${report.objects} objects`);
    opts.log(`scenario: kept ${JSON.stringify(report.kept)}`);
    if (report.changed.length) opts.log(`scenario: changed ${report.changed.join(" ")}`);
    if (report.added.length) opts.log(`scenario: added ${report.added.join(", ")}`);
  }
  mkdirSync(dirname(worldFile), { recursive: true });
  writeFileSync(worldFile + ".tmp", buf);
  renameSync(worldFile + ".tmp", worldFile);
  opts.log(`scenario: ${worldFile} (${buf.length} bytes)`);
  return { world: `worlds/sandbox/${head.name}`, rez, timescale: head.timescale, lines: out, worldFile };
}
