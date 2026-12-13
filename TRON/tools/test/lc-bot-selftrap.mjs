#!/usr/bin/env node
// lc-bot-selftrap.mjs: the crashes of the test bot on light cycles (fight mode), from LT_LC_TRACE files.
//
//   node TRON/tools/test/lc-bot-selftrap.mjs [--svg <dir>] [--list] [--json <file>] [--tag <text>] <trace>...
//
// For each crash of the local cycle it rebuilds the trails from the decisions (32-unit cells), and floods the free space
// from the cycle:
//   - "now": the trails as the bot knew them at each decision;
//   - "hindsight": the rider trails as they were at the crash, the own trail up to the decision. A large region means
//     that a free way out existed at that decision.
// At the crash it floods again without the own trail and without the rider trails, to say who closed the pocket:
//   own (self box), rider, both, world, open (no pocket: a sudden crash).
// The decisive decision ("decisive" in the output, field dv) is the last decision with a drivable way out: a path on the
// real trails with the 0.25 s turn gap to a region of 60 s of ride. It tells if each move keeps that way out, and if a
// plan of the look-ahead shape (first move, at most one more turn, 1.6 s) lives on the real trails.
// --list prints the decisions of the last 10 s; --svg draws each crash; --json writes the results.
// Limits: a trail closes the cells within one cell of it, so a lane under about 96 units is closed for the floods.
// The trails come from the samples each 0.05 s, so at 5000 u/s a sample is 250 units.
import fs from "fs";
import path from "path";

const args = process.argv.slice(2);
let svgDir = null, list = false, jsonOut = null, tag = "";
const files = [];
for (let i = 0; i < args.length; ++i) {
  if (args[i] === "--svg") svgDir = args[++i];
  else if (args[i] === "--list") list = true;
  else if (args[i] === "--json") jsonOut = args[++i];
  else if (args[i] === "--tag") tag = args[++i];
  else files.push(args[i]);
}
if (!files.length) { console.error("usage: lc-bot-selftrap.mjs [--svg dir] [--list] [--json file] <trace>..."); process.exit(1); }

const SUB = 32;              // raster cell
const OPEN_CELLS = 40000;    // flood cap: a region this big is open
const WINDOW = 10;           // seconds before the crash
const HX = [1, 0, -1, 0], HZ = [0, 1, 0, -1];
const MOVES = ["on", "left", "right"];

function parse(file) {
  const rides = [];
  let ride = null;
  for (const l of fs.readFileSync(file, "latin1").split("\n")) {
    if (!l) continue;
    let o;
    try { o = JSON.parse(l); } catch { continue; }
    if (o.k === "grid") { ride = { grid: o, d: [], turns: [], crashes: [], pu: [] }; rides.push(ride); continue; }
    if (!ride) continue;
    if (o.k === "d") ride.d.push(o);
    else if (o.k === "turn") ride.turns.push(o);
    else if (o.k === "crash") ride.crashes.push(o);
    else if (o.k === "pu") ride.pu.push(o);
  }
  return rides.filter(r => r.d.length > 0);
}

// The raster of one ride: world cells, and for each trail cell the trail length when it was laid.
class Raster {
  constructor(grid) {
    this.ox = grid.ox; this.oz = grid.oz;
    this.f = grid.cell / SUB;
    this.nx = grid.nx * this.f; this.nz = grid.nz * this.f;
    this.world = new Uint8Array(this.nx * this.nz).fill(1);
    for (const [k, i0, i1] of grid.runs)
      for (let i = i0; i <= i1; ++i)
        for (let dk = 0; dk < this.f; ++dk)
          for (let di = 0; di < this.f; ++di) this.world[(k * this.f + dk) * this.nx + i * this.f + di] = 0;
    this.owner = new Int16Array(this.nx * this.nz).fill(-2);   // -1 own, rider id, -2 none
    this.len = new Float32Array(this.nx * this.nz);            // trail length of the owner when the cell was laid
    this.time = new Float32Array(this.nx * this.nz);
    this.seen = new Int32Array(this.nx * this.nz);
    this.stamp = 0;
  }
  cell(x, z) {
    const i = Math.floor((x - this.ox) / SUB), k = Math.floor((z - this.oz) / SUB);
    if (i < 0 || k < 0 || i >= this.nx || k >= this.nz) return -1;
    return k * this.nx + i;
  }
  mark(x, z, id, len, t) {
    const c = this.cell(x, z);
    if (c < 0) return;
    this.owner[c] = id; this.len[c] = len; this.time[c] = t;
  }
  // An axis-aligned path from a to b: along heading h first.
  line(ax, az, bx, bz, h, id, len0, t) {
    const pts = (h & 1) === 0 ? [[bx, az]] : [[ax, bz]];
    pts.push([bx, bz]);
    let x = ax, z = az, len = len0;
    for (const [px, pz] of pts) {
      const d = Math.abs(px - x) + Math.abs(pz - z);
      const n = Math.max(1, Math.ceil(d / (SUB / 2)));
      for (let s = 1; s <= n; ++s) this.mark(x + (px - x) * s / n, z + (pz - z) * s / n, id, len + d * s / n, t);
      len += d; x = px; z = pz;
    }
    return len;
  }
}

