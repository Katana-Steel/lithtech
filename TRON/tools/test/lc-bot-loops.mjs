#!/usr/bin/env node
// lc-bot-loops.mjs: loops and pockets of the test bot light cycle, from LT_LC_TRACE files (fight mode).
//
// usage: node TRON/tools/test/lc-bot-loops.mjs [-v] [--json] [--svg out.svg --ride N] <trace>...
//        node TRON/tools/test/lc-bot-loops.mjs --selftest
//
// A ride is the part of a trace between two "reset" lines. If <name>.drv (the testbot.mjs transcript) is next to
// <name>.trace, the ride results (crash, time, win) come from it; else from the crash lines of the trace.
//
// The detector uses only positions, headings and turns of the trace, and the grid line (the free cells of the arena):
// - Loop: a run of 3 or more turns to the same side, in which the leg after a turn heads into the trail that the bot
//   laid before the turn two turns earlier (the ray from the turn point hits that trail before a wall). One loop for
//   each run. A tight loop encloses at most kTightCells cells.
// - Pocket: every kPocketStep s, the region of the chosen move (a flood fill of the free cells without trails, from the
//   first free cell ahead). A closed pocket: the region has less than kPocketCells cells. A pocket with a narrow mouth:
//   the obstacles grown by one cell (all gaps of 2 cells and less closed, the cells near the bot exempt) cut the region
//   to kMouthMin..kPocketCells cells and to less than half. "Pockets" counts both kinds. An own pocket has at least
//   half of its border on the bot's own trail. "Entered" counts each start of a pocket.
// - A trail keeps only its last part (kTrailLength, or the length that the trace gives), as in the game.
// - A crash after a loop: within kAfterLoop s of a loop. A crash in a pocket: within kAfterPocket s of a pocket.
import { readFileSync, existsSync, writeFileSync } from "node:fs";

const kTightCells = 4000;
const kPocketCells = 1500;
const kMouthMin = 20;
const kFloodCap = 8000;
const kPocketStep = 0.25;
const kPocketGap = 1.0;
const kAfterLoop = 10.0;
const kAfterPocket = 3.0;
const kCell = 128;
// The trail length of the cycles (MaxTrailLength) when the trace does not give it ("tm" and the 6th rider value).
const kTrailLength = 30000;

const DIR = [[1, 0], [0, 1], [-1, 0], [0, -1]];
const headingOf = (dx, dz) => (Math.abs(dx) >= Math.abs(dz) ? (dx >= 0 ? 0 : 2) : dz >= 0 ? 1 : 3);

function parseTrace(file) {
  const lines = readFileSync(file, "utf8").split("\n").filter(Boolean);
  const segs = [{ ev: [], grid: null }];
  let grid = null;
  for (const l of lines) {
    let e;
    try { e = JSON.parse(l); } catch { continue; }
    if (e.k === "reset") { segs.push({ ev: [], grid: null }); continue; }
    if (e.k === "grid") { grid = e; segs[segs.length - 1].grid = e; continue; }
    segs[segs.length - 1].ev.push(e);
  }
  // A ride without its own grid line keeps the last grid (the same arena).
  const rides = [];
  let last = null;
  for (const s of segs) {
    if (s.grid) last = s.grid;
    if (!s.ev.some((e) => e.k === "d")) continue;
    rides.push({ ev: s.ev, grid: s.grid || last });
  }
  return rides;
}

function driverResults(file) {
  const drvFile = file.replace(/\.trace$/, ".drv");
  if (drvFile === file || !existsSync(drvFile)) return null;
  const drv = readFileSync(drvFile, "utf8").split("\n");
  const rr = [];
  for (let i = 0; i < drv.length; i++) {
    const m = drv[i].match(/ride fight for (\d+) -> (ok rode (\d+) s|fail the cycle crashed after (\d+) s)/);
    if (!m) continue;
    let gone = 0, want = 0;
    for (let k = i + 1; k < drv.length && !/ reset |ride fight/.test(drv[k]); k++) {
      if (/wait-for object R\d gone/.test(drv[k])) { want++; if (/-> ok/.test(drv[k])) gone++; }
    }
    rr.push({ crashed: !!m[4], time: m[4] ? +m[4] : +m[3], win: !m[4] && want > 0 && gone === want });
  }
  return rr;
}

