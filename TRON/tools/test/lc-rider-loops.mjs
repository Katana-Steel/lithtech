#!/usr/bin/env node
// Loop detector for the AI light cycle riders. It reads game logs written with LT_DEBUG_LIGHTCYCLE=1.
//
// Usage: node TRON/tools/test/lc-rider-loops.mjs [--json] [--svg <dir>] [-v] <game.log>...
//
// A ride is one rider from its first move (the end of its rez-in, else its "LTCYCLE add" line) to its crash, or to the last line of the rider before the
// next add of the same name (a reset) or the end of the log. The trail is the start point, the corners of the
// turn lines and the end point.
//
// A loop: 3 or more turns in a row to the same side, with each leg between them shorter than --leg (default
// 3000 units), that close the trail. The trail is closed if the leg after the third turn crosses or touches the
// leg before the first turn, or if a fourth turn to the same side comes before that leg reaches it (a spiral).
// A loop that ends in a self-crash: the rider hits its own trail before its next turn to the other side, or
// within 3 s after the closing turn.
// Each loop gives its entry turn (the last turn of the run, or before it, that had a choice: not a
// "front+left blocked" or "front+right blocked" turn) and what encloses it: the kinds of the front sensor hits
// of its turns (own trail, other rider, player, world). A loop is "own" if its own trail blocks the front of more
// than half of its forced turns, else "boxed" (the other trails or the world close it).
// Circling: the rider stays for --window seconds (default 6) inside a box of --box units (default 3000), and turns
// a net 4 quarter turns or more to one side in that window. The circling time is the union of these windows.
// Laps (any size): the rider passes the same place (within --lap-radius units, default 400) with the same heading
// for the third time within --lap-window seconds (default 30), with a net 4 quarter turns or more to one side between
// two passes in a row, always to the same side (a U-turn, a zigzag or a figure eight is not a lap). A lap run is the
// time from the first of these passes to the last; the lapping time is the union of the lap runs. The laps of a run are
// its largest net rotation from its start, in full turns. A run of --box units or more is a room lap, a smaller one a
// circle.
// --grid: draw the arena grid of the bot trace (<log dir>.trace, "k":"grid") under the plots.
import { readFileSync, writeFileSync, mkdirSync, existsSync } from "node:fs";
import { join, basename, dirname } from "node:path";

const args = process.argv.slice(2);
const opt = { leg: 3000, window: 6, box: 3000, lapRadius: 400, lapWindow: 30, json: false, svg: null, verbose: false, grid: false };
const files = [];
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === "--json") opt.json = true;
  else if (a === "-v") opt.verbose = true;
  else if (a === "--svg") opt.svg = args[++i];
  else if (a === "--leg") opt.leg = +args[++i];
  else if (a === "--window") opt.window = +args[++i];
  else if (a === "--box") opt.box = +args[++i];
  else if (a === "--lap-radius") opt.lapRadius = +args[++i];
  else if (a === "--lap-window") opt.lapWindow = +args[++i];
  else if (a === "--grid") opt.grid = true;
  else files.push(a);
}
if (!files.length) {
  console.error("usage: lc-rider-loops.mjs [--json] [--svg <dir>] [-v] [--leg u] [--window s] [--box u] [--lap-radius u] [--lap-window s] [--grid] <game.log>...");
  process.exit(2);
}

const num = (s) => Number(s);

