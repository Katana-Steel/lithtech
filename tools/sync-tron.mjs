#!/usr/bin/env node
// Copies the Tron 2.0 game code and its test tools from a tron-2.0 checkout into this repository.
//
// usage: node tools/sync-tron.mjs <tron-2.0 checkout> [--ref <ref>] [--only <group,...>] [--check]
//
//   --ref    the commit to copy (default: main). The tool reads the files from git, never from the work tree.
//   --only   copy only these groups (default: all). Groups: shared, clientfx, res, client, object, tools, docs.
//   --check  write nothing. List the files that differ, and exit with 1 if one differs.
//
// The C++ sources are copied byte for byte. Only the CMakeLists.txt files and the tool scripts get their
// paths changed from the tron-2.0 layout (engine/, game/, platform/) to the layout of this repository.
// TRON/sync-tron.json records the source commit and the files of each group. At the next run, the tool
// deletes the files of a group that the source no longer has. Files that the manifest does not list,
// for example TRON/CMakeLists.txt, belong to this repository: the tool never writes them.
//
// The tool copies only source and text files (KEEP_EXT, TEXT_ONLY_EXT). It never copies retail data: .rez, .ltb, .dat,
// .lta, .wav, .bik and the other game files are refused, and so is a path with a Save folder.

import { spawnSync } from "node:child_process";
import { chmodSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, posix, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const REPO = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const MANIFEST = "TRON/sync-tron.json";

// Each group is one or more [source prefix, destination prefix] pairs. A source prefix ends with "/" for a
// folder; else it names one file. The first pair that matches a file wins, so a subfolder comes before its parent.
const GROUPS = {
  shared: [
    ["game/shared/", "TRON/Shared/"],
    ["cmake/TronGitCommit.cmake", "TRON/TronGitCommit.cmake"],
  ],
  clientfx: [["game/clientfx/", "TRON/ClientFxDLL/"]],
  res: [
    ["game/res/client/", "TRON/ClientRes/"],
    ["game/res/server/", "TRON/ServerRes/"],
  ],
  client: [
    ["game/client/base/", "TRON/ClientShellDLL/ClientShellShared/"],
    ["game/client/", "TRON/ClientShellDLL/"],
  ],
  object: [
    ["game/server/base/", "TRON/ObjectDLL/ObjectShared/"],
    ["game/server/", "TRON/ObjectDLL/"],
  ],
  tools: [
    ["platform/linux/", "TRON/linux/"],
    ["tools/test/", "TRON/tools/test/"],
    ["tools/world/", "TRON/tools/world/"],
    ["tools/sandbox/", "TRON/tools/sandbox/"],
    ["tools/build/check-save-versions.sh", "TRON/tools/build/check-save-versions.sh"],
    ["tools/build/git-commit.sh", "TRON/tools/build/git-commit.sh"],
    ["docker/linux/Dockerfile", "docker/linux/Dockerfile"],
    ["docker/linux/dxvk-native-aarch64.patch", "docker/linux/dxvk-native-aarch64.patch"],
    ["docker/linux/dxvk-native-descriptor-pool-limit.patch", "docker/linux/dxvk-native-descriptor-pool-limit.patch"],
    ["docker/linux/dxvk-native-lavapipe-vertex-buffer-leak.patch", "docker/linux/dxvk-native-lavapipe-vertex-buffer-leak.patch"],
  ],
  docs: [
    ["docs/linux.md", "TRON/docs/linux.md"],
    ["docs/test-bot.md", "TRON/docs/test-bot.md"],
    ["docs/sandbox.md", "TRON/docs/sandbox.md"],
    ["docs/save-versions.md", "TRON/docs/save-versions.md"],
  ],
};

// The path map of the whole tree, for the paths inside CMake files and scripts. The longest prefix wins.
const TREE_MAP = [
  ["game/client/base", "TRON/ClientShellDLL/ClientShellShared"],
  ["game/client", "TRON/ClientShellDLL"],
  ["game/server/base", "TRON/ObjectDLL/ObjectShared"],
  ["game/server", "TRON/ObjectDLL"],
  ["game/shared", "TRON/Shared"],
  ["game/clientfx", "TRON/ClientFxDLL"],
  ["game/res/client", "TRON/ClientRes"],
  ["game/res/server", "TRON/ServerRes"],
  ["game", "TRON"],
  ["engine/runtime", "runtime"],
  ["engine/libs", "libs"],
  ["engine/sdk", "sdk"],
  ["platform/linux", "TRON/linux"],
  ["platform/gles", "runtime/render_a/src/sys/gles"],
  ["platform/web", "web"],
  ["tools/test", "TRON/tools/test"],
  ["tools/world", "TRON/tools/world"],
  ["tools/build", "TRON/tools/build"],
  ["tools/sandbox", "TRON/tools/sandbox"],
  ["cmake/TronGitCommit.cmake", "TRON/TronGitCommit.cmake"],
  ["docs/macos.md", "docs/macos.md"],
  ["docs", "TRON/docs"],
].sort((a, b) => b[0].length - a[0].length);

const KEEP_EXT = new Set([
  ".cpp", ".h", ".c", ".inl", ".rc", ".txt", ".cur", ".l", ".y", ".hairy", ".simple",
  ".cmake", ".sh", ".mjs", ".json", ".patch", ".md",
]);
const KEEP_NAMES = new Set(["CMakeLists.txt", "Dockerfile"]);
// Retail data and build output. A file of the source with one of these is refused and named in the output.
const REFUSE_EXT = new Set([
  ".rez", ".ltb", ".dat", ".lta", ".ltc", ".wav", ".bik", ".dtx", ".spr", ".mp3", ".ogg", ".sav",
  ".dll", ".exe", ".lto", ".fxd", ".so", ".a", ".dylib",
]);
// AnimationLex.o and AnimationParse.o are the C output of lex and yacc, and a .cpp file includes them.
// A file with one of these extensions is copied only if it is text: a file with a NUL byte is refused.
const TEXT_ONLY_EXT = new Set([".o"]);
const REFUSE_DIRS = ["Save/", "Movies/", "rundir/"];

function fail(message) {
  console.error(`sync-tron: ${message}`);
  process.exit(1);
}

function git(src, args, input) {
  const r = spawnSync("git", ["-C", src, ...args], { input, maxBuffer: 1 << 30 });
  if (r.status !== 0) fail(`git ${args.join(" ")}: ${r.stderr.toString().trim()}`);
  return r.stdout;
}

function parseArgs(argv) {
  const opts = { ref: "main", only: Object.keys(GROUPS), check: false, src: null };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === "--ref") opts.ref = argv[++i];
    else if (a === "--only") opts.only = argv[++i].split(",").filter(Boolean);
    else if (a === "--check") opts.check = true;
    else if (!opts.src && !a.startsWith("--")) opts.src = resolve(a);
    else fail(`unknown argument ${a}`);
  }
  if (!opts.src) fail("usage: node tools/sync-tron.mjs <tron-2.0 checkout> [--ref <ref>] [--only <group,...>] [--check]");
  for (const g of opts.only) if (!GROUPS[g]) fail(`unknown group ${g}. Groups: ${Object.keys(GROUPS).join(", ")}`);
  return opts;
}