// The bot path: the first decision point, each turn point, the end (the crash point or the last decision).
function botPath(ev) {
  const ds = ev.filter((e) => e.k === "d");
  const crash = ev.find((e) => e.k === "crash");
  const pts = [{ x: ds[0].x, z: ds[0].z, t: ds[0].t }];
  const turns = [];
  for (const e of ev) {
    if (e.k !== "turn") continue;
    if (crash && e.t > crash.t) break;
    pts.push({ x: e.x, z: e.z, t: e.t });
    turns.push({ x: e.x, z: e.z, t: e.t, dir: e.dir, why: e.why, idx: pts.length - 1 });
  }
  const end = crash ? { x: crash.hx, z: crash.hz, t: crash.t } : { x: ds[ds.length - 1].x, z: ds[ds.length - 1].z, t: ds[ds.length - 1].t };
  pts.push(end);
  const tm = ds.find((d) => d.tm != null);
  return { pts, turns, crash, ds, trailLength: tm ? tm.tm : kTrailLength };
}

// Axis-aligned segments of the riders, from the samples of the decisions: a heading change makes an L.
function riderPaths(ds) {
  const paths = new Map();
  for (const d of ds) {
    const seen = new Set();
    for (const r of d.r) {
      const [id, x, z, h] = r;
      seen.add(id);
      let p = paths.get(id);
      if (!p || p.gone != null) { p = { id, pts: [{ x, z, t: d.t }], h, gone: null, L: r[5] != null ? r[5] : kTrailLength }; paths.set(id, p); continue; }
      const a = p.pts[p.pts.length - 1];
      if (h !== p.h) {
        const c = p.h === 0 || p.h === 2 ? { x, z: a.z, t: d.t } : { x: a.x, z, t: d.t };
        p.pts.push(c);
      }
      p.pts.push({ x, z, t: d.t });
      p.h = h;
    }
    for (const p of paths.values()) if (p.gone == null && !seen.has(p.id)) p.gone = d.t;
  }
  return [...paths.values()];
}

// A ray from (x, z) along heading h against the segments; returns the distance of the first hit or Infinity.
function rayHit(x, z, h, segs) {
  const [dx, dz] = DIR[h];
  let best = Infinity;
  for (const s of segs) {
    if (dx !== 0) {
      // the ray is along x: a segment crosses it if it spans z, at an x ahead
      const zs0 = Math.min(s.z0, s.z1), zs1 = Math.max(s.z0, s.z1);
      if (z < zs0 - 2 || z > zs1 + 2) continue;
      const xs0 = Math.min(s.x0, s.x1), xs1 = Math.max(s.x0, s.x1);
      const xh = dx > 0 ? Math.max(xs0, x) : Math.min(xs1, x);
      if (xh < xs0 - 2 || xh > xs1 + 2) continue;
      const f = (xh - x) * dx;
      if (f > 8 && f < best) best = f;
    } else {
      const xs0 = Math.min(s.x0, s.x1), xs1 = Math.max(s.x0, s.x1);
      if (x < xs0 - 2 || x > xs1 + 2) continue;
      const zs0 = Math.min(s.z0, s.z1), zs1 = Math.max(s.z0, s.z1);
      const zh = dz > 0 ? Math.max(zs0, z) : Math.min(zs1, z);
      if (zh < zs0 - 2 || zh > zs1 + 2) continue;
      const f = (zh - z) * dz;
      if (f > 8 && f < best) best = f;
    }
  }
  return best;
}

