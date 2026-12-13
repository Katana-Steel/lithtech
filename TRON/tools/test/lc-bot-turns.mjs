#!/usr/bin/env node
// lc-bot-turns.mjs [--json out.json] [--by-file] trace...: the turns of the light cycle bot (LT_LC_TRACE) by reason.
// For each turn: the rule that made it (the "why" of the turn line), and for a look-ahead turn with a living straight
// move, the term that won over the straight move (the decision line before the turn). A turn is reversed if the next
// turn goes to the other side within 0.5 s (or 2 s): the heading comes back, the cycle rides a step.
import { readFileSync, writeFileSync } from "node:fs";

const args = process.argv.slice(2);
let jsonOut = null, byFile = false;
const files = [];
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--json") jsonOut = args[++i];
  else if (args[i] === "--by-file") byFile = true;
  else files.push(args[i]);
}
if (!files.length) {
  console.error("usage: lc-bot-turns.mjs [--json out.json] [--by-file] trace...");
  process.exit(1);
}

function reasonOf(why) {
  if (why.startsWith("look-ahead: the second turn")) return "second turn";
  if (why.startsWith("look-ahead: the turn of the attack")) return "attack turn";
  if (why.startsWith("look-ahead: the hug")) return "hug turn";
  if (why.startsWith("look-ahead: each plan crashes, the route out")) return "all-crash route";
  if (why.startsWith("look-ahead: each plan crashes, the longest ride")) return "all-crash ride";
  if (why.startsWith("look-ahead: each plan crashes")) return "all-crash latest";
  if (why.startsWith("look-ahead: the turn rules")) return "turn rules";
  if (why.startsWith("look-ahead")) return "look-ahead";
  if (why.startsWith("the way to a powerup")) return "powerup way";
  return why.replace(/ \(.*\)$/, "");
}

// The term that makes the chosen move beat the straight move (s.tm: [space, chase, edge, open] of the best plan of a move).
function winTerm(d, m) {
  const s = d.s;
  if (!s || !s.tm || !s.sc) return "?";
  if (s.de && s.de[0] >= 0) return "straight crashes";
  if (s.kv && s.kv[0] >= 0 && s.pl && s.pl[0] === m) return "kill";
  if (s.prd && (s.prd[4] & 1) && !(s.prd[4] & (1 << m))) return "straight ride cut";
  const a = s.tm[0], b = s.tm[m];
  const dSpace = b[0] - a[0], dChase = b[1] - a[1], dEdge = a[2] - b[2];
  const dOpen = 200 * (b[3] - a[3]);
  const gap = s.sc[m] - s.sc[0];
  const parts = { space: dSpace, chase: dChase, edge: dEdge, open: dOpen };
  let best = "rest", bv = 0;
  for (const [k, v] of Object.entries(parts)) if (v > bv) { bv = v; best = k; }
  if (bv < gap * 0.5 || bv < 10) return gap < 50 ? "tie" : "rest";
  return best;
}

function analyze(file) {
  const lines = readFileSync(file, "latin1").split("\n");
  const rides = [];
  let cur = null, lastD = null;
  const start = () => { cur = { t0: null, t1: null, turns: [] }; lastD = null; };
  start();
  for (const line of lines) {
    if (!line) continue;
    let o;
    try { o = JSON.parse(line); } catch { continue; }
    if (o.k === "reset") { if (cur.t0 !== null) rides.push(cur); start(); continue; }
    if (o.k === "d") {
      if (cur.t0 === null) cur.t0 = o.t;
      cur.t1 = o.t;
      lastD = o;
      continue;
    }
    if (o.k !== "turn" || cur.t0 === null) continue;
    const why = o.why || "";
    const reason = reasonOf(why);
    const t = { t: o.t, dir: o.dir, reason, why };
    if (reason === "look-ahead" && lastD && lastD.s && lastD.t >= o.t - 0.001) {
      const m = o.dir < 0 ? 1 : 2;
      t.gap = lastD.s.sc[m] - lastD.s.sc[0];
      t.term = winTerm(lastD, m);
      t.plan = lastD.s.pl;
      t.straightAlive = !(lastD.s.de && lastD.s.de[0] >= 0) && lastD.s.sc[0] > -1e8;
    }
    cur.turns.push(t);
  }
  if (cur.t0 !== null) rides.push(cur);
  for (const r of rides) {
    for (let i = 0; i < r.turns.length; i++) {
      const a = r.turns[i], b = r.turns[i + 1], p = r.turns[i - 1];
      a.rev05 = !!(b && b.dir === -a.dir && b.t - a.t <= 0.5);
      a.rev2 = !!(b && b.dir === -a.dir && b.t - a.t <= 2.0);
      a.after = b ? b.t - a.t : null;
      a.undo = !!(p && p.dir === -a.dir && a.t - p.t <= 0.5);
    }
  }
  return rides;
}

