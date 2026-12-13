// lc-bot-space.mjs: where the test bot rides on light cycles, and how much free space it keeps, against the riders.
//
//   node TRON/tools/test/lc-bot-space.mjs [--svg <dir>] [--every <s>] <label>=<trace>[,<trace>...] ...
//
// For each label (a set of LT_LC_TRACE files of one build) it rebuilds the trails from the decisions (32-unit cells)
// and samples each cycle every --every seconds (default 0.25):
//   - clear: the distance to the nearest closed cell (world, a trail), in units, up to 2048. The fresh own trail
//     (the last 1024 units) does not count.
//   - open: the directions on, left and right with 1500 units or more of free road. ahead: the free road on (up to 4096).
//     lane: the free road to the left plus to the right (up to 2048 each): the width of the lane.
//   - region: a flood from the cycle, capped at 20000 cells (about 61 M square units), each 1 s. "boxed" is the part of
//     the samples whose region is under the cap.
//   - centre: the distance to the centre of the free floor, over the mean distance of the free floor to that centre
//     (1.0: as a random point of the floor).
//   - near a world wall: the part of the samples with a world cell within 512 units (a square).
//   - turns: the turns of the bot per minute of ride.
// --svg writes a heat map of the positions for each arena and label: bot left, riders right.
import fs from "fs";
import path from "path";

const WALL_NEAR = 512, SUB = 32, CLEAR_MAX = 64, OPEN_ROAD = 1500, REGION_CAP = 60000, FRESH = 1024, BIN = 512;
const HX = [1, 0, -1, 0], HZ = [0, 1, 0, -1];
const args = process.argv.slice(2);
let svgDir = null, every = 0.25;
const sets = [];
for (let i = 0; i < args.length; ++i) {
  if (args[i] === "--svg") svgDir = args[++i];
  else if (args[i] === "--every") every = +args[++i];
  else { const [label, list] = args[i].split("="); sets.push({ label, files: list.split(",").filter(Boolean) }); }
}

function parse(file) {
  const rides = [];
  let ride = null;
  for (const l of fs.readFileSync(file, "latin1").split("\n")) {
    if (!l.startsWith("{")) continue;
    let o;
    try { o = JSON.parse(l); } catch { continue; }
    if (o.k === "grid") { ride = { grid: o, d: [] }; rides.push(ride); continue; }
    if (ride && o.k === "d") ride.d.push(o);
  }
  return rides.filter(r => r.d.length > 1);
}

class Arena {
  constructor(g) {
    this.ox = g.ox; this.oz = g.oz; this.f = g.cell / SUB;
    this.nx = g.nx * this.f; this.nz = g.nz * this.f;
    this.world = new Uint8Array(this.nx * this.nz).fill(1);
    let sx = 0, sz = 0, n = 0;
    for (const [k, i0, i1] of g.runs)
      for (let i = i0; i <= i1; ++i) {
        for (let dk = 0; dk < this.f; ++dk) for (let di = 0; di < this.f; ++di) this.world[(k * this.f + dk) * this.nx + i * this.f + di] = 0;
        sx += i + 0.5; sz += k + 0.5; ++n;
      }
    this.cx = g.ox + sx / n * g.cell; this.cz = g.oz + sz / n * g.cell;
    let sd = 0;
    for (const [k, i0, i1] of g.runs) for (let i = i0; i <= i1; ++i) sd += Math.hypot(g.ox + (i + 0.5) * g.cell - this.cx, g.oz + (k + 0.5) * g.cell - this.cz);
    this.meanR = sd / n;
    this.key = `${g.ox},${g.oz},${g.nx},${g.nz}`;
    this.grid = g;
  }
}

