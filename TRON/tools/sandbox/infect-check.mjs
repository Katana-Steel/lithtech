// Checks the game log of an infect scenario (TRON/tools/sandbox/infect-*.txt) and prints the clean and
// corrupt measures of each subroutine, then PASS or FAIL (exit code 0 or 1).
//   node TRON/tools/sandbox/infect-check.mjs weapons|defences|utilities <game.log>
// The game must run with LT_DEBUG_DAMAGE=1 and LT_DEBUG_UTILITY=1.
// The expected values are the Gold rows (Alpha for PranksterBit) at Normal difficulty of the retail SUBROUTINES.TXT.
import { readFileSync } from "node:fs";

const [group, logFile] = process.argv.slice(2);
if (!group || !logFile) {
  console.error("usage: infect-check.mjs weapons|defences|utilities <game.log>");
  process.exit(2);
}
const lines = readFileSync(logFile, "latin1").split(/\r?\n/);
const fails = [];
const near = (a, b, tol = 0.011) => a !== undefined && Math.abs(a - b) <= tol;
const mean = (v) => (v.length ? v.reduce((a, b) => a + b, 0) / v.length : undefined);
const fmt = (v, d = 2) => (v === undefined ? "-" : v.toFixed(d));
function check(ok, what) {
  if (!ok) fails.push(what);
  return ok ? "ok" : "FAIL";
}

// The phase of each line: the weapon in the hand and the state that the last infect or disinfect gave.
function phases(onLine) {
  let weapon = "";
  const corrupt = {};
  for (const l of lines) {
    let m;
    if ((m = l.match(/LTBOT \S+ start weapon (\S+)/))) weapon = m[1];
    if ((m = l.match(/LTSANDBOX (infect|disinfect) (\S+): done/))) corrupt[m[2].toLowerCase()] = m[1] === "infect";
    onLine(l, weapon, corrupt);
  }
}

function weapons() {
  // weapon: [subroutine, damage clean, damage corrupt, energy clean, energy corrupt, responsiveness clean, corrupt]
  const data = {
    Sequencer: ["sequencer", 2.5, 0.7, 0.2, 1.2, 1.3, 1.0],
    Cluster: ["cluster", 1.5, 0.75, 0.5, 1.2, 1.2, 1.0],
    LOL: ["lol", 1.5, 0.75, 0.5, 1.2],
    Suffusion: ["suffusion", 1.0, 0.5, 0.5, 1.2],
    BallLauncher: ["ball_launcher", 1.5, 0.75, 0.5, 1.2],
    DrunkenDims: ["drunken_dims", 1.0, 0.5, 0.5, 1.2],
    PranksterBit: ["prankster_bit", 1.2, 0.6, 0.0, 1.0], // Alpha
    EnergyClaw: ["energy_claw", 4.0, 2.0, 1.0, 2.0],
  };
  const m = {};
  const get = (w, s) => ((m[w] ??= {})[s] ??= { fire: [], energy: [], cost: [], hit: 0, resp: [], shots: 0 });
  // A continuous weapon uses energy each frame: its energy is the cost per second, not the energy per shot.
  const perShot = (r) => (r.cost.length ? mean(r.cost) : r.shots ? r.energy.reduce((a, b) => a + b, 0) / r.shots : undefined);
  phases((l, w, corrupt) => {
    if (!data[w]) return;
    const s = corrupt[data[w][0]] ? "corrupt" : "clean";
    const r = get(w, s);
    let x;
    if ((x = l.match(/LTFIRE damage=([\d.]+) version=(\d+) corrupt=(\d)/))) {
      r.fire.push(+x[1]);
      r.flag = +x[3];
      r.shots++;
    } else if ((x = l.match(/LTENERGY use=([\d.]+)/))) r.energy.push(+x[1]);
    else if ((x = l.match(/LTWPN continuous start weapon=\S+ cost=([\d.]+)\/s/))) r.cost.push(+x[1]);
    else if ((x = l.match(/LTDMG T\w+ <- Player type=\d+ dmg=([\d.]+)/))) r.hit += +x[1];
    else if ((x = l.match(/LTDISC responsiveness \S+ version=\d+ corrupt=\d x([\d.]+)/))) r.resp.push(+x[1]);
  });
  console.log("| Weapon | State | Damage mult. (fire msg) | Energy per shot (per s for EnergyClaw) | Damage on target per shot | Disc responsiveness | Check |");
  console.log("|---|---|---|---|---|---|---|");
  for (const [w, d] of Object.entries(data)) {
    const c = get(w, "clean"), k = get(w, "corrupt");
    for (const [s, r, dm, en, rs] of [["clean", c, d[1], d[3], d[5]], ["corrupt", k, d[2], d[4], d[6]]]) {
      const okDm = r.fire.length > 0 && r.fire.every((v) => near(v, dm));
      const okFlag = r.flag === (s === "corrupt" ? 1 : 0);
      const okResp = rs === undefined || (r.resp.length > 0 && r.resp.every((v) => near(v, rs)));
      const res = check(okDm && okFlag && okResp, `${w} ${s}: damage ${r.fire.join(",")} (want ${dm}), flag ${r.flag}, responsiveness ${r.resp.join(",")}`);
      console.log(`| ${w} | ${s} | ${r.fire.map((v) => fmt(v)).join(", ") || "-"} (data ${dm}) | ${fmt(perShot(r))} | ${r.shots ? fmt(r.hit / r.shots, 1) : "-"} | ${r.resp.map((v) => fmt(v)).join(", ") || "-"} | ${res} |`);
    }
    // The energy of a shot is base x (1 + EnergyUseMultiplier). A shot is one fire message.
    const ratio = perShot(k) / perShot(c);
    const want = (1 + d[4]) / (1 + d[3]);
    console.log(`| ${w} | corrupt/clean | | ratio ${fmt(ratio, 3)} (data ${fmt(want, 3)}) | ratio ${c.shots && k.shots && c.hit ? fmt((k.hit / k.shots) / (c.hit / c.shots), 3) : "-"} | | ${check(near(ratio, want, 0.03 * want), `${w} energy ratio ${ratio} want ${want}`)} |`);
  }
}

