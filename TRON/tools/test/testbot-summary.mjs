#!/usr/bin/env node
// Summarize test bot runs: one line for each run, from the driver transcript (<out>/run.txt or <out>.drv)
// and the bot log (<out>/bot.cmd.log).
//
// usage: testbot-summary.mjs <out dir>...
//
// Columns: result, game time at the end, deaths, path failures, grid fallbacks, replans from the feet, the most jumps of
// one command to one landing point, hits on walks (count and health),
// fights (count and health lost), the end reasons of the guard fights, cycle crashes, rides and wins (no crash, then each `wait-for object <rider> gone` line before the next ride is ok), the use and download lines that
// activated and how many of them did it on the first approach (no new stand, no failed pose), and the failed lines.
import { existsSync, readFileSync } from "node:fs";

const read = (p) => (existsSync(p) ? readFileSync(p, "utf8") : "");

function summarize(dir) {
  const drv = read(dir + ".drv") || read(`${dir}/run.txt`);
  const log = read(`${dir}/bot.cmd.log`);
  const s = { run: dir.split("/").pop() };
  s.result = /RESULT ok/.test(drv) ? "ok" : /RESULT/.test(drv) ? "FAIL" : "running";
  const times = [...drv.matchAll(/^\[(\d+\.\d)\]/gm)];
  s.time = times.length ? Math.round(+times[times.length - 1][1]) : 0;
  s.deaths = (log.match(/ info death/g) || []).length;
  s.pathFails = (log.match(/path failure/g) || []).length;
  s.fallbacks = (log.match(/fallback to the grid/g) || []).length;
  s.replans = (log.match(/ info replan \d+ from/g) || []).length;
  // The most jumps of one command to one landing point (16 units apart count as one).
  const jumps = {};
  for (const m of log.matchAll(/LTBOT (\S+) info jump at \([^)]*\) to \((-?\d+) (-?\d+) (-?\d+)\)/g)) {
    const key = [m[1], ...[m[2], m[3], m[4]].map((v) => Math.round(+v / 16))].join(" ");
    jumps[key] = (jumps[key] || 0) + 1;
  }
  s.jumpRepeat = Math.max(0, ...Object.values(jumps));
  const walkHits = [...log.matchAll(/ (\d+) health lost on the walk/g)];
  s.walkHits = walkHits.length;
  s.walkHealth = walkHits.reduce((a, m) => a + +m[1], 0);
  const fights = [...log.matchAll(/LTBOT \S+ (ok|fail) .*?(\d+) health lost, \d+ s/g)];
  s.fights = fights.length;
  s.fightHealth = fights.reduce((a, m) => a + +m[2], 0);
  const guard = {};
  for (const m of log.matchAll(/LTBOT \S+g (ok|fail) ([a-z ]+?)(?: for| within| \(|:|$)/gm)) guard[`${m[1]} ${m[2]}`] = (guard[`${m[1]} ${m[2]}`] || 0) + 1;
  s.guard = Object.entries(guard).map(([k, v]) => `${v}x ${k}`).join(", ") || "-";
  s.shooterWalks = (log.match(/walk to it for a line of fire/g) || []).length;
  const rides = drv.match(/^\[[\d.]+\] s\S+ ride(-route)? .*-> .*$/gm) || [];
  s.crashes = rides.filter((l) => /-> fail the cycle crashed/.test(l)).length;
  s.rides = rides.length;
  // A win: a ride without a crash, then each "wait-for object <rider> gone" line before the next ride is ok.
  s.wins = 0;
  for (const part of drv.split(/^(?=\[[\d.]+\] s\S+ ride(?:-route)? )/m).slice(1)) {
    const gone = part.match(/^\[[\d.]+\] s\S+ \??wait-for object \S+ gone .*$/gm) || [];
    if (!/^[^\n]*-> fail/.test(part) && gone.length && gone.every((l) => /-> ok/.test(l))) s.wins++;
  }
  const fails = [...drv.matchAll(/^\[[\d.]+\] (s\S+) .*?-> fail (.*)$/gm)].map((m) => `${m[1]}: ${m[2].slice(0, 70)}`);
  // A use is on the first approach if its command id logs no new stand of the aim sweep and no failed pose.
  const uses = new Map();
  for (const m of log.matchAll(/LTBOT (s\S+) start (use|download) /g)) uses.set(m[1], { ok: false, retry: false });
  for (const m of log.matchAll(/LTBOT (s\S+) (info|ok) (.*)$/gm)) {
    const u = uses.get(m[1]);
    if (!u) continue;
    if (m[2] === "ok" && /^(activated|downloaded)/.test(m[3])) u.ok = true;
    if (/^(no target: try|pose \d+ fails|no activation pose left)/.test(m[3])) u.retry = true;
  }
  const done = [...uses.values()].filter((u) => u.ok);
  s.uses = done.length;
  s.firstApproach = done.filter((u) => !u.retry).length;
  s.fails = fails.length;
  s.lastFail = fails.length ? fails[fails.length - 1] : "";
  return s;
}

const dirs = process.argv.slice(2);
if (!dirs.length) {
  console.error("usage: testbot-summary.mjs <out dir>...");
  process.exit(2);
}
const rows = dirs.map((d) => summarize(d.replace(/\/$/, "").replace(/\.drv$/, "")));
const cols = ["run", "result", "time", "deaths", "pathFails", "fallbacks", "replans", "jumpRepeat", "walkHits", "walkHealth", "fights", "fightHealth", "shooterWalks", "crashes", "rides", "wins", "uses", "firstApproach", "fails", "guard"];
console.log("| " + cols.join(" | ") + " |");
console.log("|" + cols.map(() => "---").join("|") + "|");
for (const r of rows) console.log("| " + cols.map((c) => r[c]).join(" | ") + " |");