function makeGrid(g) {
  const free = new Uint8Array(g.nx * g.nz);
  for (const [k, i0, i1] of g.runs) for (let i = i0; i <= i1; i++) free[k * g.nx + i] = 1;
  let n = 0;
  for (const v of free) n += v;
  return { ...g, free, nFree: n };
}
const cellAt = (G, x, z) => {
  const i = Math.floor((x - G.ox) / G.cell), k = Math.floor((z - G.oz) / G.cell);
  return i < 0 || k < 0 || i >= G.nx || k >= G.nz ? -1 : k * G.nx + i;
};

// The distance along heading h to the first cell that is not free (Infinity without a grid).
function wallDist(G, x, z, h) {
  if (!G) return Infinity;
  const [dx, dz] = DIR[h];
  for (let f = 0; f < 60000; f += 32) {
    const c = cellAt(G, x + dx * f, z + dz * f);
    if (c < 0 || !G.free[c]) return f;
  }
  return Infinity;
}

// The trail at time t: the points laid up to t, then the head, cut to the last L units. Each segment keeps the time of
// its later point.
function trailSegments(points, t, head, L) {
  const pts = points.filter((p) => p.t <= t);
  pts.push({ x: head.x, z: head.z, t });
  const out = [];
  let left = L > 0 ? L : Infinity;
  for (let i = pts.length - 1; i > 0 && left > 0; i--) {
    const a = pts[i - 1], b = pts[i];
    const len = Math.hypot(b.x - a.x, b.z - a.z);
    if (len <= left) out.push({ x0: a.x, z0: a.z, x1: b.x, z1: b.z, t: b.t });
    else { const f = left / len; out.push({ x0: b.x + (a.x - b.x) * f, z0: b.z + (a.z - b.z) * f, x1: b.x, z1: b.z, t: b.t }); }
    left -= len;
  }
  return out;
}

function findLoops(path, G) {
  const { pts, turns } = path;
  // the heading of the leg after each turn, from the points
  const legH = (idx) => headingOf(pts[idx + 1].x - pts[idx].x, pts[idx + 1].z - pts[idx].z);
  const loops = [];
  let runStart = 0;
  let inLoop = false;
  for (let k = 0; k < turns.length; k++) {
    if (k > 0 && turns[k].dir !== turns[k - 1].dir) { runStart = k; inLoop = false; }
    if (k - runStart < 2 || inLoop) continue;
    const t = turns[k];
    const h = legH(t.idx);
    // the own trail (as it is at the turn) laid before the turn two turns earlier
    const old = trailSegments(pts, t.t, t, path.trailLength).filter((s) => s.t <= turns[k - 2].t);
    const fHit = rayHit(t.x, t.z, h, old);
    if (!(fHit < wallDist(G, t.x, t.z, h))) continue;
    const hx = t.x + DIR[h][0] * fHit, hz = t.z + DIR[h][1] * fHit;
    const cx = [turns[k - 2].x, turns[k - 1].x, t.x, hx], cz = [turns[k - 2].z, turns[k - 1].z, t.z, hz];
    const cells = Math.round(((Math.max(...cx) - Math.min(...cx)) * (Math.max(...cz) - Math.min(...cz))) / (kCell * kCell));
    let j = k;
    while (j + 1 < turns.length && turns[j + 1].dir === t.dir) j++;
    loops.push({ t: t.t, x: t.x, z: t.z, dir: t.dir, cells, tight: cells <= kTightCells, turnsInRun: j - runStart + 1, why: [turns[k - 2].why, turns[k - 1].why, t.why] });
    inLoop = true;
  }
  return loops;
}