function defences() {
  // The server armour of each compile, and the damage that the armour lets through.
  console.log("| Step | Server armour % | Armour HUD | Damage before -> after |");
  console.log("|---|---|---|---|");
  let step = "start";
  const rows = [];
  let row = null;
  const push = () => { if (row) rows.push(row); };
  for (const l of lines) {
    let x;
    if ((x = l.match(/LTBOT (\S+) start (.*)/))) {
      if (/^(infect|disinfect|compile|install)/.test(x[2])) { push(); step = x[2]; row = { step, armor: [], hud: [], dmg: [] }; }
    } else if (row && (x = l.match(/LTCOMPILE armor=(\d+)/))) row.armor.push(+x[1]);
    else if (row && (x = l.match(/LTARMORHUD piece (\d+) have=(\d) corrupt=(\d)/))) row.hud.push(`piece ${x[1]} have ${x[2]} corrupt ${x[3]}`);
    else if (row && (x = l.match(/LTARMOR type=\d+ armor=(\d+) damage ([\d.]+) -> ([\d.]+)/))) row.dmg.push(`${x[2]} -> ${x[3]} (${x[1]}%)`);
  }
  push();
  for (const r of rows) console.log(`| ${r.step} | ${r.armor.join(", ") || "-"} | ${r.hud.join("; ") || "-"} | ${r.dmg.slice(0, 3).join("; ") || "-"} |`);
  // submask 10 + truncate_plate 20 + peripheral_seal 7 + support_safeguard 8 + base_damping 5 (Gold) = 50 %.
  // Corrupt submask and truncate_plate count half: 5 + 10 + 7 + 8 + 5 = 35 %.
  const clean = rows.find((r) => r.step === "compile" && r.armor.includes(50));
  const corrupt = rows.find((r) => r.step === "compile" && r.armor.includes(35));
  console.log(`\nclean compile 50 %: ${check(!!clean, "no compile with 50 %")}; corrupt compile 35 %: ${check(!!corrupt, "no compile with 35 %")}`);
  const hudCorrupt = rows.some((r) => r.hud.some((h) => /piece 0 have 1 corrupt 1/.test(h)));
  const hudClean = rows.some((r) => /^disinfect/.test(r.step) && r.hud.some((h) => /piece 0 have 1 corrupt 0/.test(h)));
  console.log(`HUD piece 0 corrupt after the infect: ${check(hudCorrupt, "HUD piece 0 not corrupt")}; clean after the disinfect: ${check(hudClean, "HUD piece 0 not clean again")}`);
  // The armour takes its percentage of each hit: after = before x (1 - armour).
  const hits = [...lines.join("\n").matchAll(/LTARMOR type=\d+ armor=(\d+) damage ([\d.]+) -> ([\d.]+)/g)].map((x) => [+x[1], +x[2], +x[3]]);
  const okHit = (a) => hits.some((h) => h[0] === a) && hits.filter((h) => h[0] === a).every((h) => near(h[2], h[1] * (1 - a / 100), 0.1));
  console.log(`hits through 50 %: ${check(okHit(50), "no correct hit through 50 %")}; hits through 35 %: ${check(okHit(35), "no correct hit through 35 %")}`);
}