// Builds the trails of a ride up to time t1. Each trail keeps its length at each point, so that the part over the
// trail max can drop out.
function buildTrails(ride, t1) {
  const R = new Raster(ride.grid);
  const lenNow = new Map(), last = new Map(), maxLen = new Map(), lastSeen = new Map(), path = new Map();
  for (const d of ride.d) {
    if (d.t > t1) break;
    const items = [[-1, d.x, d.z, d.h, d.tm]];
    for (const r of d.r || []) items.push([r[0], r[1], r[2], r[3], r[5]]);
    for (const [id, x, z, h, tm] of items) {
      const p = last.get(id);
      let len = lenNow.get(id) || 0;
      if (p && Math.abs(p[0] - x) + Math.abs(p[1] - z) < 3000) len = R.line(p[0], p[1], x, z, p[2], id, len, d.t);
      else R.mark(x, z, id, len, d.t);
      lenNow.set(id, len); last.set(id, [x, z, h]); maxLen.set(id, tm > 0 ? tm : 1e9); lastSeen.set(id, d.t);
      if (!path.has(id)) path.set(id, []);
      path.get(id).push([x, z, d.t]);
    }
  }
  return { R, lenNow, maxLen, lastSeen, path };
}

// Flood from (x, z). blocked(c) says if a trail cell blocks at this test. Returns the cell count (capped) and the
// cells that stopped it, by owner.
function flood(R, x, z, blocked, cap = OPEN_CELLS) {
  const start = R.cell(x, z);
  const si = start % R.nx, sk = (start - si) / R.nx;
  if (start < 0) return { n: 0, edge: {} };
  ++R.stamp;
  const q = [start];
  R.seen[start] = R.stamp;
  const edge = { own: 0, rider: 0, world: 0 };
  for (let i = 0; i < q.length && q.length < cap; ++i) {
    const c = q[i], ci = c % R.nx, ck = (c - ci) / R.nx;
    for (let h = 0; h < 4; ++h) {
      const ni = ci + HX[h], nk = ck + HZ[h];
      if (ni < 0 || nk < 0 || ni >= R.nx || nk >= R.nz) { edge.world++; continue; }
      const n = nk * R.nx + ni;
      if (R.seen[n] === R.stamp) continue;
      if (R.world[n]) { R.seen[n] = R.stamp; edge.world++; continue; }
      const b = blocked(n, Math.abs(ni - si) <= 2 && Math.abs(nk - sk) <= 2);
      if (b) { R.seen[n] = R.stamp; edge[b]++; continue; }
      R.seen[n] = R.stamp;
      q.push(n);
    }
  }
  return { n: Math.min(q.length, cap), edge };
}

// Ride seconds of a region: a lane of 128 units at speed v.
const rideSec = (cells, v) => cells * SUB * SUB / 128 / Math.max(v, 500);