function extOf(path) {
  const base = posix.basename(path);
  const dot = base.lastIndexOf(".");
  return dot > 0 ? base.slice(dot).toLowerCase() : "";
}

function mapTreePath(path) {
  for (const [from, to] of TREE_MAP) {
    if (from === "game" && path === from) continue;
    if (path === from) return to;
    if (path.startsWith(from + "/")) return to + path.slice(from.length);
  }
  return path;
}

function destOf(group, path) {
  for (const [from, to] of GROUPS[group]) {
    if (from.endsWith("/") ? path.startsWith(from) : path === from) return from.endsWith("/") ? to + path.slice(from.length) : to;
  }
  return null;
}

// Reads the blobs of many paths with one git process.
function readBlobs(src, commit, paths) {
  const out = git(src, ["cat-file", "--batch"], paths.map((p) => `${commit}:${p}\n`).join(""));
  const blobs = new Map();
  let pos = 0;
  for (const p of paths) {
    const eol = out.indexOf(10, pos);
    const header = out.subarray(pos, eol).toString();
    const m = /^[0-9a-f]+ blob (\d+)$/.exec(header);
    if (!m) fail(`cannot read ${p} at ${commit}: ${header}`);
    const size = Number(m[1]);
    blobs.set(p, out.subarray(eol + 1, eol + 1 + size));
    pos = eol + 1 + size + 1;
  }
  return blobs;
}