function analyseRide(ride, acc) {
  const A = new Arena(ride.grid);
  const N = A.nx * A.nz;
  const owner = new Int16Array(N).fill(-32768), len = new Float32Array(N), seen = new Int32Array(N);
  let stamp = 0;
  const lenNow = new Map(), maxLen = new Map(), last = new Map();
  const cellOf = (x, z) => { const i = Math.floor((x - A.ox) / SUB), k = Math.floor((z - A.oz) / SUB); return i < 0 || k < 0 || i >= A.nx || k >= A.nz ? -1 : k * A.nx + i; };
  const lay = (id, ax, az, bx, bz, h) => {
    const pts = (h & 1) === 0 ? [[bx, az], [bx, bz]] : [[ax, bz], [bx, bz]];
    let x = ax, z = az, L = lenNow.get(id) || 0;
    for (const [px, pz] of pts) {
      const d = Math.abs(px - x) + Math.abs(pz - z), n = Math.max(1, Math.ceil(d / (SUB / 2)));
      for (let s = 1; s <= n; ++s) { const c = cellOf(x + (px - x) * s / n, z + (pz - z) * s / n); if (c >= 0) { owner[c] = id; len[c] = L + d * s / n; } }
      L += d; x = px; z = pz;
    }
    lenNow.set(id, L);
  };
  let alive = new Set();
  const closed = (c, self) => {
    if (A.world[c]) return true;
    const o = owner[c];
    if (o === -32768 || !alive.has(o)) return false;
    const age = lenNow.get(o) - len[c];
    if (age > maxLen.get(o)) return false;
    return !(o === self && age < FRESH);
  };
  const wallNear = (x, z, r) => {
    const i0 = Math.floor((x - A.ox) / SUB), k0 = Math.floor((z - A.oz) / SUB), n = Math.ceil(r / SUB);
    for (let k = k0 - n; k <= k0 + n; ++k) for (let i = i0 - n; i <= i0 + n; ++i) if (i < 0 || k < 0 || i >= A.nx || k >= A.nz || A.world[k * A.nx + i]) return true;
    return false;
  };
  const clearance = (x, z, self) => {
    const c0 = cellOf(x, z); if (c0 < 0) return 0;
    const i0 = c0 % A.nx, k0 = (c0 / A.nx) | 0;
    for (let r = 1; r <= CLEAR_MAX; ++r) {
      for (let t = -r; t <= r; ++t) {
        for (const [i, k] of [[i0 + t, k0 - r], [i0 + t, k0 + r], [i0 - r, k0 + t], [i0 + r, k0 + t]]) {
          if (i < 0 || k < 0 || i >= A.nx || k >= A.nz || closed(k * A.nx + i, self)) return (r - 0.5) * SUB;
        }
      }
    }
    return CLEAR_MAX * SUB;
  };
  const road = (x, z, h, self, max) => {
    let i = Math.floor((x - A.ox) / SUB), k = Math.floor((z - A.oz) / SUB);
    for (let n = 1; n * SUB < max; ++n) {
      i += HX[h]; k += HZ[h];
      if (i < 0 || k < 0 || i >= A.nx || k >= A.nz || closed(k * A.nx + i, self)) return (n - 1) * SUB;
    }
    return max;
  };
  const region = (x, z, self) => {
    const c0 = cellOf(x, z); if (c0 < 0) return 0;
    ++stamp;
    const q = [c0]; seen[c0] = stamp;
    for (let j = 0; j < q.length && q.length < REGION_CAP; ++j) {
      const c = q[j], i = c % A.nx;
      for (const n of [i + 1 < A.nx ? c + 1 : -1, i > 0 ? c - 1 : -1, c + A.nx < N ? c + A.nx : -1, c - A.nx]) {
        if (n < 0 || seen[n] === stamp || closed(n, self)) continue;
        seen[n] = stamp; q.push(n);
      }
    }
    return Math.min(q.length, REGION_CAP);
  };
  let heat = acc.heat.get(A.key);
  if (!heat) { heat = { grid: A.grid, bot: new Map(), rid: new Map() }; acc.heat.set(A.key, heat); }
  let tNext = ride.d[0].t, tRegion = ride.d[0].t, lastH = null, turns = 0;
  const t0 = ride.d[0].t;
  let tEnd = t0;
  for (const d of ride.d) {
    const items = [[-1, d.x, d.z, d.h, d.tm]];
    for (const r of d.r || []) items.push([r[0], r[1], r[2], r[3], r[5]]);
    alive = new Set(items.map(it => it[0]));
    for (const [id, x, z, h, tm] of items) {
      const p = last.get(id);
      if (p && Math.abs(p[0] - x) + Math.abs(p[1] - z) < 3000) lay(id, p[0], p[1], x, z, p[2]);
      else if (!lenNow.has(id)) lenNow.set(id, 0);
      last.set(id, [x, z, h]); maxLen.set(id, tm > 0 ? tm : 1e9);
    }
    if (lastH !== null && d.h !== lastH) ++turns;
    lastH = d.h;
    tEnd = d.t;
    if (d.t < tNext) continue;
    tNext = d.t + every;
    const doRegion = d.t >= tRegion;
    if (doRegion) tRegion = d.t + 1.0;
    for (const [id, x, z, h] of items) {
      const who = id === -1 ? acc.bot : acc.rid;
      who.n++;
      who.clear.push(clearance(x, z, id));
      const rOn = road(x, z, h, id, 4096), rL = road(x, z, (h + 1) & 3, id, 2048), rR = road(x, z, (h + 3) & 3, id, 2048);
      who.open += (rOn >= OPEN_ROAD) + (rL >= OPEN_ROAD) + (rR >= OPEN_ROAD);
      who.ahead.push(rOn);
      who.lane.push(rL + rR);
      if (wallNear(x, z, WALL_NEAR)) who.wall++;
      who.centre += Math.hypot(x - A.cx, z - A.cz) / A.meanR;
      if (doRegion) { const r = region(x, z, id); who.region.push(r); if (r < REGION_CAP) who.boxed++; }
      const m = id === -1 ? heat.bot : heat.rid;
      const b = `${Math.floor((x - A.ox) / BIN)},${Math.floor((z - A.oz) / BIN)}`;
      m.set(b, (m.get(b) || 0) + 1);
    }
  }
  acc.turns += turns;
  acc.minutes += (tEnd - t0) / 60;
  acc.rides++;
}

