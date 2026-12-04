#!/usr/bin/env node
// Static check of the Tron 2.0 character animations against the retail data.
//
// For each model of MODELBUTES.TXT, the script lists:
//   - the animations and transitions of its animation file that the model does not have,
//   - the death and recoil keys of its skeleton that name an animation the model does not have,
//   - the smart object animation files (AddAnimsLTB<skeleton>) that do not exist.
// The animations of a model are the ones of its LTB file, of its child models, and of the
// AddAnims files of its skeleton.
//
// The script reads the rez files in place. It writes nothing.
//
// usage: anim_check.mjs <retail game dir> [model name regex]
//        anim_check.mjs --worlds <retail game dir>
import { closeSync, openSync, readdirSync, readSync } from "node:fs";
import { join } from "node:path";

const REZ_ORDER = ["Engine.REZ", "Game.rez", "Game2.rez", "GameDLL.rez", "Gamep3.rez", "Gamep4.rez", "gamep5.rez", "gamep6.rez"];

class Rez {
  constructor(path) {
    this.path = path;
    this.fd = openSync(path, "r");
    const header = this.read(0, 168);
    const version = header.readUInt32LE(127);
    if (version !== 1) throw new Error(`${path}: REZ format ${version}`);
    this.files = new Map();
    this.walk(header.readUInt32LE(131), header.readUInt32LE(135), "");
  }

  read(pos, size) {
    const buf = Buffer.alloc(size);
    readSync(this.fd, buf, 0, size, pos);
    return buf;
  }

  static cstr(buf, off) {
    const end = buf.indexOf(0, off);
    return [buf.toString("latin1", off, end), end + 1];
  }

  walk(pos, size, prefix) {
    const buf = this.read(pos, size);
    let off = 0;
    while (off < size) {
      const kind = buf.readUInt32LE(off);
      const p = buf.readUInt32LE(off + 4);
      const s = buf.readUInt32LE(off + 8);
      if (kind === 1) {
        const [name, next] = Rez.cstr(buf, off + 16);
        off = next;
        this.walk(p, s, `${prefix}${name}/`);
      } else {
        const typeId = buf.readUInt32LE(off + 20);
        const numKeys = buf.readUInt32LE(off + 24);
        const typeBytes = Buffer.alloc(4);
        typeBytes.writeUInt32LE(typeId);
        const ext = typeBytes.toString("latin1").replace(/\0+$/, "").split("").reverse().join("");
        let [name, next] = Rez.cstr(buf, off + 28);
        [, next] = Rez.cstr(buf, next);
        off = next + numKeys * 4;
        this.files.set(`${prefix}${name}.${ext}`.toUpperCase(), [p, s]);
      }
    }
  }
}

class Data {
  constructor(gameDir) {
    this.index = new Map();
    const entries = readdirSync(gameDir);
    for (const name of REZ_ORDER) {
      const found = entries.find((f) => f.toLowerCase() === name.toLowerCase());
      if (!found) continue;
      const rez = new Rez(join(gameDir, found));
      for (const [key, loc] of rez.files) this.index.set(key, [rez, loc]);
    }
  }

  get(path) {
    const key = path.replace(/\\/g, "/").replace(/^\/+/, "").toUpperCase();
    const hit = this.index.get(key);
    if (!hit) return null;
    const [rez, [pos, size]] = hit;
    return rez.read(pos, size);
  }

  text(path) {
    const data = this.get(path);
    return data === null ? null : data.toString("latin1").replace(/\r/g, "");
  }
}

function buteSections(text) {
  const sections = {};
  let cur = null;
  for (const raw of text.split("\n")) {
    const line = raw.replace(/\/\/.*/, "").trim();
    const m = line.match(/^\[(.+)\]$/);
    if (m) {
      cur = sections[m[1]] ??= {};
    } else if (cur !== null && line.includes("=")) {
      const at = line.indexOf("=");
      cur[line.slice(0, at).trim().toLowerCase()] = line.slice(at + 1).trim().replace(/^"+|"+$/g, "");
    }
  }
  return sections;
}

// Length-prefixed strings of an LTB file.
function ltbStrings(data, suffix = null) {
  const out = new Set();
  const text = data.toString("latin1");
  for (const m of text.matchAll(/[A-Za-z0-9_+\-.\\/ ]{2,64}/g)) {
    const start = m.index;
    const s = m[0];
    for (let cut = 0; cut < s.length; cut++) {
      if (start + cut >= 2 && data.readUInt16LE(start + cut - 2) === s.length - cut) {
        const word = s.slice(cut);
        if (suffix === null || word.toLowerCase().endsWith(suffix)) out.add(word);
        break;
      }
    }
  }
  return out;
}

function dirname(path) {
  const at = path.lastIndexOf("/");
  return at < 0 ? "" : path.slice(0, at).replace(/\/+$/, "") || path.slice(0, at);
}

function joinPath(dir, child) {
  if (child.startsWith("/") || dir === "") return child;
  return dir.endsWith("/") ? dir + child : `${dir}/${child}`;
}

class Models {
  constructor(data) {
    this.data = data;
    this.cache = new Map();
  }