const all = { rides: 0, minutes: 0, turns: [] };
const perFile = [];
for (const f of files) {
  const rides = analyze(f);
  let min = 0, n = 0;
  for (const r of rides) {
    min += (r.t1 - r.t0) / 60;
    n += r.turns.length;
    all.turns.push(...r.turns.map(t => ({ ...t, file: f })));
  }
  all.rides += rides.length;
  all.minutes += min;
  perFile.push({ file: f, rides: rides.length, minutes: min, turns: n });
}

const pct = (a, b) => (b ? (100 * a / b).toFixed(1) : "-") + " %";
console.log(`rides ${all.rides}, minutes ${all.minutes.toFixed(1)}, turns ${all.turns.length}, turns per min ${(all.turns.length / all.minutes).toFixed(1)}`);
console.log(`reversed within 0.5 s ${pct(all.turns.filter(t => t.rev05).length, all.turns.length)}, within 2 s ${pct(all.turns.filter(t => t.rev2).length, all.turns.length)}`);
const groups = {};
for (const t of all.turns) (groups[t.reason] = groups[t.reason] || []).push(t);
console.log("\nreason                     turns   share   /min  rev0.5  rev2   undo0.5");
for (const [k, a] of Object.entries(groups).sort((x, y) => y[1].length - x[1].length)) {
  console.log(`${k.padEnd(26)} ${String(a.length).padStart(5)} ${pct(a.length, all.turns.length).padStart(8)} ${(a.length / all.minutes).toFixed(1).padStart(6)} ${pct(a.filter(t => t.rev05).length, a.length).padStart(7)} ${pct(a.filter(t => t.rev2).length, a.length).padStart(7)} ${pct(a.filter(t => t.undo).length, a.length).padStart(7)}`);
}
const la = (groups["look-ahead"] || []).filter(t => t.term);
if (la.length) {
  console.log("\nlook-ahead turns: the term that beats the straight move");
  const terms = {};
  for (const t of la) (terms[t.term] = terms[t.term] || []).push(t);
  console.log("term                       turns   share  rev0.5    rev2  gap p25/p50");
  for (const [k, a] of Object.entries(terms).sort((x, y) => y[1].length - x[1].length)) {
    const g = a.map(t => t.gap).sort((x, y) => x - y);
    const q = p => g.length ? Math.round(g[Math.floor(p * (g.length - 1))]) : "-";
    console.log(`${k.padEnd(26)} ${String(a.length).padStart(5)} ${pct(a.length, la.length).padStart(8)} ${pct(a.filter(t => t.rev05).length, a.length).padStart(7)} ${pct(a.filter(t => t.rev2).length, a.length).padStart(7)}  ${q(0.25)}/${q(0.5)}`);
  }
  const alive = la.filter(t => t.straightAlive);
  for (const lim of [25, 50, 100, 200]) console.log(`straight alive, gap < ${lim}: ${pct(alive.filter(t => t.gap < lim).length, alive.length)} of ${alive.length}`);
}
// What comes back: the reason of the turn that reverses a turn within 0.5 s.
const undo = {};
for (const t of all.turns) if (t.undo) undo[t.reason] = (undo[t.reason] || 0) + 1;
console.log("\nturns that reverse the turn before within 0.5 s, by reason:", JSON.stringify(undo));
if (byFile) for (const p of perFile) console.log(`${p.file}: rides ${p.rides}, turns/min ${(p.turns / p.minutes).toFixed(1)}`);
if (jsonOut) writeFileSync(jsonOut, JSON.stringify({ ...all, perFile }));