function analyse(file, ride, crash, idx) {
  const d = ride.d;
  let k = d.length - 1;
  while (k >= 0 && d[k].t > crash.t) --k;
  if (k < 0) return null;
  const last = d[k];
  const gap = crash.t - last.t;
  const res = { file: path.basename(file), tag, ride: idx, t: crash.t, what: crash.what, rider: crash.rider, gap: +gap.toFixed(2), hx: crash.hx, hz: crash.hz };
  const anyAllCrash = d.slice(Math.max(0, k - 20), k + 1).some(o => /each plan crashes/.test(o.why));
  // The sandbox rides end after their time: the bot stops to decide and the cycle rides on into a wall.
  if (gap > 0.5 || (gap > 0.12 && !anyAllCrash)) { res.kind = "after the decisions"; return res; }
  const { R, lenNow, maxLen, lastSeen, path: paths } = buildTrails(ride, crash.t);
  const tEnd = last.t;
  const alive = id => (lastSeen.get(id) || -1) >= tEnd - 0.2;
  // The own trail at time t starts where its length was len(t) - trail max.
  const own = paths.get(-1) || [];
  const ownLen = [];
  { let L = 0; for (let i = 0; i < own.length; ++i) { if (i) L += Math.abs(own[i][0] - own[i - 1][0]) + Math.abs(own[i][1] - own[i - 1][1]); ownLen.push([own[i][2], L]); } }
  const tmOwn = maxLen.get(-1) || 1e9;
  const ownLow = t => {
    let L = 0, j = 0;
    while (j < ownLen.length && ownLen[j][0] <= t) L = ownLen[j++][1];
    const want = L - tmOwn;
    if (want <= 0) return -1e9;
    let i = 0;
    while (i < ownLen.length && ownLen[i][1] < want) ++i;
    return i < ownLen.length ? ownLen[i][0] : 1e9;
  };
  // Each cell gets the times of the trails within one cell (32 units): a lane narrower than about 96 units is closed.
  const N = R.nx * R.nz, INF = 1e9;
  const ownMin = new Float32Array(N).fill(INF), ownMax = new Float32Array(N).fill(-INF);
  const ridMin = new Float32Array(N).fill(INF), deadMin = new Float32Array(N).fill(INF), deadUntil = new Float32Array(N).fill(-INF);
  const fromLen = id => (lenNow.get(id) || 0) - (maxLen.get(id) || 1e9);
  for (let c = 0; c < N; ++c) {
    const id = R.owner[c];
    if (id === -2) continue;
    const ci = c % R.nx, ck = (c - ci) / R.nx, t = R.time[c];
    const riderOk = id !== -1 && R.len[c] >= fromLen(id);
    const dead = id !== -1 && !alive(id);
    for (let dk = -1; dk <= 1; ++dk) for (let di = -1; di <= 1; ++di) {
      const i = ci + di, kk = ck + dk;
      if (i < 0 || kk < 0 || i >= R.nx || kk >= R.nz) continue;
      const n = kk * R.nx + i;
      if (id === -1) { if (t < ownMin[n]) ownMin[n] = t; if (t > ownMax[n]) ownMax[n] = t; }
      else if (!riderOk) continue;
      else if (dead) { if (t < deadMin[n]) deadMin[n] = t; deadUntil[n] = Math.max(deadUntil[n], lastSeen.get(id)); }
      else if (t < ridMin[n]) ridMin[n] = t;
    }
  }
  // blk(t, mode, opt) gives the block test of a flood at decision time t. mode "now": the trails as the bot knew them;
  // "hind": the rider trails of the crash. opt: noOwn, noRider, ownUntil, riderUntil (drop the trails laid after).
  const blk = (t, mode, opt = {}) => {
    const low = ownLow(t);
    const ownT = Math.min(t, opt.ownUntil ?? INF), ridT = Math.min(mode === "now" ? t : tEnd, opt.riderUntil ?? INF);
    return (c, near) => {
      if (near) {
        // Near the start only the trail cells themselves block, not the cells beside them.
        const id = R.owner[c];
        if (id === -2) return null;
        if (id === -1) return !opt.noOwn && R.time[c] <= ownT && R.time[c] >= low && R.time[c] <= t - (opt.fresh ?? 0.06) ? "own" : null;
        if (opt.noRider || R.time[c] > ridT || R.len[c] < fromLen(id)) return null;
        if (!alive(id)) return mode === "now" && t < lastSeen.get(id) ? "rider" : null;
        return "rider";
      }
      if (!opt.noOwn && ownMin[c] <= ownT && ownMax[c] >= low) return "own";
      if (!opt.noRider && ridMin[c] <= ridT) return "rider";
      if (!opt.noRider && mode === "now" && deadMin[c] <= t && t < deadUntil[c]) return "rider";
      return null;
    };
  };
  const fl = (o, b) => flood(R, o.x, o.z, b);
  const v = last.v;
  const big = n => n >= OPEN_CELLS * 0.5 || rideSec(n, v) >= 12;
  const all = fl(last, blk(tEnd, "now"));
  const noOwn = fl(last, blk(tEnd, "now", { noOwn: true }));
  const noRider = fl(last, blk(tEnd, "now", { noRider: true }));
  let closer;
  if (big(all.n)) closer = "open";
  else if (big(noOwn.n) && !big(noRider.n)) closer = "own";
  else if (big(noRider.n) && !big(noOwn.n)) closer = "rider";
  else if (big(noRider.n) && big(noOwn.n)) closer = "both";
  else closer = "world";
  res.pocket = { cells: all.n, sec: +rideSec(all.n, v).toFixed(1), noOwn: noOwn.n, noRider: noRider.n, edge: all.edge, closer };
  // The decisions: the last WINDOW seconds in the list; the search for the escapes goes back to 60 s (each 5th decision
  // out of the window). Two levels: "room" (12 s of ride) and "open" (60 s of ride, or the flood cap).
  const room = n => n >= OPEN_CELLS * 0.5 || rideSec(n, v) >= 12;
  const open = n => n >= OPEN_CELLS * 0.95 || rideSec(n, v) >= 60;
  const rows = [];
  let lastRoom = null, lastOpen = null;
  for (let j = k; j >= 0 && d[j].t >= tEnd - 60; --j) {
    const o = d[j];
    const inWindow = o.t >= tEnd - WINDOW;
    if (!inWindow && lastOpen) break;
    if (!inWindow && (k - j) % 5) continue;
    const hind = fl(o, blk(o.t, "hind"));
    const now = inWindow ? fl(o, blk(o.t, "now")) : { n: -1 };
    let near = 1e9, nearV = 0, nearId = -1;
    for (const r of o.r || []) {
      const dd = Math.hypot(r[1] - o.x, r[2] - o.z);
      if (dd < near) { near = dd; nearV = r[4]; nearId = r[0]; }
    }
    const s = o.s || null;
    const row = {
      t: +(o.t - crash.t).toFixed(2), x: o.x, z: o.z, h: o.h, v: o.v, why: o.why, best: o.best, ok: o.ok, inWindow,
      mv: o.mv.map(m => ({ valid: m[0], strict: m[1], front: m[2], margin: m[3], mine: m[4], theirs: m[5], space: m[6], trap: m[7] })),
      sc: s ? s.sc : null, de: s ? s.de : null, pl: s ? s.pl : null, pk: s ? s.pk : null, run: s ? s.run : null,
      kill: s && s.kv ? s.kv[0] : -1, hug: s ? s.hg : 0,
      nowCells: now.n, nowSec: now.n >= 0 ? +rideSec(now.n, o.v).toFixed(1) : null, hindCells: hind.n, hindSec: +rideSec(hind.n, o.v).toFixed(1),
      near: Math.round(near), nearV: Math.round(nearV), nearId,
    };
    rows.push(row);
    if (lastRoom === null && room(hind.n)) lastRoom = row;
    if (lastOpen === null && open(hind.n)) lastOpen = row;
  }
  rows.reverse();
  // The decisive decision for a level: the last one where a move keeps that level (hindsight), from a point 0.25 s
  // along the move.
  const probe = (o, m, test) => {
    const tE = o.t + crash.t, b = blk(tE, "hind");
    const h = m === 0 ? o.h : (m === 1 ? (o.h + 1) & 3 : (o.h + 3) & 3);
    const dist = Math.max(160, o.v * 0.25);
    if (o.mv[m].front < dist + 24) return false;
    for (let s2 = SUB; s2 <= dist; s2 += SUB) {
      const c = R.cell(o.x + HX[h] * s2, o.z + HZ[h] * s2);
      if (c < 0 || R.world[c]) return false;
      const id = R.owner[c];
      if (id >= 0 && R.time[c] <= tEnd && alive(id)) return false;
    }
    return test(fl({ x: o.x + HX[h] * dist, z: o.z + HZ[h] * dist }, b).n);
  };
  const level = (last, test) => {
    const out = { last: last ? last.t : null };
    const iNo = last ? rows.indexOf(last) + 1 : 0;
    if (iNo >= rows.length) return out;
    const tEsc = last ? last.t + crash.t : -1e9, nr = rows[iNo], tNo = nr.t + crash.t;
    const noNewRider = fl(nr, blk(tNo, "hind", { riderUntil: tEsc }));
    const noNewOwn = fl(nr, blk(tNo, "hind", { ownUntil: tEsc }));
    const noOwnAll = fl(nr, blk(tNo, "hind", { noOwn: true }));
    const noRiderAll = fl(nr, blk(tNo, "hind", { noRider: true }));
    const hp = fl(nr, blk(tNo, "hind"));
    const nowNo = fl(nr, blk(tNo, "now"));
    let sealer = "entered";
    if (!last) sealer = "before 60 s";
    else if (test(noNewRider.n) && test(noNewOwn.n)) sealer = "either";
    else if (test(noNewRider.n)) sealer = test(nowNo.n) ? "rider later" : "rider";
    else if (test(noNewOwn.n)) sealer = "own";
    let walls = "world";
    if (test(noOwnAll.n) && test(noRiderAll.n)) walls = "both";
    else if (test(noOwnAll.n)) walls = "own";
    else if (test(noRiderAll.n)) walls = "rider";
    const e = hp.edge, tot = Math.max(1, e.own + e.rider + e.world);
    Object.assign(out, { t: nr.t, sec: nr.hindSec, nowSec: +rideSec(nowNo.n, nr.v).toFixed(1), sealer, walls, edge: { own: +(e.own / tot).toFixed(2), rider: +(e.rider / tot).toFixed(2), world: +(e.world / tot).toFixed(2) } });
    for (const o of rows.slice().reverse()) {
      if (last && o.t > last.t) continue;
      const em = [0, 1, 2].map(m => probe(o, m, test));
      if (em.some(x => x)) {
        out.decisive = { t: o.t, why: o.why, best: o.best, plan: o.pl, sc: o.sc, de: o.de, pk: o.pk, run: o.run, kill: o.kill, hug: o.hug,
          keeps: em.map(x => x ? 1 : 0).join(""), traps: o.mv.map(m => m.trap), valid: o.mv.map(m => m.valid), fronts: o.mv.map(m => m.front), space: o.mv.map(m => m.space), near: o.near, nearV: o.nearV, v: o.v };
        break;
      }
    }
    return out;
  };
  // Drivable space: the cells that the cycle reaches with 32-unit steps from its cell, the turns at least 0.25 s apart
  // (the autopilot turn gap; it can turn sooner when its front is blocked, so this is a lower bound), on the trails of the
  // crash (hindsight). opt: h (start heading), g (steps since the last turn), riderUntil (drop the rider trails laid after).
  const drive = (o, opt = {}) => {
    // The start state is pushed as it is: the own trail up to the decision blocks, also just behind the cycle.
    const tE = opt.t ?? o.t, b = blk(tE, "hind", opt.riderUntil !== undefined ? { riderUntil: opt.riderUntil, fresh: 0 } : { fresh: 0 });
    const G = Math.max(1, Math.ceil((opt.v ?? o.v) * 0.25 / SUB)), B = Math.ceil(9000 / SUB);
    const hs = opt.h ?? o.h, ahead = opt.ahead || 0;
    const c0 = R.cell(o.x, o.z);
    if (c0 < 0) return { sec: 0, escape: false };
    const i0 = c0 % R.nx, k0 = (c0 - i0) / R.nx, W = 2 * B + 1;
    const memo = new Int8Array(W * W);
    const free = (i, kk) => {
      if (Math.abs(i - i0) > B || Math.abs(kk - k0) > B || i < 0 || kk < 0 || i >= R.nx || kk >= R.nz) return false;
      const m = (kk - k0 + B) * W + (i - i0 + B);
      if (memo[m]) return memo[m] > 0;
      const c = kk * R.nx + i;
      const ok = !R.world[c] && !b(c, true);
      memo[m] = ok ? 1 : -1;
      return ok;
    };
    const S = G + 1, seen = new Uint8Array(W * W * 4 * S), cellSeen = new Uint8Array(W * W);
    const q = [], from = opt.path ? [] : null;
    let cur = -1;
    const push = (i, kk, h, g) => { const key = (((kk - k0 + B) * W + (i - i0 + B)) * 4 + h) * S + g; if (seen[key]) return; seen[key] = 1; q.push(i, kk, h, g); if (from) from.push(cur); };
    // A straight move rides on to the next decision before it can turn.
    // The cells of that run-up and the start cell get the own trail: a route must not cross them.
    let si = i0, sk = k0;
    const runUp = [[i0, k0]];
    for (let x = 0; x < ahead; ++x) { if (!free(si + HX[hs], sk + HZ[hs])) return { sec: 0, escape: false }; si += HX[hs]; sk += HZ[hs]; runUp.push([si, sk]); }
    for (const [ri, rk] of runUp) memo[(rk - k0 + B) * W + (ri - i0 + B)] = -1;
    push(si, sk, hs, opt.g ?? G);
    let cells = 0;
    const cap = Math.ceil(60 * o.v * 128 / (SUB * SUB));
    let far = 0, farP = 0;
    for (let p = 0; p < q.length && cells < cap; p += 4) {
      const i = q[p], kk = q[p + 1], h = q[p + 2], g = q[p + 3];
      cur = p;
      const m = (kk - k0 + B) * W + (i - i0 + B);
      if (!cellSeen[m]) { cellSeen[m] = 1; ++cells; }
      const dist = Math.abs(i - i0) + Math.abs(kk - k0);
      if (dist > far) { far = dist; farP = p; }
      for (const nh of [h, (h + 1) & 3, (h + 3) & 3]) {
        if (nh !== h && g < G) continue;
        const ni = i + HX[nh], nk = kk + HZ[nh];
        if (!free(ni, nk)) continue;
        push(ni, nk, nh, nh !== h ? 1 : Math.min(G, g + 1));
      }
    }
    const out = { sec: +(cells * SUB * SUB / 128 / o.v).toFixed(1), escape: cells >= cap };
    if (from) {
      // The route to the farthest cell that the drivable flood reached, as corner points.
      const pts = [];
      for (let p = farP; p >= 0; p = from[p / 4]) pts.push([R.ox + (q[p] + 0.5) * SUB, R.oz + (q[p + 1] + 0.5) * SUB, q[p + 2]]);
      pts.reverse();
      out.path = pts.filter((x, idx) => idx === 0 || idx === pts.length - 1 || x[2] !== pts[idx + 1][2]).map(x => [Math.round(x[0]), Math.round(x[1])]);
      out.path.unshift([o.x, o.z]);
    }
    return out;
  };
  // A plan of the look-ahead shape that rides 1.6 s on the real trails: a first move, then at most one turn at the
  // steps of kTurnSteps (0.02 s each; for the straight first move also the steps before the turn gap), the first leg at
  // most front - 8, each rider trail cell blocks from the time it was laid. Constant speed (the plans lose speed in a turn).
  const STEPS = [5, 10, 17, 25, 35, 47, 62];
  const planLattice = (o) => {
    const tE = o.t, low = ownLow(tE), v = o.v;
    const blockedAt = (x, z, tau) => {
      const c = R.cell(x, z);
      if (c < 0 || R.world[c]) return true;
      const id = R.owner[c];
      if (id === -2) return false;
      if (id === -1) return R.time[c] < tE - 0.06 && R.time[c] >= low;
      if (R.len[c] < fromLen(id)) return false;
      return R.time[c] <= tE + tau && (alive(id) || lastSeen.get(id) > tE + tau);
    };
    const leg = (x, z, h, t0, t1) => {
      for (let tau = t0; tau <= t1 + 1e-6; tau += SUB / v) if (blockedAt(x + HX[h] * v * (tau - t0), z + HZ[h] * v * (tau - t0), tau)) return false;
      return true;
    };
    for (let m = 0; m < 3; ++m) {
      const h1 = m === 0 ? o.h : (m === 1 ? (o.h + 1) & 3 : (o.h + 3) & 3);
      const front = o.mv[m][2] - 8;
      if (front < 16) continue;
      if (front >= v * 1.6 && leg(o.x, o.z, h1, 0, 1.6)) return { move: m, step: -1 };
      const steps = m === 0 ? [1, 2, 3, 4, ...STEPS] : STEPS.map(x => Math.max(x, 13));
      for (const st of steps) {
        const t1 = st * 0.02;
        if (v * t1 > front || !leg(o.x, o.z, h1, 0, t1)) continue;
        const x1 = o.x + HX[h1] * v * t1, z1 = o.z + HZ[h1] * v * t1;
        for (const h2 of [(h1 + 1) & 3, (h1 + 3) & 3]) if (leg(x1, z1, h2, t1, 1.6)) return { move: m, step: st, second: h2 === ((h1 + 1) & 3) ? 1 : 2 };
      }
    }
    return null;
  };
  res.room = level(lastRoom, room);
  res.open = level(lastOpen, open);
  res.noReturn = res.room.t !== undefined ? res.room : null;
  res.lastEscape = res.room.last;
  // The decisive decision: the last one with a drivable way out (binary search over the decisions of the last 60 s),
  // the move that the cycle really made there (from the next heading), the moves that keep the way out, and the rule.
  {
    let j0 = k;
    while (j0 > 0 && d[j0 - 1].t >= tEnd - 60) --j0;
    const esc = new Map();
    const E = j => { if (!esc.has(j)) esc.set(j, drive(d[j]).escape); return esc.get(j); };
    let dv = null;
    if (!E(j0)) dv = { closedBefore: +(d[j0].t - crash.t).toFixed(2) };
    else if (E(k)) dv = { openAtCrash: true };
    else {
      let lo = j0, hi = k;
      while (hi - lo > 1) { const mid = (lo + hi) >> 1; if (E(mid)) lo = mid; else hi = mid; }
      const o = d[lo], next = d[lo + 1];
      const turn = next.h === o.h ? 0 : (next.h === ((o.h + 1) & 3) ? 1 : (next.h === ((o.h + 3) & 3) ? 2 : -1));
      const G = Math.max(1, Math.ceil(o.v * 0.25 / SUB));
      const keeps = [0, 1, 2].map(m => {
        if (o.mv[m][2] < 48) return 0;
        const h = m === 0 ? o.h : (m === 1 ? (o.h + 1) & 3 : (o.h + 3) & 3);
        return drive(o, { h, g: m === 0 ? G : 1, ahead: m === 0 ? Math.ceil(o.v * 0.06 / SUB) : 0 }).escape ? 1 : 0;
      });
      const s2 = o.s || {};
      // The rider seal: the least time after the decision at which the rider trails laid so far close the way out of
      // the move that the cycle made.
      let sealAfter = null;
      if (turn >= 0) {
        const h = turn === 0 ? o.h : (turn === 1 ? (o.h + 1) & 3 : (o.h + 3) & 3);
        const st = { h, g: turn === 0 ? G : 1, ahead: turn === 0 ? Math.ceil(o.v * 0.06 / SUB) : 0 };
        if (!drive(o, { ...st, riderUntil: o.t }).escape) sealAfter = 0;
        else if (!drive(o, st).escape) {
          let a1 = 0, b1 = tEnd - o.t;
          while (b1 - a1 > 0.1) { const mid = (a1 + b1) / 2; if (drive(o, { ...st, riderUntil: o.t + mid }).escape) a1 = mid; else b1 = mid; }
          sealAfter = +b1.toFixed(1);
        }
      }
      const lat = planLattice(o);
      const km = [0, 1, 2].find(m => keeps[m]);
      const route = km !== undefined ? drive(o, { h: km === 0 ? o.h : (km === 1 ? (o.h + 1) & 3 : (o.h + 3) & 3), g: km === 0 ? G : 1, ahead: km === 0 ? Math.ceil(o.v * 0.06 / SUB) : 0, path: true }).path : null;
      dv = { t: +(o.t - crash.t).toFixed(2), why: o.why, nextWhy: next.why, best: o.best, ok: o.ok, made: turn, keeps: keeps.join(""), lattice: lat,
        sc: s2.sc, de: s2.de, pl: s2.pl, pk: s2.pk, run: s2.run, kill: s2.kv ? s2.kv[0] : -1, hug: s2.hg, v: o.v,
        fronts: o.mv.map(m => m[2]), valid: o.mv.map(m => m[0]), space: o.mv.map(m => m[6]), traps: o.mv.map(m => m[7]), sealAfter,
        riderBeforeFront: s2.de && s2.de[0] >= 0 && s2.de[0] * o.v < o.mv[0][2] - 150,
        near: Math.round(Math.min(1e9, ...(o.r || []).map(r => Math.hypot(r[1] - o.x, r[2] - o.z)))), nearV: (() => { let bst = null; for (const r of o.r || []) { const dd = Math.hypot(r[1] - o.x, r[2] - o.z); if (!bst || dd < bst[0]) bst = [dd, r[4]]; } return bst ? Math.round(bst[1]) : 0; })(),
        lostAfter: +(next.t - crash.t).toFixed(2), route, x: o.x, z: o.z };
    }
    res.dv = dv;
  }
  res.rows = rows.filter(r => r.inWindow);
  // The first decision of the last run of "each plan crashes" (no gap over 0.2 s).
  let runStart = null;
  for (let j = res.rows.length - 1; j >= 0; --j) {
    if (/each plan crashes/.test(res.rows[j].why)) runStart = res.rows[j].t;
    else if (runStart !== null && res.rows[j].t < runStart - 0.2) break;
  }
  res.allCrashRun = runStart;
  res.allCrashCount = res.rows.filter(r => /each plan crashes/.test(r.why)).length;
  res.turns = ride.turns.filter(t => t.t >= tEnd - WINDOW && t.t <= crash.t).map(t => ({ t: +(t.t - crash.t).toFixed(2), dir: t.dir, v: t.v, why: t.why }));
  if (svgDir) res.svg = drawSvg(res, ride, R, paths, crash, tEnd, blk, last, idx);
  return res;
}

