#!/usr/bin/env node
// Drive the Tron test bot (LT_TESTBOT) with a script of commands and wait for the result of each one.
//
// usage: testbot.mjs [options] <script.txt>
//   --rundir <dir>     the run dir of the game (default: LT_RUNDIR, else build-macos/rundir of this repository)
//   --out <dir>        the directory of the logs (default: /tmp/testbot-<script name>)
//   --world <name>     start this world of retailsingleplayer, for example m01-01
//   --attach <file>    do not start a game: send the commands to the command file of a running bot
//   --timescale <n>    +TimeScale (default 1)
//   --keep             keep the game running at the end
//   --cmd-timeout <s>  the real-time limit of one command (default 900): a frozen game does not hang the driver
//   --exe <cmd>        the command that starts the game (default ./Lithtech)
//   --docker <arch>    run the Linux build (arm64 or amd64) in its Docker image (docker/linux/README.md).
//                      The logs must be in the repository (default: <build dir>/bot-<script name>).
//
// The game runs silent (ALSOFT_DRIVERS=null) and behind the other windows (LT_NO_RAISE=1).
// ALSOFT_DRIVERS=wave in the environment records the sound to the file of ALSOFT_CONF ([wave] file=...) instead.
// A script line is a bot command (see docs/macos.md), or one of these driver lines:
//   wait-for log <regex> [timeout <s>]   wait for a new line of the game log
//   expect <regex>                       the text of the last result must match
//   shot <name>                          copy the last frame dump to <out>/<name>.png (needs LT_GL_DUMP and ImageMagick)
//   grab <regex>                         keep the groups of the regex on the last result as $1 to $9 for the next lines.
//                                        After a failed command, grab fails, and a line with an empty $n is skipped.
//   grab-all <regex>                     as grab, but it also fails if a line failed since the last grab or grab-all:
//                                        the check at the end of a stage of optional lines
//   $<n> <line>                          runs the line only if $<n> has a value
//   !$<n> <line>                         runs the line only if $<n> has no value, for example a retry after a failure
//   ?<command>                           a failure of this command does not stop the script
// Each bot command gets the id s<line number>. The script stops at the first failure.
import { spawn, spawnSync } from "node:child_process";
import { appendFileSync, closeSync, existsSync, mkdirSync, openSync, readFileSync, readSync, renameSync, rmSync, statSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const REPO = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..");
const opts = { timescale: "1", exe: "./Lithtech" };
const rest = [];
const argv = process.argv.slice(2);
for (let i = 0; i < argv.length; i++) {
  const a = argv[i];
  if (a === "--keep") opts.keep = true;
  else if (a.startsWith("--")) opts[a.slice(2)] = argv[++i];
  else rest.push(a);
}
const scriptPath = rest[0];
if (!scriptPath) {
  console.error("usage: testbot.mjs [--rundir dir] [--out dir] [--world name | --attach file | --docker arm64|amd64] [--timescale n] [--keep] <script.txt>");
  process.exit(2);
}
const RUN = resolve(opts.rundir ?? process.env.LT_RUNDIR ?? join(REPO, "build-macos", "rundir"));
const NAME = basename(scriptPath).replace(/\.[^.]*$/, "");
const DOCKER_BUILD = { arm64: "build-tron-arm64", amd64: "build-tron" }[opts.docker];
if (opts.docker && !DOCKER_BUILD) {
  console.error("--docker needs arm64 or amd64");
  process.exit(2);
}
const OUT = resolve(opts.out ?? (DOCKER_BUILD ? join(REPO, DOCKER_BUILD, `bot-${NAME}`) : `/tmp/testbot-${NAME}`));
// The container sees the repository at its host path, so the paths of the files are the same on both sides.
if (DOCKER_BUILD && !OUT.startsWith(REPO + "/")) {
  console.error(`--docker: the logs must be in the repository, not ${OUT}`);
  process.exit(2);
}
mkdirSync(OUT, { recursive: true });
const cmdFile = opts.attach ? resolve(opts.attach) : join(OUT, "bot.cmd");
const botLog = cmdFile + ".log";
const gameLog = join(OUT, "game.log");
const transcript = join(OUT, "run.txt");
writeFileSync(transcript, "");
const say = (line) => {
  console.log(line);
  appendFileSync(transcript, line + "\n");
};

let game = null;
let exited = false;
if (!opts.attach) {
  for (const f of [cmdFile, botLog, cmdFile + ".reading"]) rmSync(f, { force: true });
  const env = {
    ...process.env,
    ALSOFT_DRIVERS: process.env.ALSOFT_DRIVERS === "wave" ? "wave" : "null", LT_NO_RAISE: "1", LT_CONSOLE_STDERR: "1", LT_TESTBOT: cmdFile,
  };
  const args = ["-rez", "GameDLL.rez", "-rez", "Gamep3.rez", "-rez", "Gamep4.rez", "-rez", "gamep5.rez", "-rez", "gamep6.rez",
    "+TimeScale", opts.timescale, "+DisableMovies", "1"];
  if (opts.world) args.push("+runworld", "worlds/retailsingleplayer/" + opts.world);
  const logFd = openSync(gameLog, "w");
  let [exe, ...exeArgs] = opts.exe.split(" ");
  if (DOCKER_BUILD) {
    const image = opts.docker === "amd64" ? "lithtech-tron-build" : "lithtech-tron-build:arm64";
    const gameDir = process.env.TRON_GAME_DIR ?? join(process.env.HOME, "games", "tron2");
    const names = new Set(["LT_TESTBOT", "LT_NO_RAISE", "LT_CONSOLE_STDERR", ...Object.keys(env).filter((k) => k.startsWith("LT_"))]);
    exe = "docker";
    exeArgs = ["run", "--rm", "--init", "--platform", `linux/${opts.docker}`, ...[...names].flatMap((k) => ["-e", k]),
      "-v", `${REPO}:${REPO}`, "-v", `${REPO}:/src`, "-v", `${gameDir}:/game:ro`, image,
      "/src/docker/linux/tron-bot.sh", `/src/${DOCKER_BUILD}/rundir`];
  }
  game = spawn(exe, [...exeArgs, ...args], { cwd: RUN, env, stdio: ["ignore", logFd, logFd] });
  closeSync(logFd);
  say(`game pid ${game.pid}, run dir ${RUN}, logs ${OUT}`);
  game.on("exit", (code, signal) => {
    exited = true;
    say(`game exit ${code ?? signal}`);
  });
}
const stop = () => {
  if (game && !exited) {
    game.kill("SIGTERM");
    setTimeout(() => { if (!exited) game.kill("SIGKILL"); }, 3000).unref();
  }
};
for (const signal of ["SIGINT", "SIGTERM"]) {
  process.on(signal, () => {
    stop();
    process.exit(1);
  });
}

const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
// Reads the new lines of a growing file.
function tail(path, fromEnd = false) {
  let pos = fromEnd && existsSync(path) ? statSync(path).size : 0;
  let partial = "";
  return () => {
    if (!existsSync(path)) return [];
    const size = statSync(path).size;
    if (size < pos) pos = 0;
    if (size === pos) return [];
    const fd = openSync(path, "r");
    const buf = Buffer.alloc(size - pos);
    readSync(fd, buf, 0, buf.length, pos);
    closeSync(fd);
    pos = size;
    const lines = (partial + buf.toString("latin1")).split("\n");
    partial = lines.pop();
    return lines;
  };
}
// An attached run starts after the results of the earlier runs, which used the same ids.
const readBot = tail(botLog, Boolean(opts.attach));
const readGame = tail(gameLog);
const gameLines = [];
const pollGame = () => {
  for (const l of readGame()) gameLines.push(l);
};

let lastResult = "";
let vars = [];
let lastFailed = false;
let failedSinceGrab = false;
let failed = false;
// Sends one bot command and waits for its result. Null if the game stopped or did not answer.
async function runBot(id, line) {
  const t = ((Date.now() - start) / 1000).toFixed(1);
  // The bot renames the command file, reads it and removes it. A line appended between the rename and the read
  // goes into the removed file. So the command file appears only whole, by a rename, after the bot took the last one.
  const waitUntil = Date.now() + 5000;
  while (existsSync(cmdFile) && Date.now() < waitUntil) await sleep(0.05);
  const pending = existsSync(cmdFile) ? readFileSync(cmdFile, "utf8") : "";
  writeFileSync(cmdFile + ".new", `${pending}@${id} ${line}\n`);
  renameSync(cmdFile + ".new", cmdFile);
  let result = null;
  const cap = Date.now() + Number(opts["cmd-timeout"] ?? 900) * 1000;
  while (!result && !exited && Date.now() < cap) {
    for (const l of readBot()) {
      const r = l.match(new RegExp(`LTBOT ${id} (ok|fail) ?(.*)$`));
      if (r) result = r;
    }
    if (!result) await sleep(0.1);
  }
  if (!result) {
    say(`[${t}] ${id} ${line} -> no result: ${exited ? "the game stopped" : "no answer in real time (--cmd-timeout)"}`);
    failed = true;
    return null;
  }
  lastResult = result[2];
  lastFailed = result[1] === "fail";
  say(`[${((Date.now() - start) / 1000).toFixed(1)}] ${id} ${line} -> ${result[1]} ${result[2]}`);
  return result;
}

const lines = readFileSync(scriptPath, "utf8").split("\n");
const start = Date.now();
for (let n = 0; n < lines.length && !failed; n++) {
  let line = lines[n].trim();
  if (!line || line.startsWith("#")) continue;
  const optional = line.startsWith("?");
  if (optional) line = line.slice(1).trim();
  let missing = false;
  const guard = line.match(/^(!?)\$(\d) (.*)$/);
  if (guard) {
    const v = vars[Number(guard[2]) - 1];
    const empty = v === undefined || v === "";
    if (guard[1] ? !empty : empty) missing = true;
    line = guard[3];
  }
  line = line.replace(/\$(\d)/g, (_, d) => {
    const v = vars[Number(d) - 1];
    if (v === undefined || v === "") missing = true;
    return v ?? "";
  });
  if (missing) {
    say(`[${((Date.now() - start) / 1000).toFixed(1)}] skip: ${line} (no value)`);
    continue;
  }
  const t = ((Date.now() - start) / 1000).toFixed(1);
  if (exited) {
    say(`[${t}] the game is not running: stop at line ${n + 1}`);
    failed = true;
    break;
  }
  let m;
  if ((m = line.match(/^wait-for log (.*?)(?: timeout (\d+(?:\.\d+)?))?$/))) {
    const re = new RegExp(m[1]);
    const limit = Number(m[2] ?? 120);
    pollGame();
    gameLines.length = 0;
    const until = Date.now() + limit * 1000;
    let hit = null;
    while (!hit && Date.now() < until && !exited) {
      pollGame();
      hit = gameLines.find((l) => re.test(l));
      if (!hit) await sleep(0.1);
    }
    lastResult = hit ?? "";
    lastFailed = !hit;
    if (!hit) failedSinceGrab = true;
    say(`[${t}] ${line} -> ${hit ? "ok " + hit.trim() : "fail timeout"}`);
    if (!hit && !optional) failed = true;
    continue;
  }
  if ((m = line.match(/^expect (.*)$/))) {
    const ok = new RegExp(m[1]).test(lastResult);
    if (!ok) failedSinceGrab = true;
    say(`[${t}] ${line} -> ${ok ? "ok" : "fail: " + lastResult}`);
    if (!ok && !optional) failed = true;
    continue;
  }
  if ((m = line.match(/^grab(-all)? (.*)$/))) {
    const g = lastFailed || (m[1] && failedSinceGrab) ? null : lastResult.match(new RegExp(m[2], "i"));
    failedSinceGrab = false;
    vars = g ? g.slice(1) : [];
    say(`[${t}] ${line} -> ${g ? "ok " + vars.join(" ") : "fail: " + (lastFailed || !m[1] ? lastResult : "a line failed since the last grab")}`);
    if (!g && !optional) failed = true;
    continue;
  }
  if ((m = line.match(/^shot (\S+)$/))) {
    const frame = process.env.LT_GL_DUMP;
    if (frame && existsSync(frame)) spawnSync("magick", [frame, join(OUT, `${m[1]}.png`)]);
    say(`[${t}] shot ${m[1]}${frame ? "" : " (no LT_GL_DUMP)"}`);
    continue;
  }
  const id = `s${n + 1}`;
  if ((m = line.match(/^use-dumps(?: (\d+))?( items)?$/))) {
    // Use the core dumps near the player, the nearest first: they give back health and energy.
    // With "items", only the core dumps that hold items (the permission set that a dead AI drops), farther away.
    const st = await runBot(`${id}a`, `state ${m[1] ?? 600}`);
    if (!st) break;
    let dumps = [];
    try {
      const state = JSON.parse(readFileSync(cmdFile + ".state.json", "utf8"));
      dumps = state.server.nearby.filter((o) => o.class === "CoreDump" && (!m[2] || o.items > 0)).sort((a, b) => a.dist - b.dist);
    } catch (e) {
      say(`[${t}] ${line} -> no state: ${e.message}`);
    }
    say(`[${t}] ${line} -> ${dumps.length} core dumps${dumps.map((o) => " " + o.name).join("")}`);
    for (const [i, o] of dumps.entries()) {
      if (!(await runBot(`${id}u${i}`, `use ${o.name} timeout ${m[2] ? 120 : 20}`))) break;
    }
    lastFailed = false;
    continue;
  }
  if ((m = line.match(/^refill(?: (\d+))?((?: (?:energy|health)(?: \d+)?)*)$/))) {
    // Uses the patch routines and the core dumps near the player, the nearest first, while the energy or the health
    // is under its target (without a number: the maximum). Without a target, it refills the energy.
    const want = {};
    for (const w of (m[2] || " energy").trim().matchAll(/(energy|health)(?: (\d+))?/g)) want[w[1]] = w[2] ? Number(w[2]) : Infinity;
    const used = new Set();
    let stopped = false;
    for (let k = 0; k < 6 && !stopped; ++k) {
      const t = ((Date.now() - start) / 1000).toFixed(1);
      const st = await runBot(`${id}a${k}`, `state ${m[1] ?? 1200}`);
      if (!st) { stopped = true; break; }
      let state;
      try {
        state = JSON.parse(readFileSync(cmdFile + ".state.json", "utf8"));
      } catch (e) {
        say(`[${t}] ${line} -> no state: ${e.message}`);
        break;
      }
      const p = state.server.player;
      const need = [];
      if (want.energy !== undefined && p.energy < Math.min(want.energy, p.maxEnergy)) need.push(1);
      if (want.health !== undefined && p.health < Math.min(want.health, p.maxHealth)) need.push(0);
      if (!need.length) {
        say(`[${t}] ${line} -> health ${p.health} of ${p.maxHealth}, energy ${p.energy} of ${p.maxEnergy}: enough`);
        break;
      }
      const gives = (o, i) => o.gives && (o.gives[i] < 0 || o.gives[i] >= 5);
      const items = state.server.nearby
        .filter((o) => (o.class === "PatchRoutine" || o.class === "CoreDump") && !used.has(o.name) && need.some((i) => gives(o, i)))
        .sort((a, b) => a.dist - b.dist);
      if (!items.length) {
        say(`[${t}] ${line} -> health ${p.health} of ${p.maxHealth}, energy ${p.energy} of ${p.maxEnergy}: no item left`);
        break;
      }
      const o = items[0];
      used.add(o.name);
      say(`[${t}] ${line} -> health ${p.health}, energy ${p.energy}: use ${o.class} ${o.name} (gives health ${o.gives[0]}, energy ${o.gives[1]}) at ${o.dist}`);
      if (!(await runBot(`${id}u${k}`, `use ${o.name} timeout 30`))) stopped = true;
    }
    if (stopped && exited) break;
    lastFailed = false;
    continue;
  }
  const result = await runBot(id, line);
  if (!result) break;
  if (result[1] === "fail") failedSinceGrab = true;
  if (result[1] === "fail" && !optional) failed = true;
}
say(failed ? "RESULT fail" : "RESULT ok");
if (!opts.keep) stop();
await sleep(0.5);
process.exit(failed ? 1 : 0);