function utilities() {
  // Each measure goes to the clean or corrupt column of its utility: the state that the last infect or disinfect gave.
  const m = {};
  const put = (name, corrupt, v) => ((m[name] ??= { clean: [], corrupt: [] })[corrupt ? "corrupt" : "clean"].push(v));
  const rises = { none: [], clean: [], corrupt: [] };
  let yamp = false;
  let jump = false;
  // A Corrode hit can come after the disinfect: it has the state of the shot that made it.
  let shotCorrode = false;
  phases((l, w, corrupt) => {
    let x;
    if (/LTBOT \S+ ok YAmp installed/.test(l)) yamp = true;
    if ((x = l.match(/LTBOT \S+ start (.*)/))) jump = /^press jump/.test(x[1]);
    if (jump && (x = l.match(/LTBOT \S+ ok rise (\d+)/))) rises[!yamp ? "none" : corrupt.yamp ? "corrupt" : "clean"].push(+x[1]);
    else if ((x = l.match(/LTFIRE .*megahurtz=([\d.]+) corrode=[\d.]+\/([\d.]+) primcharge=([\d.]+)/))) {
      put("MegaHurtz damage", corrupt.megahurtz, +x[1]);
      put("Corrode duration", corrupt.corrode, +x[2]);
      shotCorrode = !!corrupt.corrode;
      put("Primitive_charge damage", corrupt.primitive_charge, +x[3]);
    } else if ((x = l.match(/LTCORRODE damage=[\d.]+ duration=([\d.]+)/))) put("Corrode duration on the target", shotCorrode, +x[1]);
    else if ((x = l.match(/LTUTIL footstep stimulus scale ([\d.]+)/))) put("Fuzzy_signature AI sound scale", corrupt.fuzzy_signature, +x[1]);
    else if ((x = l.match(/LTUTIL footstep volume (\d+) -> (\d+)/))) put("Fuzzy_signature footstep volume ratio", corrupt.fuzzy_signature, +x[2] / +x[1]);
  });
  // [clean, corrupt, tolerance]: Gold values of SUBROUTINES.TXT. The footstep volume is an integer.
  const want = {
    "MegaHurtz damage": [1.6, 1.8],
    "Corrode duration": [15, 1],
    "Corrode duration on the target": [15, 1],
    "Primitive_charge damage": [2.0, 0.8],
    "Fuzzy_signature AI sound scale": [0.25, 0.625],
    "Fuzzy_signature footstep volume ratio": [0.25, 0.625, 0.02],
  };
  console.log("| Measure | Clean | Corrupt | Data clean / corrupt | Check |");
  console.log("|---|---|---|---|---|");
  for (const [k, [c, k2, tol]] of Object.entries(want)) {
    const r = m[k] ?? { clean: [], corrupt: [] };
    const ok = r.clean.length > 0 && r.corrupt.length > 0 && r.clean.every((v) => near(v, c, tol)) && r.corrupt.every((v) => near(v, k2, tol));
    const show = (v) => [...new Set(v.map((x) => fmt(x, 3)))].join(", ") || "-";
    console.log(`| ${k} | ${show(r.clean)} | ${show(r.corrupt)} | ${c} / ${k2} | ${check(ok, `${k}: clean ${r.clean} corrupt ${r.corrupt}`)} |`);
  }
  // The rise of a jump is v^2 / 2g. A corrupt YAmp gives half the extra speed, so its root is the mean of the two others.
  const [n, c, k] = [mean(rises.none), mean(rises.clean), mean(rises.corrupt)];
  const mid = (Math.sqrt(n) + Math.sqrt(c)) / 2;
  const okJump = n !== undefined && c !== undefined && k !== undefined && Math.abs(Math.sqrt(k) - mid) <= 0.03 * mid;
  console.log(`| YAmp jump rise (no YAmp / clean / corrupt) | ${fmt(n, 0)} / ${fmt(c, 0)} | ${fmt(k, 0)} | sqrt(corrupt) = ${fmt(mid, 2)} | ${check(okJump, `YAmp rises ${n} ${c} ${k}`)} (sqrt ${fmt(k === undefined ? undefined : Math.sqrt(k), 2)}) |`);
}

if (group === "weapons") weapons();
else if (group === "defences") defences();
else if (group === "utilities") utilities();
else {
  console.error("unknown group " + group);
  process.exit(2);
}
console.log(fails.length ? `\nFAIL\n- ${fails.join("\n- ")}` : "\nPASS");
process.exit(fails.length ? 1 : 0);