// CMake paths are relative to the folder of the CMakeLists.txt, or start with ${CMAKE_SOURCE_DIR}.
// A path that names a file or folder of the source tree gets its place in this repository.
function rewriteCMake(text, srcFile, destFile, known) {
  const srcDir = posix.dirname(srcFile);
  const destDir = posix.dirname(destFile);
  const token = /(\$\{CMAKE_SOURCE_DIR\}\/|\$\{CMAKE_CURRENT_SOURCE_DIR\}\/)?((?:\.\.?\/)*[A-Za-z_][\w.+-]*(?:\/[\w.+-]+)*\/?)/g;
  return text
    .split("\n")
    .map((line) => {
      const hash = line.indexOf("#");
      const code = hash >= 0 ? line.slice(0, hash) : line;
      const comment = hash >= 0 ? line.slice(hash) : "";
      const rewritten = code.replace(token, (whole, prefix, path, offset, all) => {
        if (offset > 0 && /[\w$}.\/-]/.test(all[offset - 1])) return whole;
        if (!path.includes("/") && path !== "base") return whole;
        const fromRoot = prefix === "${CMAKE_SOURCE_DIR}/";
        const trailing = path.endsWith("/") ? "/" : "";
        const srcPath = posix.normalize(fromRoot ? path : posix.join(srcDir, path)).replace(/\/$/, "");
        if (!known.has(srcPath)) return whole;
        const mapped = mapTreePath(srcPath);
        if (fromRoot) return prefix + mapped + trailing;
        const rel = posix.relative(destDir, mapped) || ".";
        return (prefix ?? "") + rel + trailing;
      });
      return rewritten + mapRootPaths(comment);
    })
    .join("\n");
}