function drawSvg(res, ride, R, paths, crash, tEnd, blk, last, idx) {
  const own = paths.get(-1) || [];
  const recent = own.filter(p => p[2] >= tEnd - WINDOW);
  let x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity;
  const box = [...recent];
  if (res.dv && res.dv.x !== undefined) { box.push([res.dv.x, res.dv.z]); if (res.dv.route) box.push(...res.dv.route.slice(0, 6)); }
  for (const p of box) { x0 = Math.min(x0, p[0]); x1 = Math.max(x1, p[0]); z0 = Math.min(z0, p[1]); z1 = Math.max(z1, p[1]); }
  const pad = 2500;
  x0 -= pad; x1 += pad; z0 -= pad; z1 += pad;
  const W = 900, s = W / (x1 - x0), H = (z1 - z0) * s;
  const X = x => ((x - x0) * s).toFixed(1), Z = z => (60 + H - (z - z0) * s).toFixed(1);
  let o = `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${(H + 64).toFixed(0)}" font-family="sans-serif" font-size="11"><rect width="100%" height="100%" fill="white"/>`;
  // World cells and the pocket at the crash.
  const step = R.f;
  for (let k = 0; k < R.nz; k += step) for (let i = 0; i < R.nx; i += step) {
    const x = R.ox + i * SUB, z = R.oz + k * SUB;
    if (x + 128 < x0 || x > x1 || z + 128 < z0 || z > z1) continue;
    if (R.world[k * R.nx + i]) o += `<rect x="${X(x)}" y="${Z(z + 128)}" width="${(128 * s).toFixed(1)}" height="${(128 * s).toFixed(1)}" fill="#bbb"/>`;
  }
  if (res.pocket && res.pocket.closer !== "open") {
    flood(R, last.x, last.z, blk(tEnd, "now"));
    const st = R.stamp;
    for (let c = 0; c < R.seen.length; ++c) {
      if (R.seen[c] !== st || R.world[c] || R.owner[c] !== -2) continue;
      const i = c % R.nx, k = (c - i) / R.nx, x = R.ox + i * SUB, z = R.oz + k * SUB;
      if (x < x0 || x > x1 || z < z0 || z > z1) continue;
      o += `<rect x="${X(x)}" y="${Z(z + SUB)}" width="${(SUB * s + 0.3).toFixed(1)}" height="${(SUB * s + 0.3).toFixed(1)}" fill="#fff2a8"/>`;
    }
  }
  let plans = "";
  const poly = (pts, col, w, extra = "") => { let r = ""; for (let i = 0; i + 1 < pts.length; i += 40) r += `<polyline fill="none" stroke="${col}" stroke-width="${w}" ${extra} points="${pts.slice(i, i + 41).map(p => `${X(p[0])},${Z(p[1])}`).join(" ")}"/>`; return r; };
  const trailsAt = o.length;
  o += poly(own.filter(p => p[2] < tEnd - WINDOW), "#9db7e8", 1.5);
  o += poly(recent, "#1f5fd6", 2.5);
  const cols = ["#d62020", "#e08000", "#8a2be2", "#0a8a3a", "#a05a2c"];
  let ci = 0;
  for (const [id, pts] of paths) {
    if (id === -1) continue;
    const col = cols[ci++ % cols.length];
    o += poly(pts.filter(p => p[2] < tEnd - WINDOW), col, 1, `stroke-opacity="0.4"`);
    o += poly(pts.filter(p => p[2] >= tEnd - WINDOW), col, 2);
    const e = pts[pts.length - 1];
    o += `<text x="${+X(e[0]) + 4}" y="${+Z(e[1]) - 4}" fill="${col}">r${id}</text>`;
  }
  // The chosen plans each 1 s, and at the last escape and the start of the all-crash run.
  const keyT = new Set([res.lastEscape, res.allCrashRun].filter(t => t !== null));
  let lastDraw = -99;
  for (const r of res.rows) {
    const key = keyT.has(r.t);
    if (!key && r.t - lastDraw < 1.0) continue;
    lastDraw = r.t;
    if (!r.pl) continue;
    const [m, step2, m2] = r.pl;
    let h = m === 0 ? r.h : (m === 1 ? (r.h + 1) & 3 : (r.h + 3) & 3);
    const v = r.v, tTurn = step2 >= 0 && step2 < 80 && m2 ? step2 * 0.02 : 1.6;
    const p1 = [r.x + HX[h] * v * tTurn, r.z + HZ[h] * v * tTurn];
    const pts = [[r.x, r.z], p1];
    if (tTurn < 1.6) {
      h = m2 === 1 ? (h + 1) & 3 : (h + 3) & 3;
      pts.push([p1[0] + HX[h] * v * (1.6 - tTurn) * 0.7, p1[1] + HZ[h] * v * (1.6 - tTurn) * 0.7]);
    }
    const col = /each plan crashes/.test(r.why) ? "#c00" : "#0a0";
    plans += poly(pts, col, key ? 1.8 : 1, `stroke-dasharray="4 3" stroke-opacity="${key ? 1 : 0.5}"`);
    plans += `<text x="${+X(r.x) + 3}" y="${+Z(r.z) + 12}" font-size="10" fill="#333">${r.t.toFixed(1)}</text>`;
  }
  for (const r of res.rows) if (/each plan crashes/.test(r.why)) o += `<circle cx="${X(r.x)}" cy="${Z(r.z)}" r="1.2" fill="#c00"/>`;
  if (res.dv && res.dv.x !== undefined) {
    if (res.dv.route) o += poly(res.dv.route, "#00b050", 3, 'stroke-opacity="0.7"');
    o += `<circle cx="${X(res.dv.x)}" cy="${Z(res.dv.z)}" r="7" fill="none" stroke="#000" stroke-width="2"/>`;
  }
  o = o.slice(0, trailsAt) + plans + o.slice(trailsAt);
  o += `<text x="${X(crash.hx)}" y="${+Z(crash.hz) + 7}" font-size="22" text-anchor="middle">✕</text>`;
  const p = res.pocket;
  o += `<text x="8" y="16">${res.file} ride ${idx} crash ${res.what} t=${res.t.toFixed(1)}: pocket ${p.cells} cells (${p.sec} s), closer ${p.closer}; last escape ${res.lastEscape ?? "none in 10 s"}, all-crash run from ${res.allCrashRun ?? "-"}; decisive ${res.dv && res.dv.t !== undefined ? res.dv.t + " s (black ring), a way out in green" : JSON.stringify(res.dv)}</text>`;
  o += `<text x="8" y="32">own trail blue (last 10 s dark), riders colored (last 10 s solid), gray: world, yellow: pocket at the crash; dashed: chosen plan each 1 s (green lives, red each plan crashes)</text>`;
  o += `<text x="8" y="48">red dots: decisions where each plan crashes; labels: seconds before the crash</text></svg>`;
  fs.mkdirSync(svgDir, { recursive: true });
  const name = `${res.file.replace(/\.trace$/, "")}-r${idx}-t${Math.round(res.t)}.svg`;
  fs.writeFileSync(path.join(svgDir, name), o);
  return name;
}

