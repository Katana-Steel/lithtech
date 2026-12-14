#!/usr/bin/env node
// Finds the test games that outlived their owner, and stops them on request.
//
// usage: reap.mjs [--kill] [--under <dir>] [--all]
//   Lists the Lithtech processes of this user. A game is an orphan if one of the PIDs of its LT_OWNER_PID is
//   gone, or if its parent is PID 1 and it has no LT_OWNER_PID. Only a test game (LT_TESTBOT or LT_OWNER_PID
//   in its environment) can be an orphan: a game that a player started from Tron.app also has the parent PID 1.
//   It also lists the Docker containers of testbot.mjs (label lt.testbot.owner) whose owner PIDs are gone.
//   --kill         stop the orphans by PID: SIGTERM, then SIGKILL after 3 s. Containers: docker rm -f.
//   --under <dir>  only the games whose working directory is in <dir>, for example the run dirs of one agent
//   --all          list all the Lithtech processes, not only the orphans
import { readFileSync, readlinkSync } from "node:fs";
import { basename, resolve } from "node:path";
import { spawnSync } from "node:child_process";

const argv = process.argv.slice(2);
const opts = { kill: argv.includes("--kill"), all: argv.includes("--all") };
const under = argv.indexOf("--under");
if (under >= 0) opts.under = resolve(argv[under + 1] ?? "");
const unknown = argv.filter((a, i) => a.startsWith("--") && !["--kill", "--all", "--under"].includes(a) && argv[i - 1] !== "--under");
if (unknown.length) {
  console.error("usage: reap.mjs [--kill] [--under <dir>] [--all]");
  process.exit(2);
}

const run = (cmd, args, timeout = 10000) => {
  const r = spawnSync(cmd, args, { encoding: "utf8", timeout });
  return r.status === 0 ? r.stdout : "";
};
const alive = (pid) => {
  try {
    process.kill(pid, 0);
    return true;
  } catch (e) {
    return e.code === "EPERM";
  }
};
const linux = process.platform === "linux";
function environment(pid) {
  if (linux) {
    try {
      return readFileSync(`/proc/${pid}/environ`, "latin1").split("\0").join(" ");
    } catch {
      return "";
    }
  }
  // ps -E appends the environment to the command line, for the processes of this user only.
  return run("ps", ["-Eww", "-o", "command=", "-p", String(pid)]);
}
function workDir(pid) {
  if (linux) {
    try {
      return readlinkSync(`/proc/${pid}/cwd`);
    } catch {
      return "?";
    }
  }
  const line = run("lsof", ["-a", "-d", "cwd", "-p", String(pid), "-Fn"]).split("\n").find((l) => l.startsWith("n"));
  return line ? line.slice(1) : "?";
}
const inDir = (dir, root) => dir === root || dir.startsWith(root + "/") || dir.replace(/^\/private/, "").startsWith(root.replace(/^\/private/, "") + "/");

const games = [];
for (const line of run("ps", ["-A", "-o", "pid=,ppid=,comm="]).split("\n")) {
  const m = line.trim().match(/^(\d+)\s+(\d+)\s+(.*)$/);
  if (!m || basename(m[3]) !== "Lithtech" || Number(m[1]) === process.pid) continue;
  const pid = Number(m[1]);
  const env = environment(pid);
  const test = /\bLT_(TESTBOT|OWNER_PID)=/.test(env);
  const owners = (env.match(/\bLT_OWNER_PID=([\d,]+)/)?.[1] ?? "").split(",").filter(Boolean).map(Number);
  const gone = owners.filter((o) => !alive(o));
  const ppid = Number(m[2]);
  // A game of "testbot.mjs --keep" has the parent PID 1 after its driver ends: it is an orphan only without a live owner.
  const why = !test ? "" : gone.length ? `owner ${gone.join(",")} gone` : ppid === 1 && !owners.length ? "parent PID 1, no owner" : "";
  games.push({ pid, ppid, test, owners, why, cwd: workDir(pid) });
}

let shown = 0;
const orphans = [];
for (const g of games) {
  if (opts.under && !inDir(g.cwd, opts.under)) continue;
  if (!g.why && !opts.all) continue;
  shown++;
  const kind = g.test ? `test, owners ${g.owners.join(",") || "none"}` : "not a test game";
  console.log(`${g.why ? "ORPHAN" : "ok    "} pid ${g.pid} ppid ${g.ppid} (${kind}${g.why ? ": " + g.why : ""}) cwd ${g.cwd}`);
  if (g.why) orphans.push(g);
}
if (!shown) console.log(opts.all ? "no Lithtech process" : "no orphan Lithtech process");

const containers = [];
if (!opts.under) {
  const fmt = '{{.Names}}\t{{.Label "lt.testbot.owner"}}';
  for (const line of run("docker", ["ps", "--filter", "label=lt.testbot.owner", "--format", fmt]).split("\n")) {
    const [name, owner] = line.split("\t");
    if (!name) continue;
    const gone = (owner ?? "").split(",").filter(Boolean).map(Number).filter((o) => !alive(o));
    if (!gone.length && !opts.all) continue;
    console.log(`${gone.length ? "ORPHAN" : "ok    "} container ${name} (owners ${owner}${gone.length ? `: ${gone.join(",")} gone` : ""})`);
    if (gone.length) containers.push(name);
  }
}

if (!opts.kill) {
  if (orphans.length || containers.length) console.log("run with --kill to stop the orphans");
  process.exit(0);
}
for (const g of orphans) {
  try {
    process.kill(g.pid, "SIGTERM");
  } catch {}
}
const until = Date.now() + 3000;
while (orphans.some((g) => alive(g.pid)) && Date.now() < until) spawnSync("sleep", ["0.2"]);
for (const g of orphans) {
  if (!alive(g.pid)) {
    console.log(`stopped pid ${g.pid}`);
    continue;
  }
  try {
    process.kill(g.pid, "SIGKILL");
    console.log(`stopped pid ${g.pid} with SIGKILL`);
  } catch (e) {
    console.log(`cannot stop pid ${g.pid}: ${e.message}`);
  }
}
for (const name of containers) {
  run("docker", ["rm", "-f", name], 30000);
  console.log(`removed container ${name}`);
}