// The pockets: an obstacle grid that follows the time of the ride.
function findPockets(path, riders, G) {
  if (!G) return null;
  const N = G.nx * G.nz;
  const owner = new Int16Array(N).fill(0); // 0 free or wall, -1 own trail, id + 1 rider trail
  const stampLine = (a, b, who) => {
    const dx = b.x - a.x, dz = b.z - a.z;
    const n = Math.ceil((Math.abs(dx) + Math.abs(dz)) / 32) + 1;
    for (let j = 0; j <= n; j++) {
      const c = cellAt(G, a.x + (dx * j) / n, a.z + (dz * j) / n);
      if (c >= 0 && owner[c] === 0) owner[c] = who;
    }
  };
  const ds = path.ds;
  const seen = new Int32Array(N);
  const grown = new Int32Array(N);
  let stamp = 0;
  const blocked = (c) => !G.free[c] || owner[c] !== 0;
  const flood = (start, useGrown, exempt) => {
    stamp++;
    const q = [start];
    seen[start] = stamp;
    const border = new Map();
    for (let i = 0; i < q.length && q.length < kFloodCap; i++) {
      const c = q[i];
      const ci = c % G.nx, ck = (c - ci) / G.nx;
      for (const [dx, dz] of DIR) {
        const ni = ci + dx, nk = ck + dz;
        if (ni < 0 || nk < 0 || ni >= G.nx || nk >= G.nz) continue;
        const n = nk * G.nx + ni;
        if (seen[n] === stamp) continue;
        if (blocked(n)) { border.set(n, owner[n]); continue; }
        if (useGrown && grown[n] === stampG && !exempt.has(n)) continue;
        seen[n] = stamp;
        q.push(n);
      }
    }
    let ownB = 0, allB = 0;
    for (const v of border.values()) { allB++; if (v === -1) ownB++; }
    return { size: q.length, ownPart: allB ? ownB / allB : 0 };
  };
  let stampG = 0;
  const grow = () => {
    stampG++;
    for (let c = 0; c < N; c++) {
      if (!blocked(c)) continue;
      const ci = c % G.nx, ck = (c - ci) / G.nx;
      for (let dk = -1; dk <= 1; dk++) for (let di = -1; di <= 1; di++) {
        const ni = ci + di, nk = ck + dk;
        if (ni < 0 || nk < 0 || ni >= G.nx || nk >= G.nz) continue;
        grown[nk * G.nx + ni] = stampG;
      }
    }
  };
  const samples = [];
  let nextT = -1;
  for (const d of ds) {
    if (d.t < nextT) continue;
    nextT = d.t + kPocketStep;
    // the trails at the time of the decision
    owner.fill(0);
    for (const sg of trailSegments(path.pts, d.t, d, path.trailLength)) stampLine({ x: sg.x0, z: sg.z0 }, { x: sg.x1, z: sg.z1 }, -1);
    for (const r of riders) {
      if (r.gone != null && r.gone <= d.t) continue;
      const laid = r.pts.filter((p) => p.t <= d.t);
      if (!laid.length) continue;
      for (const sg of trailSegments(laid.slice(0, -1), d.t, laid[laid.length - 1], r.L)) stampLine({ x: sg.x0, z: sg.z0 }, { x: sg.x1, z: sg.z1 }, r.id + 1);
    }
    const h = d.best === 1 ? (d.h + 1) & 3 : d.best === 2 ? (d.h + 3) & 3 : d.h;
    const c0 = cellAt(G, d.x, d.z);
    if (c0 < 0) continue;
    // the next cell of the move: the first free cell ahead within 3 cells (a trail line blocks a whole cell)
    let start = -1;
    for (let f = 64; f <= 3 * kCell && start < 0; f += 32) {
      const c = cellAt(G, d.x + DIR[h][0] * f, d.z + DIR[h][1] * f);
      if (c < 0) break;
      if (c !== c0 && !blocked(c)) start = c;
    }
    if (start < 0) continue;
    const A = flood(start, false, null);
    const closed = A.size < kPocketCells;
    let mouth = false, part = A.ownPart, bsize;
    if (!closed) {
      grow();
      const exempt = new Set();
      for (const c of [start, c0]) for (let dk = -1; dk <= 1; dk++) for (let di = -1; di <= 1; di++) exempt.add(c + dk * G.nx + di);
      const B = flood(start, true, exempt);
      bsize = B.size;
      if (B.size >= kMouthMin && B.size < kPocketCells && 2 * B.size < A.size) { mouth = true; part = B.ownPart; }
    }
    samples.push({ t: d.t, size: A.size, bsize, closed, mouth, pocket: closed || mouth, own: (closed || mouth) && part >= 0.5 });
  }
  return samples;
}

