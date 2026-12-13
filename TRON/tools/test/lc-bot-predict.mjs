// lc-bot-predict.mjs: how well the rider model of the test bot (LightCycleArena, fight mode) predicts the AI riders.
//
//   node TRON/tools/test/lc-bot-predict.mjs [--keep <units>] [--json <file>] <label>=<trace>[,<trace>...] ...
//
// Each decision of the trace (LT_LC_TRACE) gives the cycles of its best plan at 0.5, 1 and 1.6 s (the "pp" field). The
// tool compares each predicted rider with the rider that the trace shows at that time (the decision nearest in time,
// moved along its heading to the exact time). The plan holds for the riders only if the bot rides its plan: a sample
// counts only if the bot is within --keep units (default 150) of its own predicted point. "kept" is that part.
//
// Riders are named R1, R2... in the order of their first decision in a ride. Per label, rider and horizon: the kept samples, the median and p90 of the position error, the heading match, the
// missed turns (the rider turned, the model not), the phantom turns (the model turned, the rider not), the crashes
// (predicted and real, predicted only, real only). The context rows split the error by: the rider in sight of the
// bot or not (trace), in a zone or not, and near a closed cell of the grid (within 256 units) or not.
// The position error of the client copy of a rider is about 30 units (the client extrapolates the server point).
import fs from "fs";

const HX = [1, 0, -1, 0], HZ = [0, 1, 0, -1];
const HORIZONS = [0.5, 1.0, 1.6];
const NEAR_WALL = 256;
const args = process.argv.slice(2);
let keep = 150, jsonOut = null;
const sets = [];
for (let i = 0; i < args.length; ++i) {
  if (args[i] === "--keep") keep = +args[++i];
  else if (args[i] === "--json") jsonOut = args[++i];
  else { const [label, list] = args[i].split("="); sets.push({ label, files: list.split(",").filter(Boolean) }); }
}
if (!sets.length) { console.error("usage: lc-bot-predict.mjs [--keep <units>] [--json <file>] <label>=<trace>[,<trace>...] ..."); process.exit(1); }

function parse(file) {
  const rides = [];
  let ride = null;
  for (const l of fs.readFileSync(file, "latin1").split("\n")) {
    if (!l.startsWith("{")) continue;
    let o;
    try { o = JSON.parse(l); } catch { continue; }
    if (o.k === "grid") { ride = { grid: o, d: [] }; rides.push(ride); continue; }
    if (o.k === "reset") { ride = null; continue; }
    if (ride && o.k === "d") ride.d.push(o);
  }
  return rides.filter(r => r.d.length > 1);
}

function wallNear(grid, x, z) {
  if (!grid._set) { grid._set = new Set(); for (const [k, i0, i1] of grid.runs) for (let i = i0; i <= i1; ++i) grid._set.add(k * 100000 + i); }
  const n = Math.ceil(NEAR_WALL / grid.cell), ci = Math.floor((x - grid.ox) / grid.cell), ck = Math.floor((z - grid.oz) / grid.cell);
  for (let dk = -n; dk <= n; ++dk) for (let di = -n; di <= n; ++di) if (!grid._set.has((ck + dk) * 100000 + ci + di)) return true;
  return false;
}

// The decision nearest to time t (binary search), or null if none is within 0.06 s.
function at(d, t) {
  let lo = 0, hi = d.length - 1;
  while (hi - lo > 1) { const m = (lo + hi) >> 1; if (d[m].t < t) lo = m; else hi = m; }
  const o = Math.abs(d[lo].t - t) <= Math.abs(d[hi].t - t) ? d[lo] : d[hi];
  return Math.abs(o.t - t) <= 0.06 ? o : null;
}
const move = (x, z, h, v, dt) => [x + HX[h] * v * dt, z + HZ[h] * v * dt];
const q = (a, p) => { if (!a.length) return NaN; const s = [...a].sort((x, y) => x - y); return s[Math.min(s.length - 1, Math.floor(p * s.length))]; };