export function parseLog(text, source) {
  const rides = [];
  const open = new Map();
  const riders = new Set();
  let lastT = 0;
  let pendingCause = new Map();
  // A sandbox reset starts a new epoch: the plots draw the rides of one epoch together.
  let epoch = 0;
  const close = (name, ride, end) => {
    ride.end = end;
    rides.push(ride);
    open.delete(name);
  };
  for (const raw of text.split("\n")) {
    const line = raw.replace(/^CONSOLE /, "");
    const tm = line.match(/ t=(-?[\d.]+)/);
    if (tm) lastT = num(tm[1]);
    if (/^LTSANDBOX reset /.test(line)) epoch++;
    let m;
    if ((m = line.match(/^LTCYCLE add (\S+) color=(\S+) start=\((-?\d+) (-?\d+) (-?\d+)\).* t=([\d.]+)/))) {
      const [, name, color, x, , z, t] = m;
      const prev = open.get(name);
      if (prev) close(name, prev, { kind: "reset", t: prev.lastT, x: prev.lastX, z: prev.lastZ });
      open.set(name, { source, name, color, epoch, t0: num(t), pts: [{ x: num(x), z: num(z), t: num(t) }], turns: [], corners: [], states: {}, lastT: num(t), lastX: num(x), lastZ: num(z) });
      continue;
    }
    if ((m = line.match(/^LTCYCLE ai (\S+) start /))) { riders.add(m[1]); continue; }
    if ((m = line.match(/^LTCYCLE ai (\S+) rides after its rez-in t=([\d.]+)/))) {
      const ride = open.get(m[1]);
      if (ride && !ride.turns.length) { ride.t0 = num(m[2]); ride.pts[0].t = ride.t0; ride.lastT = ride.t0; }
      continue;
    }
    if ((m = line.match(/^LTCYCLE ai (\S+) turn (right|left) (\d) -> (\d) at \((-?\d+) (-?\d+)\) state (\d) \(([^)]*)\) speed (\d+) front (-?\d+) step [\d.]+(?: t=([\d.]+) hist (\S+) (.*))?/))) {
      const ride = open.get(m[1]);
      if (!ride) continue;
      const t = m[11] != null ? num(m[11]) : lastT;
      const turn = { dir: m[2] === "right" ? 1 : -1, from: num(m[3]), to: num(m[4]), x: num(m[5]), z: num(m[6]), state: num(m[7]), why: m[8], speed: num(m[9]), front: num(m[10]), t, hist: m[12] ?? "", sense: m[13] ?? "" };
      ride.turns.push(turn);
      ride.pts.push({ x: turn.x, z: turn.z, t });
      ride.lastT = t; ride.lastX = turn.x; ride.lastZ = turn.z;
      continue;
    }
    if ((m = line.match(/^LTCYCLE corner (\S+) at \((-?\d+) (-?\d+)\) t=([\d.]+)/))) {
      const ride = open.get(m[1]);
      if (ride) ride.corners.push({ x: num(m[2]), z: num(m[3]), t: num(m[4]) });
      continue;
    }
    if ((m = line.match(/^LTCYCLE (\S+) hits the trail of (\S+)/))) { pendingCause.set(m[1], m[1] === m[2] ? "own trail" : `trail of ${m[2]}`); continue; }
    if ((m = line.match(/^LTCYCLE ai (\S+) hits the world in state (\d)/))) { pendingCause.set(m[1], "world"); continue; }
    if ((m = line.match(/^LTCYCLE ai (\S+) is stuck/))) { pendingCause.set(m[1], "stuck"); continue; }
    if ((m = line.match(/^LTCYCLE body of (\S+) touches (\S+)/))) {
      if (!pendingCause.has(m[1])) pendingCause.set(m[1], `body of ${m[2]}`);
      if (!pendingCause.has(m[2])) pendingCause.set(m[2], `body of ${m[1]}`);
      continue;
    }
    if ((m = line.match(/^LTCYCLE missile \d+ hits the cycle of (\S+)/))) { pendingCause.set(m[1], "missile"); continue; }
    if ((m = line.match(/^LTCYCLE crash (\S+) at \((-?\d+) (-?\d+) (-?\d+)\) t=([\d.]+)/))) {
      const ride = open.get(m[1]);
      const cause = pendingCause.get(m[1]) ?? "unknown";
      pendingCause.delete(m[1]);
      if (!ride) continue;
      close(m[1], ride, { kind: "crash", cause, t: num(m[5]), x: num(m[2]), z: num(m[4]) });
      continue;
    }
    if ((m = line.match(/^LTCYCLE speed (\S+) (\d+) t=([\d.]+)/))) {
      const ride = open.get(m[1]);
      if (ride) ride.lastT = num(m[3]);
    }
  }
  for (const [name, ride] of open) close(name, ride, { kind: "end", t: ride.lastT, x: null, z: null });
  for (const r of rides) r.rider = riders.has(r.name);
  return rides;
}