function analyzeRide(ride, result) {
  const G = ride.grid ? makeGrid(ride.grid) : null;
  const path = botPath(ride.ev);
  const riders = riderPaths(path.ds);
  const loops = findLoops(path, G);
  const samples = findPockets(path, riders, G);
  const t0 = path.ds[0].t, t1 = path.pts[path.pts.length - 1].t;
  const crashed = result ? result.crashed : !!path.crash;
  // The trace can have a crash line after the end of the ride (the reset): only a crashed ride has a crash.
  const crashT = crashed && path.crash ? path.crash.t : null;
  const out = {
    time: result ? result.time : t1 - t0, crashed, win: result ? result.win : null, loops: loops.length, tightLoops: loops.filter((l) => l.tight).length,
    turns: path.turns.length, loopList: loops,
  };
  if (samples) {
    // A pocket span: pocket samples with gaps of at most kPocketGap. It is an own pocket if one of its samples is.
    const spans = (key) => {
      let n = 0, nOwn = 0, time = 0, last = -1e9, spanOwn = false;
      for (const s of samples) {
        if (!s[key]) continue;
        if (s.t - last > kPocketGap) { n++; spanOwn = false; }
        if (s.own && !spanOwn) { nOwn++; spanOwn = true; }
        last = s.t;
        time += kPocketStep;
      }
      return [n, nOwn, time];
    };
    const [pockets, ownPockets, inPocket] = spans("pocket");
    const [closedPockets, ownClosedPockets, inClosed] = spans("closed");
    out.closedPockets = closedPockets;
    out.ownClosedPockets = ownClosedPockets;
    out.closedTime = inClosed;
    out.crashInClosed = crashT != null && samples.some((s) => s.closed && s.t >= crashT - kAfterPocket && s.t <= crashT);
    out.pockets = pockets;
    out.ownPockets = ownPockets;
    out.pocketTime = inPocket;
    out.crashInPocket = crashT != null && samples.some((s) => s.pocket && s.t >= crashT - kAfterPocket && s.t <= crashT);
    out.crashInOwnPocket = crashT != null && samples.some((s) => s.own && s.t >= crashT - kAfterPocket && s.t <= crashT);
  }
  out.crashAfterLoop = crashT != null && loops.some((l) => l.t <= crashT && crashT - l.t <= kAfterLoop);
  out.crashWhat = crashT != null ? path.crash.what : null;
  out.path = path;
  out.riders = riders;
  out.G = G;
  out.samples = samples;
  return out;
}

function meanCI(a) {
  const n = a.length;
  if (!n) return [NaN, NaN];
  const m = a.reduce((x, y) => x + y, 0) / n;
  const sd = n > 1 ? Math.sqrt(a.reduce((x, y) => x + (y - m) ** 2, 0) / (n - 1)) : 0;
  return [m, (1.96 * sd) / Math.sqrt(n)];
}