const q = (a, p) => { if (!a.length) return NaN; const s = [...a].sort((x, y) => x - y); return s[Math.min(s.length - 1, Math.floor(p * s.length))]; };
const who = () => ({ wall: 0, n: 0, clear: [], ahead: [], lane: [], open: 0, centre: 0, region: [], boxed: 0 });
const line = (name, w) => `${name.padEnd(6)} samples ${String(w.n).padStart(6)}  clear p25/p50 ${q(w.clear, .25).toFixed(0).padStart(4)}/${q(w.clear, .5).toFixed(0).padStart(4)}  mean ${(w.clear.reduce((s, v) => s + v, 0) / Math.max(1, w.n)).toFixed(0).padStart(4)}  ahead p50 ${q(w.ahead, .5)}  lane p25/p50 ${q(w.lane, .25)}/${q(w.lane, .5)}  lane under 1000 ${(100 * w.lane.filter(v => v < 1000).length / Math.max(1, w.n)).toFixed(1)} %
          open ${(w.open / Math.max(1, w.n)).toFixed(2)}  clear under 200 ${(100 * w.clear.filter(v => v < 200).length / Math.max(1, w.n)).toFixed(1).padStart(5)} %  boxed ${(100 * w.boxed / Math.max(1, w.region.length)).toFixed(1).padStart(5)} %  region p25 ${String(q(w.region, .25)).padStart(5)}  centre ${(w.centre / Math.max(1, w.n)).toFixed(2)}  near a world wall ${(100 * w.wall / Math.max(1, w.n)).toFixed(1)} %`;