const dist = (a, b) => Math.hypot(a.x - b.x, a.z - b.z);
const KIND = { 2: "own", 4: "rider", 8: "player", 16: "world" };
const forced = (t) => /^front\+(left|right) blocked$/.test(t.why);
function frontKind(t) {
  const m = t.sense.match(/F (\d+)\//);
  return m ? KIND[+m[1]] ?? null : null;
}

// The end point of a ride without a crash point: the last corner, moved along the last heading for the time left.
function endPoint(ride) {
  if (ride.end.x != null) return { x: ride.end.x, z: ride.end.z, t: ride.end.t };
  const last = ride.pts[ride.pts.length - 1];
  const turn = ride.turns[ride.turns.length - 1];
  const h = turn ? turn.to : null;
  const v = turn ? turn.speed : 1800;
  const d = Math.max(0, ride.end.t - last.t) * v;
  const dir = h == null ? [0, 0] : [[0, 1], [1, 0], [0, -1], [-1, 0]][h];
  return { x: last.x + dir[0] * d, z: last.z + dir[1] * d, t: ride.end.t };
}

function segTouch(a0, a1, b0, b1, tol) {
  const minX = (p, q) => Math.min(p.x, q.x), maxX = (p, q) => Math.max(p.x, q.x);
  const minZ = (p, q) => Math.min(p.z, q.z), maxZ = (p, q) => Math.max(p.z, q.z);
  return minX(a0, a1) <= maxX(b0, b1) + tol && minX(b0, b1) <= maxX(a0, a1) + tol &&
    minZ(a0, a1) <= maxZ(b0, b1) + tol && minZ(b0, b1) <= maxZ(a0, a1) + tol;
}

export function analyzeRide(ride) {
  const pts = [...ride.pts, endPoint(ride)];
  // A crash without a logged cause (a build before the corner log): the crash point on the own trail.
  if (ride.end.kind === "crash" && ride.end.cause === "unknown") {
    const e = pts[pts.length - 1];
    for (let k = 0; k + 3 < pts.length; k++) if (segTouch(pts[k], pts[k + 1], e, e, 40)) { ride.end.cause = "own trail"; break; }
  }
  const turns = ride.turns;
  const loops = [];
  let i = 0;
  while (i < turns.length) {
    let j = i;
    while (j + 1 < turns.length && turns[j + 1].dir === turns[i].dir && dist(pts[j + 1], pts[j + 2]) < opt.leg) j++;
    const runLen = j - i + 1;
    if (runLen >= 3 && dist(pts[i + 1], pts[i + 2]) < opt.leg) {
      // pts[k + 1] is the corner of turns[k]; leg0 = pts[i]..pts[i + 1], leg3 = pts[i + 3]..pts[i + 4].
      const leg0 = [pts[i], pts[i + 1]];
      const leg3 = [pts[i + 3], pts[i + 4]];
      const touches = segTouch(leg0[0], leg0[1], leg3[0], leg3[1], 64);
      const spiral = runLen >= 4;
      const box = boxOf(pts.slice(i + 1, i + 4));
      if (touches || spiral || (j + 2 === pts.length - 1 && ride.end.kind === "crash")) {
        const close = turns[i + 2];
        const nextOther = turns.slice(j + 1).find((t) => t.dir !== turns[i].dir);
        const ownCrash = ride.end.kind === "crash" && ride.end.cause === "own trail";
        const selfCrash = ownCrash && (!nextOther || ride.end.t <= nextOther.t || ride.end.t - turns[j].t <= 3);
        let e = i + 1 < turns.length && !forced(turns[i]) ? i : -1;
        for (let k = j; k >= 0 && e < 0; k--) if (!forced(turns[k])) e = k;
        const kinds = {};
        for (const t of turns.slice(i, j + 1)) { const k = frontKind(t); if (k) kinds[k] = (kinds[k] ?? 0) + 1; }
        const nForced = turns.slice(i, j + 1).filter(forced).length;
        const own = turns.slice(i, j + 1).filter((t) => forced(t) && frontKind(t) === "own").length;
        loops.push({ t0: turns[i].t, t1: turns[j].t, turns: runLen, encl: own * 2 > nForced ? "own" : "boxed", kinds,
          entry: e >= 0 ? { why: turns[e].why, state: turns[e].state, t: turns[e].t, sense: turns[e].sense, hist: turns[e].hist } : null, side: turns[i].dir > 0 ? "right" : "left", size: Math.round(Math.max(box.w, box.h)),
          closed: touches ? "touch" : (spiral ? "spiral" : "crash"), selfCrash,
          whys: turns.slice(i, j + 1).map((t) => `${t.why}/s${t.state}`), senses: turns.slice(i, j + 1).map((t) => t.sense), hists: turns.slice(i, j + 1).map((t) => t.hist) });
      }
    }
    i = j + 1;
  }
  const circling = circlingTime(pts, turns);
  const laps = lapRuns(pts, turns);
  const t1 = ride.end.t;
  return { name: ride.name, color: ride.color, source: ride.source, epoch: ride.epoch, t0: ride.t0, survival: +(t1 - ride.t0).toFixed(2), end: ride.end.kind, cause: ride.end.cause ?? null,
    turns: turns.length, loops, circling: +circling.toFixed(2), laps, lapping: +laps.reduce((a, l) => a + l.t1 - l.t0, 0).toFixed(2), pts };
}

function boxOf(ps) {
  let x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity;
  for (const p of ps) { x0 = Math.min(x0, p.x); x1 = Math.max(x1, p.x); z0 = Math.min(z0, p.z); z1 = Math.max(z1, p.z); }
  return { w: x1 - x0, h: z1 - z0 };
}

// Positions each 0.1 s by time between the trail points (the speed of a leg is taken as constant).
function sample(pts) {
  const out = [];
  for (let k = 0; k + 1 < pts.length; k++) {
    const a = pts[k], b = pts[k + 1];
    const dt = Math.max(1e-6, b.t - a.t);
    for (let t = a.t; t < b.t; t += 0.1) { const f = (t - a.t) / dt; out.push({ t, x: a.x + (b.x - a.x) * f, z: a.z + (b.z - a.z) * f }); }
  }
  if (pts.length) out.push(pts[pts.length - 1]);
  return out;
}

// Positions each 0.05 s with the heading of the leg.
function sampleHeading(pts, turns) {
  const out = [];
  for (let k = 0; k + 1 < pts.length; k++) {
    const a = pts[k], b = pts[k + 1];
    const h = k > 0 ? turns[k - 1].to : (turns.length ? turns[0].from : null);
    const dt = Math.max(1e-6, b.t - a.t);
    for (let t = a.t; t < b.t; t += 0.05) { const f = (t - a.t) / dt; out.push({ t, h, x: a.x + (b.x - a.x) * f, z: a.z + (b.z - a.z) * f }); }
  }
  return out;
}

function lapRuns(pts, turns) {
  const s = sampleHeading(pts, turns);
  const net = (a, b) => turns.filter((t) => t.t > a && t.t <= b).reduce((x, t) => x + t.dir, 0);
  const r2 = opt.lapRadius * opt.lapRadius;
  const near = (p, q) => p.h === q.h && (p.x - q.x) ** 2 + (p.z - q.z) ** 2 < r2;
  const marks = [];
  for (let a = 0; a < s.length; a++) {
    // The passes before sample a: each run of samples near it, back to the start of the window.
    // A pass counts if the rider turned a net full turn since the pass after it, to the same side as the others.
    const passes = [s[a].t];
    let side = 0;
    let b = a - 1;
    while (b >= 0 && near(s[a], s[b])) b--;
    for (; b >= 0 && s[b].t >= s[a].t - opt.lapWindow; b--) {
      if (!near(s[a], s[b])) continue;
      const tPass = s[b].t;
      while (b > 0 && near(s[a], s[b - 1])) b--;
      const n = net(tPass, passes[passes.length - 1]);
      if (Math.abs(n) < 4 || (side && Math.sign(n) !== side)) continue;
      side = Math.sign(n);
      passes.push(tPass);
      if (passes.length >= 3) break;
    }
    if (passes.length >= 3) marks.push([passes[passes.length - 1], s[a].t]);
  }
  const runs = [];
  for (const m of marks) {
    const cur = runs[runs.length - 1];
    if (cur && m[0] <= cur.t1) cur.t1 = Math.max(cur.t1, m[1]);
    else runs.push({ t0: m[0], t1: m[1] });
  }
  for (const r of runs) {
    const inRun = s.filter((p) => p.t >= r.t0 && p.t <= r.t1);
    const b = boxOf(inRun);
    r.size = Math.round(Math.max(b.w, b.h));
    let c = 0, lo = 0, hi = 0;
    for (const t of turns) if (t.t > r.t0 && t.t <= r.t1) { c += t.dir; lo = Math.min(lo, c); hi = Math.max(hi, c); }
    r.laps = Math.floor(Math.max(hi, -lo) / 4);
    r.t0 = +r.t0.toFixed(2); r.t1 = +r.t1.toFixed(2);
  }
  return runs;
}

function circlingTime(pts, turns) {
  const s = sample(pts);
  const net = (a, b) => Math.abs(turns.filter((t) => t.t >= a && t.t <= b).reduce((x, t) => x + t.dir, 0));
  const marks = [];
  let k = 0;
  for (let a = 0; a < s.length; a++) {
    while (k < s.length && s[k].t < s[a].t + opt.window) k++;
    if (k >= s.length) break;
    const b = boxOf(s.slice(a, k + 1));
    if (Math.max(b.w, b.h) < opt.box && net(s[a].t, s[k].t) >= 4) marks.push([s[a].t, s[k].t]);
  }
  let total = 0, cur = null;
  for (const m of marks) {
    if (cur && m[0] <= cur[1]) cur[1] = Math.max(cur[1], m[1]);
    else { if (cur) total += cur[1] - cur[0]; cur = [...m]; }
  }
  if (cur) total += cur[1] - cur[0];
  return total;
}

// The first arena grid of a bot trace: free cells as runs [row, first column, last column].
function readGrid(trace) {
  if (!existsSync(trace)) return null;
  const text = readFileSync(trace, "utf8");
  const end = text.indexOf("\n");
  const g = JSON.parse(end < 0 ? text : text.slice(0, end));
  return g.k === "grid" ? g : null;
}

function svgOf(rides, title, ctx = [], grid = null) {
  const all = [...rides.flatMap((r) => r.pts), ...ctx.flatMap((o) => o.pts)];
  const b = boxOf(all);
  let x0 = Math.min(...all.map((p) => p.x)), z1 = Math.max(...all.map((p) => p.z));
  const span = Math.max(b.w, b.h, 1000) * 1.05, W = 900, sc = W / span;
  const px = (p) => `${((p.x - x0) * sc + 10).toFixed(1)},${((z1 - p.z) * sc + 30).toFixed(1)}`;
  const colors = ["#e5484d", "#f5d90a", "#f76b15", "#30a46c", "#8e4ec6", "#0090ff", "#ffffff"];
  let s = `<svg xmlns="http://www.w3.org/2000/svg" width="${W + 20}" height="${Math.round(b.h * sc + 60)}" style="background:#111">`;
  if (grid) {
    for (const [row, c0, c1] of grid.runs) {
      const a = px({ x: grid.ox + c0 * grid.cell, z: grid.oz + (row + 1) * grid.cell }).split(",");
      s += `<rect x="${a[0]}" y="${a[1]}" width="${((c1 - c0 + 1) * grid.cell * sc).toFixed(1)}" height="${(grid.cell * sc).toFixed(1)}" fill="#2a2a2a"/>`;
    }
  }
  s += `<text x="10" y="20" fill="#ddd" font-family="monospace" font-size="14">${title}</text>`;
  for (const o of ctx) s += `<polyline fill="none" stroke="#5ac8fa" stroke-width="1.5" stroke-dasharray="6 3" points="${o.pts.map(px).join(" ")}"/>`;
  rides.forEach((r, i) => {
    const c = colors[i % colors.length];
    s += `<polyline fill="none" stroke="${c}" stroke-width="2" points="${r.pts.map(px).join(" ")}"/>`;
    s += `<circle cx="${px(r.pts[0]).split(",")[0]}" cy="${px(r.pts[0]).split(",")[1]}" r="4" fill="${c}"/>`;
    const e = r.pts[r.pts.length - 1];
    if (r.end === "crash") s += `<text x="${px(e).split(",")[0]}" y="${px(e).split(",")[1]}" fill="${c}" font-family="monospace" font-size="16">x</text>`;
    s += `<text x="10" y="${Math.round(b.h * sc + 50) - 16 * (rides.length - 1 - i)}" fill="${c}" font-family="monospace" font-size="12">${r.name}: ${r.end}${r.cause ? " (" + r.cause + ")" : ""} ${r.survival} s, loops ${r.loops.length}, circling ${r.circling} s, laps ${r.laps.reduce((a, l) => a + l.laps, 0)} (${r.lapping} s)</text>`;
  });
  return s + "</svg>";
}

const results = [];
for (const f of files) {
  const all = parseLog(readFileSync(f, "utf8"), f);
  const res = all.filter((r) => r.rider).map(analyzeRide);
  // The other cycles (the player) from their corner lines, for the plots only.
  const others = all.filter((r) => !r.rider).map((r) => ({ name: r.name, epoch: r.epoch, pts: [...r.pts, ...r.corners, ...(r.end.x != null ? [{ x: r.end.x, z: r.end.z, t: r.end.t }] : [])] }));
  results.push(...res);
  if (opt.svg) {
    mkdirSync(opt.svg, { recursive: true });
    const groups = new Map();
    for (const r of res) { if (!groups.has(r.epoch)) groups.set(r.epoch, []); groups.get(r.epoch).push(r); }
    for (const [k, g] of groups) {
      const ctx = others.filter((o) => o.epoch === k);
      const grid = opt.grid ? readGrid(`${dirname(f)}.trace`) : null;
      writeFileSync(join(opt.svg, `${basename(dirname(f))}-${String(k).padStart(2, "0")}.svg`), svgOf(g, `${basename(dirname(f))} ride ${k + 1}`, ctx, grid));
    }
  }
}

const n = results.length;
const loops = results.reduce((a, r) => a + r.loops.length, 0);
const ridesWithLoop = results.filter((r) => r.loops.length).length;
const selfCrashLoops = results.reduce((a, r) => a + r.loops.filter((l) => l.selfCrash).length, 0);
const ownLoops = results.reduce((a, r) => a + r.loops.filter((l) => l.encl === "own").length, 0);
const entries = {};
for (const r of results) for (const l of r.loops) { const k = `${l.encl}: ${l.entry ? l.entry.why : "-"}`; entries[k] = (entries[k] ?? 0) + 1; }
const crashes = results.filter((r) => r.end === "crash");
const own = crashes.filter((r) => r.cause === "own trail").length;
const circ = results.reduce((a, r) => a + r.circling, 0);
const lapping = results.reduce((a, r) => a + r.lapping, 0);
const lapRunsAll = results.flatMap((r) => r.laps);
const lapCount = lapRunsAll.reduce((a, l) => a + l.laps, 0);
const ridden = results.reduce((a, r) => a + r.survival, 0);
const summary = { rides: n, loops, ownLoops, boxedLoops: loops - ownLoops, entries, ridesWithLoop, loopsPerRide: n ? loops / n : 0, selfCrashLoops, crashes: crashes.length, ownTrailCrashes: own,
  circlingSeconds: +circ.toFixed(1), lapRuns: lapRunsAll.length, roomLapRuns: lapRunsAll.filter((l) => l.size >= opt.box).length, laps: lapCount, ridesWithLaps: results.filter((r) => r.laps.length).length,
  lappingSeconds: +lapping.toFixed(1), lappingShare: ridden ? lapping / ridden : 0, riddenSeconds: +ridden.toFixed(1), circlingShare: ridden ? circ / ridden : 0,
  meanSurvival: n ? ridden / n : 0, causes: Object.fromEntries([...new Set(crashes.map((r) => r.cause))].map((c) => [c, crashes.filter((r) => r.cause === c).length])) };
if (opt.json) {
  console.log(JSON.stringify({ summary, rides: results.map(({ pts, ...r }) => r) }, null, 1));
} else {
  if (opt.verbose) {
    for (const r of results) {
      console.log(`${r.source} ${r.name} ${r.survival} s ${r.end}${r.cause ? " " + r.cause : ""}, ${r.turns} turns, circling ${r.circling} s`);
      for (const l of r.laps) console.log(`   laps t=${l.t0.toFixed(2)}..${l.t1.toFixed(2)} ${l.laps} laps, size ${l.size}`);
      for (const l of r.loops) console.log(`   loop t=${l.t0.toFixed(2)}..${l.t1.toFixed(2)} ${l.turns} ${l.side} size ${l.size} ${l.closed} ${l.encl} ${JSON.stringify(l.kinds)}${l.selfCrash ? " SELF-CRASH" : ""}; entry ${l.entry ? `${l.entry.why}/s${l.entry.state} hist ${l.entry.hist} ${l.entry.sense}` : "-"}: ${l.whys.join(", ")}`);
    }
  }
  console.log(`rides ${n}, loops ${loops} (${summary.loopsPerRide.toFixed(2)} per ride, ${ridesWithLoop} rides with one; own ${ownLoops}, boxed ${loops - ownLoops}), loops that end in a self-crash ${selfCrashLoops}`);
  console.log(`loop entries: ${JSON.stringify(entries)}`);
  console.log(`crashes ${crashes.length}, own trail ${own}; causes ${JSON.stringify(summary.causes)}`);
  console.log(`circling ${summary.circlingSeconds} s of ${summary.riddenSeconds} s ridden (${(100 * summary.circlingShare).toFixed(1)} %), mean survival ${summary.meanSurvival.toFixed(1)} s`);
console.log(`lap runs ${summary.lapRuns} (${summary.roomLapRuns} room laps of ${opt.box} units or more, ${summary.ridesWithLaps} rides with one, ${lapCount} laps), lapping ${summary.lappingSeconds} s (${(100 * summary.lappingShare).toFixed(1)} %)`);
}