  // Strings of a model and of its child models, and the files that it could not find.
  animations(path, seen = null) {
    path = path.replace(/\\/g, "/");
    const key = path.toUpperCase();
    if (this.cache.has(key)) return this.cache.get(key);
    seen ??= new Set();
    seen.add(key);
    const raw = this.data.get(path);
    if (raw === null) return [new Set(), new Set([path])];
    const names = ltbStrings(raw);
    const missing = new Set();
    for (const child of ltbStrings(raw, ".ltb")) {
      const childPath = joinPath(dirname(path), child.replace(/\\/g, "/"));
      if (seen.has(childPath.toUpperCase())) continue;
      const [childNames, childMissing] = this.animations(childPath, seen);
      for (const n of childNames) names.add(n);
      for (const n of childMissing) missing.add(n);
    }
    const result = [names, missing];
    this.cache.set(key, result);
    return result;
  }
}

function animationFileNames(text) {
  const names = new Set();
  let section = null;
  for (const raw of text.split("\n")) {
    const line = raw.replace(/\/\/.*/, "").trim();
    if (line.startsWith("[")) {
      section = line.toLowerCase();
      continue;
    }
    if (section === "[animations]" || section === "[transitions]") {
      const m = line.match(/^([A-Za-z0-9_+\-]+)\s+\S+\s*\{/);
      if (m && m[1] !== "Base") names.add(m[1]);
    }
  }
  return names;
}

const sorted = (items) => [...items].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
const basename = (path) => path.slice(path.lastIndexOf("/") + 1);

const SCRIPT_ANIM = /(?:anim\s*=\s*|cineract(?:loop)?\s+)([A-Za-z0-9_+\-]+)/gi;

function checkWorlds(gameDir) {
  const data = new Data(gameDir);
  const models = new Models(data);
  const known = new Set();
  for (const key of data.index.keys()) {
    if (key.endsWith(".LTB") && (key.startsWith("CHARS/") || key.startsWith("PROPS/"))) {
      for (const n of models.animations(key)[0]) known.add(n.toLowerCase());
    }
  }
  let problems = 0;
  const worlds = sorted([...data.index.keys()].filter((k) => k.startsWith("WORLDS/RETAILSINGLEPLAYER/") && k.endsWith(".DAT")));
  for (const key of worlds) {
    const raw = data.get(key).toString("latin1");
    const names = sorted(new Set([...raw.matchAll(SCRIPT_ANIM)].map((m) => m[1])));
    const gone = names.filter((n) => !known.has(n.toLowerCase()));
    console.log(`${key}: ${names.length} scripted animations` + (gone.length ? `, in no model: ${gone.join(" ")}` : ""));
    problems += gone.length;
  }
  console.log(`${problems} problems`);
}

function checkModels(gameDir, filter) {
  const only = filter ? new RegExp(filter, "i") : null;
  const data = new Data(gameDir);
  const models = new Models(data);
  const butes = buteSections(data.text("attributes/modelbutes.txt"));
  const goals = buteSections(data.text("attributes/aigoals.txt"));

  const addAnims = new Map();
  for (const section of Object.values(goals)) {
    for (const [key, value] of Object.entries(section)) {
      if (!/^addanimsltb\d*$/.test(key) || !value.includes(";")) continue;
      const at = value.indexOf(";");
      const skel = value.slice(0, at).trim();
      const path = value.slice(at + 1).trim().replace(/^\\+/, "");
      if (!addAnims.has(skel)) addAnims.set(skel, new Set());
      addAnims.get(skel).add(path);
    }
  }

  let problems = 0;
  for (const skel of sorted(addAnims.keys())) {
    for (const path of sorted(addAnims.get(skel))) {
      if (data.get(path) === null) {
        console.log(`skeleton ${skel}: AddAnims file ${path} does not exist`);
        problems++;
      }
    }
  }

  for (const [sectionName, model] of Object.entries(butes)) {
    if (!/^Model\d+$/.test(sectionName) || !("modelfile" in model)) continue;
    const name = model.name ?? sectionName;
    if (only && !only.test(name)) continue;
    const skel = model.skeleton ?? "0";
    const [modelNames, missingFiles] = models.animations(model.modelfile);
    const names = new Set(modelNames);
    for (const path of addAnims.get(skel) ?? []) {
      for (const n of models.animations(path)[0]) names.add(n);
    }
    const lower = new Set([...names].map((n) => n.toLowerCase()));
    const report = [];
    for (const path of sorted(missingFiles)) report.push(`model file ${path} does not exist`);
    const animFile = (model.animation ?? "Attributes\\AnimationsHuman.txt").replaceAll("\\\\", "\\");
    const text = data.text(animFile);
    if (text === null) {
      report.push(`animation file ${animFile} does not exist`);
    } else {
      const gone = sorted([...animationFileNames(text)].filter((n) => !lower.has(n.toLowerCase())));
      if (gone.length) report.push(`${basename(animFile)}: ${gone.length} animations not in the model: ${gone.join(" ")}`);
    }
    const skeleton = butes[`Skeleton${skel}`] ?? {};
    const keys = sorted(Object.keys(skeleton).filter((k) => /(death|recoil)ani\d*$/.test(k) && skeleton[k] && !lower.has(skeleton[k].toLowerCase())));
    if (keys.length) report.push("skeleton keys not in the model: " + keys.map((k) => `${k}=${skeleton[k]}`).join(" "));
    if (report.length) {
      problems += report.length;
      console.log(`${name} (${model.modelfile}, skeleton ${skel})`);
      for (const line of report) console.log("  " + line);
    }
  }
  console.log(`${problems} problems`);
}

const args = process.argv.slice(2);
if (args.length === 0) {
  console.error("usage: anim_check.mjs <retail game dir> [model name regex] | --worlds <retail game dir>");
  process.exit(2);
}
if (args[0] === "--worlds") checkWorlds(args[1]);
else checkModels(args[0], args[1]);
