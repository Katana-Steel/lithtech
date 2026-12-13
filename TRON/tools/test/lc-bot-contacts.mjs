#!/usr/bin/env node
// Lists each body contact between a rider and the player in game logs (LT_DEBUG_LIGHTCYCLE=1), and counts the rides
// with a contact.
// Usage: node TRON/tools/test/lc-bot-contacts.mjs [--list] label=game.log,game.log ...
// A ride starts at the line "LTCYCLE arena: grid of". For each contact the tool gives:
//   - who touches whom, head-on or not, and which cycle crashes in the next 3 lines;
//   - the last "ai" turn line of the rider (state, speed) and the last speed of the player;
//   - the last attack plan of the bot in the 60 lines before ("attack rider N: a kill in S s"), and an "attack hit"
//     or "attack missed" line in the 8 lines after the contact. N is the number of the plan target in the bot, not the
//     rider name.
import { readFileSync } from "node:fs";

const args = process.argv.slice(2);
const bList = args.includes("--list");
const sets = args.filter(a => a.includes("=")).map(a => { const [label, files] = a.split("="); return { label, files: files.split(",") }; });
if (!sets.length) { console.error("usage: lc-bot-contacts.mjs [--list] label=game.log,..."); process.exit(1); }

function contacts(file) {
  const lines = readFileSync(file, "latin1").split("\n");
  const rides = [];
  let ride = null, playerSpeed = null, attack = null;
  const aiLine = {};
  for (let i = 0; i < lines.length; ++i) {
    const s = lines[i];
    let m;
    if (s.includes("LTCYCLE arena: grid of")) { ride = { contacts: [] }; rides.push(ride); attack = null; continue; }
    if (!ride) continue;
    if ((m = s.match(/LTCYCLE speed Player (\d+)/))) playerSpeed = +m[1];
    if ((m = s.match(/LTCYCLE ai (\S+) turn \S+ \S+ -> \S+ at \((-?\d+) (-?\d+)\) state (\d+) .*speed (\d+)/))) aiLine[m[1]] = { x: +m[2], z: +m[3], state: +m[4], speed: +m[5] };
    if ((m = s.match(/LTCYCLE arena: attack rider (\d+): a kill in ([\d.]+) s/))) attack = { rider: +m[1], kill: +m[2], line: i };
    if (!(m = s.match(/LTCYCLE body of (\S+) touches (\S+)( head-on)?/))) continue;
    if (m[1] !== "Player" && m[2] !== "Player") continue;
    const rider = m[1] === "Player" ? m[2] : m[1];
    let crash = "none";
    for (let j = i + 1; j < Math.min(lines.length, i + 4); ++j) {
      const c = lines[j].match(/LTCYCLE crash (\S+) at \((-?\d+) (-?\d+) (-?\d+)\) t=([\d.]+)/);
      if (c) { crash = c[1] === "Player" ? "player" : (c[1] === rider ? "rider" : "other"); break; }
    }
    let result = null;
    for (let j = i + 1; j < Math.min(lines.length, i + 8) && !result; ++j) {
      const r = lines[j].match(/LTCYCLE arena: attack (hit|missed)/);
      if (r) result = r[1];
    }
    ride.contacts.push({ mover: m[1], other: m[2], headOn: !!m[3], crash, ai: aiLine[rider] || null, playerSpeed,
      attack: attack && i - attack.line <= 60 ? { ...attack, result } : null, line: i + 1 });
  }
  return rides;
}

for (const set of sets) {
  let nRides = 0, nWith = 0;
  const count = {};
  const add = k => { count[k] = (count[k] || 0) + 1; };
  for (const f of set.files) {
    const rides = contacts(f);
    nRides += rides.length;
    for (const ride of rides) {
      if (ride.contacts.length) ++nWith;
      for (const c of ride.contacts) {
        add(`${c.mover === "Player" ? "player body touches rider" : "rider body touches player"}${c.headOn ? " head-on" : ""}, crash ${c.crash}`);
        add(c.attack ? `kill plan before, then attack ${c.attack.result || "result none"}` : "no kill plan before");
        if (bList) console.log(`${f}:${c.line} ${c.mover} -> ${c.other}${c.headOn ? " head-on" : ""} crash ${c.crash}` +
          ` rider ${c.ai ? `state ${c.ai.state} speed ${c.ai.speed} at (${c.ai.x} ${c.ai.z})` : "?"} player speed ${c.playerSpeed}` +
          ` plan ${c.attack ? `rider ${c.attack.rider} in ${c.attack.kill} s ${c.attack.result || "open"}` : "none"}`);
      }
    }
  }
  console.log(`\n## ${set.label}: ${nWith} of ${nRides} rides with a rider-player contact`);
  for (const [k, v] of Object.entries(count).sort((a, b) => b[1] - a[1])) console.log(`- ${k}: ${v}`);
}