function heatSvg(file, h, label) {
  const g = h.grid;
  let b0 = [1e9, 1e9], b1 = [-1e9, -1e9];
  for (const m of [h.bot, h.rid]) for (const k of m.keys()) { const [bi, bk] = k.split(",").map(Number); b0 = [Math.min(b0[0], bi), Math.min(b0[1], bk)]; b1 = [Math.max(b1[0], bi), Math.max(b1[1], bk)]; }
  const x0 = g.ox + (b0[0] - 1) * BIN, z0 = g.oz + (b0[1] - 1) * BIN, x1 = g.ox + (b1[0] + 2) * BIN, z1 = g.oz + (b1[1] + 2) * BIN;
  const S = 600 / Math.max(x1 - x0, z1 - z0), W = Math.ceil((x1 - x0) * S), H = Math.ceil((z1 - z0) * S);
  const X = (x, side) => (side * (W + 20) + (x - x0) * S).toFixed(1), Y = z => (30 + (z1 - z) * S).toFixed(1);
  let s = `<svg xmlns="http://www.w3.org/2000/svg" width="${2 * W + 20}" height="${Math.max(H + 40, 2 * W + 20)}"><rect width="100%" height="100%" fill="white"/>`;
  s += `<text x="4" y="14" font-size="12" font-family="sans-serif">${label}: time at each place (bins of ${BIN} units, darker = more); left the bot, right the riders; gray = no floor</text>`;
  for (const [side, m] of [[0, h.bot], [1, h.rid]]) {
    s += `<rect x="${X(x0, side)}" y="${Y(z1)}" width="${W}" height="${H}" fill="#999"/>`;
    for (const [k, i0, i1] of g.runs) {
      const za = g.oz + k * g.cell, xa = g.ox + i0 * g.cell, xb = g.ox + (i1 + 1) * g.cell;
      if (za + g.cell < z0 || za > z1 || xb < x0 || xa > x1) continue;
      const ca = Math.max(xa, x0), cb = Math.min(xb, x1), zt = Math.min(za + g.cell, z1);
      s += `<rect x="${X(ca, side)}" y="${Y(zt)}" width="${((cb - ca) * S).toFixed(1)}" height="${((zt - Math.max(za, z0)) * S + 0.3).toFixed(1)}" fill="#fff"/>`;
    }
    let tot = 0; for (const v of m.values()) tot += v;
    const max = Math.max(...m.values(), 1) / tot;
    for (const [k, v] of m) {
      const [bi, bk] = k.split(",").map(Number), a = Math.sqrt(v / tot / max);
      s += `<rect x="${X(g.ox + bi * BIN, side)}" y="${Y(g.oz + (bk + 1) * BIN)}" width="${(BIN * S).toFixed(1)}" height="${(BIN * S).toFixed(1)}" fill="${side ? "#c03" : "#03c"}" fill-opacity="${a.toFixed(2)}"/>`;
    }
  }
  fs.writeFileSync(file, s + "</svg>");
}

for (const { label, files } of sets) {
  const acc = { bot: who(), rid: who(), heat: new Map(), turns: 0, minutes: 0, rides: 0 };
  for (const f of files) { let rides; try { rides = parse(f); } catch { continue; } for (const r of rides) analyseRide(r, acc); }
  console.log(`${label}: ${files.length} traces, ${acc.rides} rides, ${acc.minutes.toFixed(1)} min, bot turns ${(acc.turns / Math.max(acc.minutes, 1e-9)).toFixed(1)} per min (${(acc.turns / Math.max(1, acc.rides)).toFixed(1)} per ride)`);
  console.log("  " + line("bot", acc.bot));
  console.log("  " + line("riders", acc.rid));
  if (svgDir) {
    fs.mkdirSync(svgDir, { recursive: true });
    let n = 0;
    for (const h of acc.heat.values()) heatSvg(path.join(svgDir, `${label}-${n++}.svg`), h, `${label} ${h.grid.ox},${h.grid.oz}`);
  }
}