const out = [];
for (const f of files) {
  const rides = parse(f);
  rides.forEach((ride, idx) => {
    for (const c of ride.crashes) {
      const r = analyse(f, ride, c, idx);
      if (r) out.push(r);
    }
  });
}
for (const r of out) {
  if (r.kind) { if (list) console.log(`${r.file} ride ${r.ride} t ${r.t.toFixed(1)} ${r.what}: ${r.kind} (${r.gap} s)`); continue; }
  const p = r.pocket;
  console.log(`${r.file} ride ${r.ride} t ${r.t.toFixed(1)} ${r.what}${r.rider >= 0 ? " " + r.rider : ""}: pocket ${p.cells} (${p.sec} s) closer ${p.closer} [noOwn ${p.noOwn} noRider ${p.noRider}]; last escape ${r.lastEscape}; no return ${r.noReturn ? `${r.noReturn.t} (${r.noReturn.sec} s, now ${r.noReturn.nowSec} s) sealer ${r.noReturn.sealer} walls ${r.noReturn.walls} own ${r.noReturn.edge.own}` : "-"}; open lost ${r.open.t ?? "-"} (${r.open.sec ?? ""} s) sealer ${r.open.sealer ?? "-"}; decisive ${r.dv && r.dv.t !== undefined ? `${r.dv.t} made ${MOVES[r.dv.made] ?? "?"} keeps ${r.dv.keeps} lattice ${r.dv.lattice ? MOVES[r.dv.lattice.move] + "," + r.dv.lattice.step : "none"} seal ${r.dv.sealAfter} (${r.dv.why.slice(0, 30)})` : JSON.stringify(r.dv)}; all-crash from ${r.allCrashRun} (${r.allCrashCount} decisions)${r.svg ? " svg " + r.svg : ""}`);
  if (list) {
    for (const w of r.rows) {
      const mv = w.mv.map((m, i) => `${MOVES[i][0]}:${m.valid ? "" : "!"}${m.front}/${m.space}${m.trap ? "T" : ""}`).join(" ");
      console.log(`  ${w.t.toFixed(2).padStart(6)} v${w.v} h${w.h} best ${MOVES[w.best]} ${w.why.padEnd(46).slice(0, 46)} sc ${w.sc ? w.sc.join("/") : "-"} de ${w.de ? w.de.join("/") : "-"} pl ${w.pl ? w.pl.join(",") : "-"} pk ${w.pk ? w.pk.join(",") : "-"} run ${w.run} kill ${w.kill} | ${mv} | now ${w.nowSec}s hind ${w.hindSec}s | near r${w.nearId} ${w.near} @${w.nearV}`);
    }
    for (const t of r.turns) console.log(`  turn ${t.t} ${t.dir > 0 ? "right" : "left"} v${t.v} ${t.why}`);
  }
}
if (jsonOut) fs.writeFileSync(jsonOut, JSON.stringify(out, null, 1));