function newCell() { return { n: 0, err: [], head: 0, missed: 0, phantom: 0, both: 0, predOnly: 0, realOnly: 0 }; }
const result = {};
for (const set of sets) {
  const R = result[set.label] = { all: HORIZONS.map(() => ({ samples: 0, kept: 0 })), riders: {}, ctx: {} };
  for (const file of set.files) {
    for (const ride of parse(file)) {
      const d = ride.d;
      // Riders by the order of their first decision in the ride (the spawn order of the sandbox scripts): R1, R2...
      const name = {};
      for (const o of d) for (const r of o.r || []) if (!(r[0] in name)) name[r[0]] = `R${Object.keys(name).length + 1}`;
      for (let i = 0; i < d.length; ++i) {
        const o = d[i];
        if (!o.s || !o.s.pp) continue;
        const rid0 = {};
        for (const r of o.r || []) rid0[r[0]] = r;
        for (let h = 0; h < HORIZONS.length; ++h) {
          const list = o.s.pp[h];
          if (!list || !list.length) continue;
          const t1 = o.t + HORIZONS[h], o1 = at(d, t1);
          if (!o1) continue;
          const bot = list.find(p => p[0] === -1);
          if (!bot) continue;
          R.all[h].samples++;
          const [bx, bz] = move(o1.x, o1.z, o1.h, o1.v, t1 - o1.t);
          if (Math.hypot(bx - bot[1], bz - bot[2]) > keep) continue;
          R.all[h].kept++;
          // The headings of each rider between the two decisions: a turn happened if any heading differs from the start.
          const turned = {};
          for (let j = i + 1; j < d.length && d[j].t <= o1.t; ++j) for (const r of d[j].r || []) if (rid0[r[0]] && r[3] !== rid0[r[0]][3]) turned[r[0]] = true;
          for (const p of list) {
            if (p[0] === -1) continue;
            const r0 = rid0[p[0]];
            if (!r0) continue;
            const r1 = (o1.r || []).find(r => r[0] === p[0]);
            const key = `${name[p[0]]}|${h}`;
            const c = R.riders[key] = R.riders[key] || newCell();
            const predDead = p[5] === 1, realDead = !r1;
            if (predDead && realDead) { c.both++; continue; }
            if (predDead) { c.predOnly++; continue; }
            if (realDead) { c.realOnly++; continue; }
            const [rx, rz] = move(r1[1], r1[2], r1[3], r1[4], t1 - o1.t);
            const e = Math.hypot(rx - p[1], rz - p[2]);
            c.n++; c.err.push(e);
            if (p[4] === r1[3]) c.head++;
            const realTurn = !!turned[p[0]], predTurn = p[4] !== r0[3];
            if (realTurn && !predTurn) c.missed++;
            if (predTurn && !realTurn) c.phantom++;
            const tags = [`sight ${r0[6] ? "yes" : "no"}`, `zone ${r0[9] ? "yes" : "no"}`, `wall ${wallNear(ride.grid, r0[1], r0[2]) ? "near" : "far"}`];
            for (const tg of tags) {
              const ck = `${tg}|${h}`;
              const cc = R.ctx[ck] = R.ctx[ck] || newCell();
              cc.n++; cc.err.push(e);
            }
          }
        }
      }
    }
  }
}

const pct = (a, b) => b ? `${(100 * a / b).toFixed(0)} %` : "-";
const row = (name, c) => `| ${name} | ${c.n} | ${q(c.err, 0.5).toFixed(0)} | ${q(c.err, 0.9).toFixed(0)} | ${pct(c.err.filter(e => e > 300).length, c.n)} | ${pct(c.head, c.n)} | ${c.missed} | ${c.phantom} | ${c.both} / ${c.predOnly} / ${c.realOnly} |`;
const head = "| rider, horizon | samples | median | p90 | > 300 | heading | missed turns | phantom turns | crash both / pred only / real only |\n|---|---|---|---|---|---|---|---|---|";
const json = {};
for (const set of sets) {
  const R = result[set.label];
  console.log(`\n## ${set.label}\n`);
  console.log(`kept (the bot within ${keep} of its plan): ${HORIZONS.map((t, h) => `${t} s ${pct(R.all[h].kept, R.all[h].samples)} of ${R.all[h].samples}`).join(", ")}\n`);
  console.log(head);
  const sum = HORIZONS.map(() => newCell());
  for (const key of Object.keys(R.riders).sort()) {
    const [id, h] = key.split("|");
    const c = R.riders[key], s = sum[+h];
    s.n += c.n; s.err.push(...c.err); s.head += c.head; s.missed += c.missed; s.phantom += c.phantom; s.both += c.both; s.predOnly += c.predOnly; s.realOnly += c.realOnly;
    console.log(row(`${id}, ${HORIZONS[+h]} s`, c));
  }
  for (let h = 0; h < HORIZONS.length; ++h) console.log(row(`**all, ${HORIZONS[h]} s**`, sum[h]));
  for (const key of Object.keys(R.ctx).sort()) {
    const [tg, h] = key.split("|");
    const c = R.ctx[key];
    console.log(`| ${tg}, ${HORIZONS[+h]} s | ${c.n} | ${q(c.err, 0.5).toFixed(0)} | ${q(c.err, 0.9).toFixed(0)} | ${pct(c.err.filter(e => e > 300).length, c.n)} | | | | |`);
  }
  json[set.label] = HORIZONS.map((t, h) => ({ t, n: sum[h].n, median: q(sum[h].err, 0.5), p90: q(sum[h].err, 0.9), over300: sum[h].n ? sum[h].err.filter(e => e > 300).length / sum[h].n : 0,
    heading: sum[h].n ? sum[h].head / sum[h].n : 0, missed: sum[h].missed, phantom: sum[h].phantom, crash: [sum[h].both, sum[h].predOnly, sum[h].realOnly], kept: R.all[h].kept, samples: R.all[h].samples }));
}
if (jsonOut) fs.writeFileSync(jsonOut, JSON.stringify(json, null, 1));