function summary(label, rr) {
  const f = (a, d = 2) => { const [m, h] = meanCI(a); return `${m.toFixed(d)} ± ${h.toFixed(d)}`; };
  const min = rr.reduce((s, r) => s + r.time, 0) / 60;
  const sum = (k) => rr.reduce((s, r) => s + (r[k] || 0), 0);
  const cnt = (k) => rr.filter((r) => r[k]).length;
  const hasP = rr.some((r) => r.pockets != null);
  const o = {
    label, rides: rr.length, minutes: +min.toFixed(1), loops: sum("loops"), tightLoops: sum("tightLoops"), loopsPerRide: f(rr.map((r) => r.loops)),
    loopsPerMin: +(sum("loops") / min).toFixed(3), crashes: cnt("crashed"), crashesAfterLoop: cnt("crashAfterLoop"), wins: rr.filter((r) => r.win).length,
    meanTime: f(rr.map((r) => r.time), 1), turnsPerMin: +(sum("turns") / min).toFixed(1),
  };
  if (hasP) Object.assign(o, { closedPockets: sum("closedPockets"), ownClosedPockets: sum("ownClosedPockets"), closedPerRide: f(rr.map((r) => r.closedPockets || 0)), closedSecPerMin: +(sum("closedTime") / min).toFixed(2), crashesInClosed: cnt("crashInClosed"), pockets: sum("pockets"), ownPockets: sum("ownPockets"), ownPocketsPerRide: f(rr.map((r) => r.ownPockets || 0)), pocketsPerRide: f(rr.map((r) => r.pockets || 0)), pocketSecPerMin: +(sum("pocketTime") / min).toFixed(2), crashesInPocket: cnt("crashInPocket"), crashesInOwnPocket: cnt("crashInOwnPocket") });
  return o;
}

function svg(r, file) {
  const G = r.G;
  const pts = [...r.path.pts, ...r.riders.flatMap((p) => p.pts)];
  let x0 = Math.min(...pts.map((p) => p.x)), x1 = Math.max(...pts.map((p) => p.x)), z0 = Math.min(...pts.map((p) => p.z)), z1 = Math.max(...pts.map((p) => p.z));
  if (G) { x0 = G.ox; z0 = G.oz; x1 = G.ox + G.nx * G.cell; z1 = G.oz + G.nz * G.cell; }
  const S = 900 / Math.max(x1 - x0, z1 - z0);
  const X = (x) => ((x - x0) * S).toFixed(1), Z = (z) => ((z1 - z) * S).toFixed(1);
  const W = ((x1 - x0) * S).toFixed(0), H = ((z1 - z0) * S).toFixed(0);
  let s = `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${+H + 40}" viewBox="0 0 ${W} ${+H + 40}" style="background:#111">`;
  if (G) {
    s += `<rect x="0" y="0" width="${W}" height="${H}" fill="#333"/>`;
    for (const [k, i0, i1] of G.runs) s += `<rect x="${X(G.ox + i0 * G.cell)}" y="${Z(G.oz + (k + 1) * G.cell)}" width="${((i1 - i0 + 1) * G.cell * S).toFixed(1)}" height="${(G.cell * S + 0.3).toFixed(1)}" fill="#000"/>`;
  }
  const colors = ["#f44", "#fd3", "#f90", "#c6f", "#6f6"];
  r.riders.forEach((p, i) => { s += `<polyline fill="none" stroke="${colors[i % colors.length]}" stroke-width="2" points="${p.pts.map((q) => `${X(q.x)},${Z(q.z)}`).join(" ")}"/>`; });
  s += `<polyline fill="none" stroke="#3cf" stroke-width="2.5" points="${r.path.pts.map((q) => `${X(q.x)},${Z(q.z)}`).join(" ")}"/>`;
  const p0 = r.path.pts[0];
  s += `<circle cx="${X(p0.x)}" cy="${Z(p0.z)}" r="5" fill="#3cf"/>`;
  for (const l of r.loopList) s += `<circle cx="${X(l.x)}" cy="${Z(l.z)}" r="9" fill="none" stroke="#fff" stroke-width="2"/>`;
  if (r.crashed && r.path.crash) { const c = r.path.crash; s += `<text x="${X(c.hx)}" y="${Z(c.hz)}" fill="#fff" font-size="22" text-anchor="middle" dominant-baseline="middle">✕</text>`; }
  s += `<text x="8" y="${+H + 26}" fill="#ddd" font-family="sans-serif" font-size="15">bot (blue), riders; white circles: loops (${r.loops}); ${r.crashed ? `crash (${r.crashWhat})` : "no crash"} after ${r.time.toFixed(0)} s; own pockets entered: ${r.ownPockets ?? "-"}</text>`;
  s += "</svg>\n";
  writeFileSync(file, s);
}

