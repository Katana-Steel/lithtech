#!/usr/bin/env node
// Drive a silent macOS game run from a step script, for animation tests.
//
// The game runs with ALSOFT_DRIVERS=null and LT_NO_RAISE=1, so it makes no sound and does not take the focus.
// LT_RUNDIR sets the run dir (default: build-macos/rundir of this repository).
// LT_TESTOUT sets the directory of the logs and frames (default: /tmp/anim-test).
// TS sets the time scale (default 4). DUMP_EVERY sets the frame dump period in frames (default 10).
//
// usage: anim_drive.mjs <world | load:<save>> <logname> <steps.txt> [timeout in seconds]
// Steps (one per line):
//   wait <regex> [seconds]   wait for a new log line that matches
//   sleep <seconds>
//   cmd <level command>      appended to the command file (sent at the next flush)
//   flush                    write the pending commands
//   key <input line>         appended to the input file, written at once
//   shot <name>              copy the last dumped frame to shots/<name>.png (needs ImageMagick)
//   grab <regex>             wait for a log line that matches and keep its group 1 as $Z for the next steps
import { spawn, spawnSync } from "node:child_process";
import { appendFileSync, closeSync, existsSync, mkdirSync, openSync, readFileSync, readSync, renameSync, rmSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const REPO = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
const RUN = process.env.LT_RUNDIR ?? join(REPO, "build-macos", "rundir");
const OUT = process.env.LT_TESTOUT ?? "/tmp/anim-test";
const [world, logname, steps, totalArg] = process.argv.slice(2);
if (!steps) {
  console.error("usage: anim_drive.mjs <world | load:<save>> <logname> <steps.txt> [timeout in seconds]");
  process.exit(2);
}
const total = totalArg ? Number(totalArg) : 300;
mkdirSync(join(OUT, "shots"), { recursive: true });
for (const f of ["animcmd.txt", "animinput.txt"]) rmSync(join(RUN, f), { force: true });
const frame = join(OUT, `frame-${logname}.ppm`);
const logPath = join(OUT, `${logname}.log`);
const env = {
  ...process.env,
  ALSOFT_DRIVERS: "null", LT_NO_RAISE: "1", LT_CONSOLE_STDERR: "1",
  LT_DEBUG_ANIM: "1", LT_DEBUG_DIALOGUE: "1", LT_DEBUG_COMMANDS: "1",
  LT_DEBUG_CMDFILE: "animcmd.txt", LT_DEBUG_INPUTFILE: "animinput.txt",
  LT_GL_DUMP: frame, LT_GL_DUMP_EVERY: process.env.DUMP_EVERY ?? "10",
};
const args = ["-rez", "GameDLL.rez", "-rez", "Gamep3.rez", "-rez", "Gamep4.rez", "-rez", "gamep5.rez",
  "-rez", "gamep6.rez", "+TimeScale", process.env.TS ?? "4", "+DisableMovies", "1",
  // The steps press no key for the post-load screen after each load: LoadScreenWait 0 skips it.
  "+LoadScreenWait", "0"];
if (world.startsWith("load:")) args.push("+load", world.slice(5));
else args.push("+runworld", "worlds/retailsingleplayer/" + world);

const logFd = openSync(logPath, "w");
const game = spawn("./Lithtech", args, { cwd: RUN, env, stdio: ["ignore", logFd, logFd] });
let exited = false;
game.on("exit", () => { exited = true; });
for (const signal of ["SIGINT", "SIGTERM"]) {
  process.on(signal, () => {
    if (!exited) game.kill("SIGKILL");
    process.exit(1);
  });
}
const start = Date.now();
const elapsed = () => (Date.now() - start) / 1000;
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));

let pos = 0;
function newLines() {
  const size = statSync(logPath).size;
  if (size <= pos) return [];
  const buf = Buffer.alloc(size - pos);
  const fd = openSync(logPath, "r");
  readSync(fd, buf, 0, buf.length, pos);
  closeSync(fd);
  const cut = buf.lastIndexOf(0x0a) + 1;
  pos += cut;
  return buf.toString("latin1", 0, cut).split(/\r?\n/).filter((l, i, a) => i < a.length - 1 || l);
}

async function waitFor(rx, limit, onMatch) {
  const t0 = Date.now();
  while ((Date.now() - t0) / 1000 < limit && !exited) {
    for (const l of newLines()) {
      const m = l.match(rx);
      if (m) { onMatch?.(m); return true; }
    }
    await sleep(0.2);
  }
  return false;
}

async function stop(code) {
  if (!exited) {
    game.kill("SIGTERM");
    const t0 = Date.now();
    while (!exited && Date.now() - t0 < 5000) await sleep(0.1);
    if (!exited) game.kill("SIGKILL");
  }
  closeSync(logFd);
  process.exit(code);
}

const vars = {};
let pending = [];
try {
  for (const raw of readFileSync(steps, "utf8").split("\n")) {
    let line = raw.replace(/\r$/, "");
    if (!line.trim() || line.startsWith("#")) continue;
    for (const [k, v] of Object.entries(vars)) line = line.replaceAll("$" + k, v);
    const sp = line.indexOf(" ");
    const op = sp < 0 ? line : line.slice(0, sp);
    const arg = sp < 0 ? "" : line.slice(sp + 1);
    if (elapsed() > total || exited) {
      console.log("stopped early at:", line);
      await stop(1);
    }
    if (op === "wait") {
      const m = arg.match(/^(.*?)(?:\s+(\d+(?:\.\d+)?))?$/);
      const ok = await waitFor(new RegExp(m[1]), Number(m[2] ?? 120));
      console.log((ok ? "ok   " : "TIMEOUT ") + line, `t=${elapsed().toFixed(0)}`);
    } else if (op === "grab") {
      const ok = await waitFor(new RegExp(arg), 120, (m) => { vars.Z = m[1]; });
      console.log((ok ? "ok   " : "TIMEOUT ") + line, vars.Z ?? "None", `t=${elapsed().toFixed(0)}`);
    } else if (op === "sleep") {
      await sleep(Number(arg));
    } else if (op === "cmd") {
      pending.push(arg);
    } else if (op === "flush") {
      writeFileSync(join(RUN, "animcmd.tmp"), pending.join("\n") + "\n");
      renameSync(join(RUN, "animcmd.tmp"), join(RUN, "animcmd.txt"));
      pending = [];
    } else if (op === "key") {
      appendFileSync(join(RUN, "animinput.txt"), arg + "\n");
    } else if (op === "shot") {
      await sleep(0.5);
      if (existsSync(frame)) {
        spawnSync("magick", [frame, join(OUT, "shots", `${arg}.png`)]);
        console.log("shot", arg);
      }
    }
  }
  await stop(0);
} finally {
  if (!exited) game.kill("SIGKILL");
}