// Maps the paths from the root of the tron-2.0 repository in a text. A dot at the end of a
// path is the end of a sentence, not a part of the path.
function mapRootPaths(text) {
  const token = /(^|[\s"'`(=:,[]|\$build\/|\/src\/)((?:engine|game|platform|tools\/(?:test|build|world|sandbox)|cmake|docs)\/[\w.*-]*(?:\/[\w.*-]+)*\/?)/gm;
  return text.replace(token, (whole, lead, path) => {
    const end = /[./]+$/.exec(path)?.[0] ?? "";
    return lead + mapTreePath(path.slice(0, path.length - end.length)) + end;
  });
}

// Scripts name paths from the root of the repository. Each one gets its place in this repository.
// "$game/..." (the retail install folder of the scripts) is not a repository path and keeps its text.
// BUILD_TRON is off by default in this repository: the CMake commands of the tron-2.0 documents get it.
function rewriteScript(text, srcFile, destFile) {
  let out = mapRootPaths(text).replace(/(cmake -S \. -B [\w.-]+)(?! -DBUILD_TRON)/g, "$1 -DBUILD_TRON=ON");
  const depthChange = destFile.split("/").length - srcFile.split("/").length;
  if (depthChange > 0) {
    const up = "/..".repeat(depthChange);
    const upArgs = ', ".."'.repeat(depthChange);
    out = out.replace(/(\$\(dirname "\$0"\)\/\.\.\/\.\.)(?=["\/ ])/g, `$1${up}`);
    out = out.replace(/(fileURLToPath\(import\.meta\.url\)\), "\.\.", "\.\.")/g, `$1${upArgs}`);
  }
  return out;
}

const LEFTOVER = /(^|[^\w$.\/-])(engine|game|platform)\/(runtime|libs|sdk|client|server|shared|clientfx|res|linux|macos|web|gles)\b/;

function main() {
  const opts = parseArgs(process.argv.slice(2));
  const commit = git(opts.src, ["rev-parse", "--verify", `${opts.ref}^{commit}`]).toString().trim();
  const tree = git(opts.src, ["ls-tree", "-r", "-z", "--full-tree", commit]).toString().split("\0").filter(Boolean);
  const entries = tree.map((line) => {
    const tab = line.indexOf("\t");
    const [mode, type] = line.slice(0, tab).split(" ");
    return { mode, type, path: line.slice(tab + 1) };
  });
  const known = new Set();
  for (const e of entries) {
    const parts = e.path.split("/");
    for (let i = 1; i <= parts.length; i++) known.add(parts.slice(0, i).join("/"));
  }

  const manifestPath = join(REPO, MANIFEST);
  const manifest = existsSync(manifestPath) ? JSON.parse(readFileSync(manifestPath, "utf8")) : { source: "tron-2.0", groups: {} };

  const plan = [];
  const refused = [];
  for (const group of opts.only) {
    for (const e of entries) {
      if (e.type !== "blob") continue;
      const dest = destOf(group, e.path);
      if (!dest) continue;
      const ext = extOf(e.path);
      const name = posix.basename(e.path);
      if (REFUSE_EXT.has(ext) || REFUSE_DIRS.some((d) => e.path.includes(d))) refused.push(e.path);
      else if (KEEP_EXT.has(ext) || TEXT_ONLY_EXT.has(ext) || KEEP_NAMES.has(name)) plan.push({ group, src: e.path, dest, mode: e.mode });
      else refused.push(e.path);
    }
  }
  const textOnly = plan.filter((p) => TEXT_ONLY_EXT.has(extOf(p.src)));
  const blobs = readBlobs(opts.src, commit, plan.map((p) => p.src));
  for (const p of textOnly) {
    if (blobs.get(p.src).includes(0)) {
      refused.push(p.src);
      plan.splice(plan.indexOf(p), 1);
    }
  }
  if (refused.length) console.log(`refused (not source or text, never copied): ${refused.length}\n  ${refused.join("\n  ")}`);
  const differ = [];
  const leftovers = [];
  for (const p of plan) {
    let data = blobs.get(p.src);
    const name = posix.basename(p.src);
    if (name === "CMakeLists.txt") data = Buffer.from(rewriteCMake(data.toString("latin1"), p.src, p.dest, known), "latin1");
    else if (p.group === "tools" || p.group === "docs" || p.src.endsWith(".cmake")) data = Buffer.from(rewriteScript(data.toString("utf8"), p.src, p.dest), "utf8");
    if (name === "CMakeLists.txt" || p.group === "tools" || p.group === "docs" || p.src.endsWith(".cmake")) {
      data.toString("utf8").split("\n").forEach((line, i) => {
        if (LEFTOVER.test(line)) leftovers.push(`${p.dest}:${i + 1}: ${line.trim()}`);
      });
    }
    const out = join(REPO, p.dest);
    const same = existsSync(out) && readFileSync(out).equals(data);
    if (same) continue;
    differ.push(p.dest);
    if (opts.check) continue;
    mkdirSync(dirname(out), { recursive: true });
    writeFileSync(out, data);
    chmodSync(out, p.mode === "100755" ? 0o755 : 0o644);
  }

  const removed = [];
  for (const group of opts.only) {
    const now = new Set(plan.filter((p) => p.group === group).map((p) => p.dest));
    for (const old of manifest.groups[group]?.files ?? []) {
      if (now.has(old)) continue;
      removed.push(old);
      if (!opts.check) rmSync(join(REPO, old), { force: true });
    }
    if (!opts.check) manifest.groups[group] = { ref: opts.ref, commit, files: [...now].sort() };
  }

  if (leftovers.length) {
    console.log(`paths of the tron-2.0 layout left after the rewrite (check them):\n  ${leftovers.join("\n  ")}`);
  }
  console.log(`${opts.check ? "check" : "sync"} of ${opts.only.join(", ")} from ${commit.slice(0, 9)}: ` +
    `${plan.length} files, ${differ.length} ${opts.check ? "differ" : "written"}, ${removed.length} ${opts.check ? "to remove" : "removed"}`);
  if (opts.check) {
    for (const f of differ) console.log(`  differs: ${f}`);
    for (const f of removed) console.log(`  to remove: ${f}`);
    process.exit(differ.length || removed.length ? 1 : 0);
  }
  const ordered = { source: manifest.source, groups: Object.fromEntries(Object.keys(GROUPS).filter((g) => manifest.groups[g]).map((g) => [g, manifest.groups[g]])) };
  writeFileSync(manifestPath, JSON.stringify(ordered, null, 1) + "\n");
}

main();