function selftest() {
  const mk = (moves) => {
    // moves: [dir, length]...; heading starts at 0 (+x); dir -1 turns left (heading + 1), 1 right (heading + 3)
    let x = 0, z = 0, h = 0, t = 0;
    const ev = [];
    const d = () => ev.push({ k: "d", t, x, z, h, best: 0, r: [] });
    d();
    for (const [dir, len] of moves) {
      if (dir) { ev.push({ k: "turn", t, x, z, dir, why: "test" }); h = (h + (dir < 0 ? 1 : 3)) & 3; }
      const n = Math.ceil(len / 100);
      for (let i = 0; i < n; i++) { x += (DIR[h][0] * len) / n; z += (DIR[h][1] * len) / n; t += 0.05; d(); }
    }
    return { ev, grid: null };
  };
  const spiral = analyzeRide(mk([[0, 4000], [-1, 3000], [-1, 3000], [-1, 2500], [-1, 2000], [-1, 1000]]), null);
  const zigzag = analyzeRide(mk([[0, 2000], [-1, 1000], [1, 1000], [-1, 1000], [1, 1000], [-1, 1000], [1, 1000]]), null);
  const lap = analyzeRide(mk([[0, 3000], [1, 3000], [1, 1000]]), null);
  const ok = spiral.loops === 1 && zigzag.loops === 0 && lap.loops === 0;
  console.log(`selftest: spiral ${spiral.loops} loop (want 1), zigzag ${zigzag.loops} (want 0), two turns ${lap.loops} (want 0): ${ok ? "ok" : "FAIL"}`);
  process.exit(ok ? 0 : 1);
}

const argv = process.argv.slice(2);
if (argv.includes("--selftest")) selftest();
const verbose = argv.includes("-v");
const asJson = argv.includes("--json");
let svgFile = null, svgRide = 0;
const files = [];
for (let i = 0; i < argv.length; i++) {
  if (argv[i] === "--svg") svgFile = argv[++i];
  else if (argv[i] === "--ride") svgRide = +argv[++i];
  else if (!argv[i].startsWith("-")) files.push(argv[i]);
}
if (!files.length) { console.error("usage: lc-bot-loops.mjs [-v] [--json] [--svg out.svg --ride N] <trace>... | --selftest"); process.exit(2); }
const all = [];
for (const f of files) {
  const rides = parseTrace(f);
  const res = driverResults(f);
  if (res && res.length !== rides.length) console.error(`${f}: ${rides.length} rides in the trace, ${res.length} in the transcript: the transcript results are not used`);
  rides.forEach((ride, i) => {
    const r = analyzeRide(ride, res && res.length === rides.length ? res[i] : null);
    r.file = f;
    r.index = all.length;
    all.push(r);
    if (verbose) {
      console.log(`#${r.index} ${f.replace(/.*\//, "")} ride ${i + 1}: ${r.time.toFixed(0)} s, ${r.crashed ? "crash " + (r.crashWhat || "") : "no crash"}${r.win ? ", win" : ""}; turns ${r.turns}, loops ${r.loops} (tight ${r.tightLoops})${r.pockets != null ? `, pockets ${r.pockets} (own ${r.ownPockets}), ${r.pocketTime.toFixed(1)} s in pockets` : ""}${r.crashAfterLoop ? ", crash after a loop" : ""}${r.crashInOwnPocket ? ", crash in an own pocket" : ""}`);
      for (const l of r.loopList) console.log(`    loop t ${l.t.toFixed(1)} ${l.dir < 0 ? "left" : "right"} ${l.cells} cells, run of ${l.turnsInRun} turns; why: ${l.why.join(" / ")}`);
    }
  });
}
if (svgFile) svg(all[svgRide], svgFile);
const s = summary("all", all);
if (asJson) console.log(JSON.stringify(s));
else for (const [k, v] of Object.entries(s)) console.log(`${k}: ${v}`);
