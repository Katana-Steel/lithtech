// Draws a top-down map (SVG) of retail worlds from the player's game data. It writes outside the repository.
// Usage: node ltworld-map.mjs --out <dir> [--game <dir>] <world>... | --all
//        node ltworld-map.mjs --legend (prints the legend as JSON)
// A world is a short name (m02-03) or a world path. --all draws every RetailSinglePlayer world except the *cin worlds.
// It prints one JSON object per world: { id, map, size, bounds, heights, counts, markers, ... }, or { id, map: null, error }.
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { defaultGameDir, findRetailWorld, listRez, REZ_ORDER } from "./rez.mjs";
import { readWorld } from "./ltworld-read.mjs";

const SURF_SOLID = 1 << 0, SURF_NONEXISTENT = 1 << 1, SURF_INVISIBLE = 1 << 2, SURF_SKY = 1 << 4;
const FLOOR_MIN_NY = 0.7;
const WALL_MAX_NY = 0.3;
const MIN_FLOOR_AREA = 16 * 16;
const MIN_WALL_LENGTH = 32;
const MIN_WALL_HEIGHT = 40;
const MAX_BYTES = 400 * 1024;
// Below this count of visible floors, the map also draws the invisible solid floors of the physics data.
// A test on the floor support does not work as the trigger: in m05-03 it picks a big invisible slab over the level.
const MIN_VISIBLE_FLOORS = 200;
// A drawn floor holds a point if it is at most this far below or above the point. The output reports the share of
// AI volumes that a drawn floor holds, as a check of the map.
const SUPPORT_BELOW = 256, SUPPORT_ABOVE = 64;
// Floors and walls further than this above or below the AI volumes and the markers are decor, for example a backdrop slab.
// The margin is the height span of the AI volumes, from PLAY_HEIGHT_MARGIN_MIN to PLAY_HEIGHT_MARGIN. In a flat level
// such as m07-04 the coils 2000 units above and below the core then do not cover it.
const PLAY_HEIGHT_MARGIN = 2048, PLAY_HEIGHT_MARGIN_MIN = 512;
// Below this share of AI volumes on a physics floor, the map adds the up-facing triangles of the render data.
// It keeps them only if the share then rises.
const LOW_FLOOR_SUPPORT = 0.8;

// Floors are a teal ramp, light for low and dark for high. Each colour has contrast on white and on near-black.
const FLOOR_RAMP = ["#6cc9bf", "#61bcb3", "#55afa6", "#4aa29a", "#3f968e", "#348982", "#287c75", "#1d6f69"];
const WALL_COLOR = "#8a8f98";
const AI_VOLUME_COLOR = "#a77bca";
const LEGEND = {
  floor: { color: FLOOR_RAMP, label: "Sol praticable, du plus bas (clair) au plus haut (foncé)" },
  wall: { color: WALL_COLOR, label: "Murs" },
  aiVolume: { color: AI_VOLUME_COLOR, label: "Volumes de l'IA (AIVolume)" },
  start: { color: "#16a34a", shape: "triangle", tag: "D", label: "Départ du joueur (GameStartPoint)" },
  exit: { color: "#dc2626", shape: "square", tag: "S", label: "Sortie ou changement de niveau (ExitTrigger)" },
  switch: { color: "#d97706", shape: "diamond", tag: "I", label: "Interrupteur (SlidingSwitch, RotatingSwitch)" },
  archiveBin: { color: "#2563eb", shape: "circle", tag: "A", label: "Archive bin" },
  permission: { color: "#7c3aed", shape: "circle", tag: "P", label: "Archive bin avec un permission set" },
  ioNode: { color: "#db2777", shape: "circle", tag: "N", label: "I/O node (IONode)" },
  lightCycle: { color: "#ea580c", shape: "triangle", tag: "C", label: "Light cycle de l'IA (AILightCycle)" },
};

const args = process.argv.slice(2);
const opt = (name, def) => { const i = args.indexOf(name); if (i < 0) return def; const v = args[i + 1]; args.splice(i, 2); return v; };
const outDir = opt("--out");
const gameDir = opt("--game", defaultGameDir());
const all = args.includes("--all");

function retailWorldIds() {
  const ids = new Set();
  for (const name of REZ_ORDER) {
    let entries;
    try { entries = listRez(join(gameDir, name)); } catch { continue; }
    for (const e of entries) {
      const m = /^WORLDS\/RETAILSINGLEPLAYER\/(M\d\d-\d\d(CIN)?)\.DAT$/.exec(e.path);
      if (m) ids.add(m[1].toLowerCase());
    }
  }
  return [...ids].sort();
}

const props = (o) => Object.fromEntries(Object.entries(o.props).map(([k, p]) => [k, p.v]));

function polyArea2D(pts) {
  let a = 0;
  for (let i = 0; i < pts.length; i++) { const [x1, , z1] = pts[i], [x2, , z2] = pts[(i + 1) % pts.length]; a += x1 * z2 - x2 * z1; }
  return a / 2;
}

function drawableModels(w) {
  const skyNames = new Set(w.objects.filter((o) => o.cls === "SkyPointer").map((o) => props(o).SkyObjectName));
  return w.models.filter((m) => m.flags !== 2 || !(skyNames.has(m.name) || /sky|occluder|endlessfall|blocker/i.test(m.name)));
}

// A KeyFramer moves its world model so that the box centre goes to each key position (blind data, KeyData::Copy).
// Some worlds build the play area at run time from world models kept far away, for example the arenas of m11-01.
// For a world model outside the play heights, the map draws it also at the first and the last key positions that
// are inside the play heights: the end of an assemble path or the start of a disassemble path.
function readKeys(buf, entry) {
  let p = entry.at;
  const n = buf.readUInt32LE(p), keys = [];
  p += 4;
  for (let i = 0; i < n; i++) {
    const control = buf.readUInt16LE(p), soundLen = buf[p + 2], commandLen = buf[p + 3];
    p += 4;
    const f = Array.from({ length: 8 }, (_, k) => buf.readFloatLE(p + 4 * k));
    p += 32 + soundLen + commandLen + (control & 1 ? 12 : 0) + (control & 2 ? 12 : 0);
    keys.push({ pos: f.slice(0, 3), pitchYawRoll: f.slice(3, 6) });
  }
  if (p !== entry.at + entry.size) throw new Error(`key data of ${n} keys ends at ${p - entry.at}, the entry has ${entry.size} bytes`);
  return keys;
}

function keyframedPlacements(id, w, buf, [yLo, yHi]) {
  const byName = new Map(w.models.map((m) => [m.name, m]));
  const placements = new Map();
  let rotated = 0;
  for (const o of w.objects) {
    if (o.cls !== "KeyFramer" || o.props.KeyDataIndex === undefined) continue;
    const m = byName.get(o.props.ObjectName?.v);
    const entry = w.blind[Math.trunc(o.props.KeyDataIndex.v)];
    if (!m || !entry || (m.max[1] >= yLo && m.min[1] <= yHi)) continue;
    const keys = readKeys(buf, entry);
    if (!keys.length) continue;
    const centre = m.min.map((v, i) => (v + m.max[i]) / 2);
    for (const k of [keys[0], keys.at(-1)]) {
      if (k.pos[1] < yLo || k.pos[1] > yHi) continue;
      if (k.pitchYawRoll.some((a) => Math.abs(a) > 1e-4)) { rotated++; continue; }
      const off = k.pos.map((v, i) => v - centre[i]);
      const list = placements.get(m.name) ?? [];
      if (!list.some((q) => q.every((v, i) => Math.abs(v - off[i]) < 1))) list.push(off);
      placements.set(m.name, list);
    }
  }
  const n = [...placements.values()].reduce((a, l) => a + l.length, 0);
  if (n) console.error(`${id}: ${n} key positions of ${placements.size} keyframed world models drawn in the play heights`);
  if (rotated) console.error(`${id}: ${rotated} key positions with a rotation not drawn`);
  return placements;
}

// The polygon sources of the map: each drawable model, and each keyframed position of it.
function polygonSources(w, placements) {
  const out = [];
  for (const m of drawableModels(w)) {
    const i = w.models.indexOf(m);
    out.push({ key: `${i}`, m, points: m.points });
    for (const [k, o] of (placements.get(m.name) ?? []).entries()) out.push({ key: `${i}@${k}`, m, points: m.points.map((p) => p.map((v, c) => v + o[c])) });
  }
  return out;
}

const DRAWN_TEXTURE = /invisible|blocker|occluder|sky|\.spr$/i;

// The up-facing triangles of the render blocks, of the main world and of the drawable world models.
// The render vertices are split per section, so the map welds them by rounded position.
function renderFloors(w, placements, [yLo, yHi]) {
  const index = new Map(), points = [], floors = [];
  const weld = (x, y, z) => {
    const k = `${Math.round(x)},${Math.round(y)},${Math.round(z)}`;
    if (!index.has(k)) { index.set(k, points.length); points.push([x, y, z]); }
    return index.get(k);
  };
  const drawnNames = new Set(drawableModels(w).map((m) => m.name));
  const sets = [{ blocks: w.render.blocks, offsets: [[0, 0, 0]] }];
  for (const wm of w.render.worldModels) if (drawnNames.has(wm.name)) sets.push({ blocks: wm.blocks, offsets: [[0, 0, 0], ...(placements.get(wm.name) ?? [])] });
  for (const { blocks, offsets } of sets) for (const b of blocks) {
    let t = 0;
    for (const sec of b.sections) {
      const end = t + sec.tris;
      if (DRAWN_TEXTURE.test(sec.tex[0])) { t = end; continue; }
      for (; t < end; t++) {
        const ids = [0, 1, 2].map((c) => b.indices[t * 3 + c]);
        const ny = ids.reduce((a, k) => a + b.normals[k * 3 + 1], 0) / 3;
        if (ny <= FLOOR_MIN_NY) continue;
        for (const o of offsets) {
          const pts = ids.map((k) => [0, 1, 2].map((c) => b.positions[k * 3 + c] + o[c]));
          const y = (pts[0][1] + pts[1][1] + pts[2][1]) / 3;
          if (y < yLo || y > yHi) continue;
          const verts = pts.map((p) => weld(...p));
          if (new Set(verts).size < 3) continue;
          const area = Math.abs(polyArea2D(pts));
          if (area < 1) continue;
          const ys = pts.map((q) => q[1]);
          floors.push({ key: "render", verts, pts, y, area, yMin: Math.min(...ys), yMax: Math.max(...ys) });
        }
      }
    }
  }
  return { floors, points };
}

function drawnSolid(m, p, withInvisible) {
  const s = m.surfaces[p.surface];
  // The retail physics data keeps floors with SURF_NONEXISTENT and without SURF_SOLID, for example the light cycle
  // grids of m05-03 and the bridges of m09-02. The map draws them.
  if (!(s.flags & (SURF_SOLID | SURF_NONEXISTENT)) || s.flags & SURF_SKY) return false;
  if (!withInvisible && s.flags & SURF_INVISIBLE) return false;
  // Sprite textures are effects drawn on a surface, for example a pulsing crack or a noise floor.
  return !(withInvisible ? /blocker|occluder|sky|\.spr$/i : DRAWN_TEXTURE).test(m.textures[s.texture] ?? "");
}

// The frame of the map is the played area: the AI volume boxes, the markers near them, and the floors that hold an
// AI volume or a marker. Long decor (the rail of m04-01, the hull of m10-04) and far floors then do not shrink it.
// A marker further than FAR_MARKER_MIN, or 4 times the size of the AI volume box, from that box stays out of the frame,
// for example the start of m11-01 and of m07-04. The map draws it on the frame edge.
const FAR_MARKER_MIN = 8192, FAR_MARKER_SHARE = 4;
const FRAME_MARGIN_MIN = 512, FRAME_MARGIN_SHARE = 0.04;

function grow(box, x0, y0, x1 = x0, y1 = y0) {
  box.minX = Math.min(box.minX, x0); box.minY = Math.min(box.minY, y0); box.maxX = Math.max(box.maxX, x1); box.maxY = Math.max(box.maxY, y1);
}
const emptyBox = () => ({ minX: Infinity, minY: Infinity, maxX: -Infinity, maxY: -Infinity });
const boxDistance = (b, x, y) => Math.hypot(Math.max(b.minX - x, 0, x - b.maxX), Math.max(b.minY - y, 0, y - b.maxY));

// The box of the AI volumes, and a test for a point far from it.
function playCore(w) {
  const vols = w.objects.filter((o) => o.cls.startsWith("AIVolume") && o.props.Dims);
  const core = emptyBox();
  for (const o of vols) { const [x, , z] = o.props.Pos.v, [dx, , dz] = o.props.Dims.v; grow(core, x - dx, -z - dz, x + dx, -z + dz); }
  const reach = Math.max(FAR_MARKER_MIN, FAR_MARKER_SHARE * Math.max(core.maxX - core.minX, core.maxY - core.minY));
  return { vols, core, isFar: (x, y) => vols.length > 0 && boxDistance(core, x, y) > reach };
}

// The frame holds the floors connected to a held floor: a floor joins if its box touches the box of a joined floor
// (at most CONNECT_GAP away) and their heights are at most CONNECT_STEP apart. A room without an AI volume then stays
// whole, but floating decor around the level (the shards of m07-04) stays out. The frame stays inside the old
// frame: the AI volumes and the markers with a margin of max(4096, 25 %).
const CONNECT_GAP = 256, CONNECT_STEP = 256;
const FRAME_CAP_MIN = 4096, FRAME_CAP_SHARE = 0.25;

function frameBox(w, floors, markers) {
  const { vols, core, isFar } = playCore(w);
  const inFrame = markers.filter((m) => !isFar(m.x, m.y)), far = markers.filter((m) => isFar(m.x, m.y));
  const box = { ...core };
  for (const m of inFrame) grow(box, m.x, m.y);
  const held = [...vols.map((o) => o.props.Pos.v), ...inFrame.map((m) => [m.x, m.h, -m.y])];
  const boxes = floors.map((f) => {
    const b = emptyBox();
    for (const [x, , z] of f.pts) grow(b, x, -z);
    return b;
  });
  const seeds = floors.map((f, i) => i).filter((i) => held.some(([x, y, z]) => floors[i].yMax >= y - SUPPORT_BELOW && floors[i].yMin <= y + SUPPORT_ABOVE && insidePolygon(floors[i].pts, x, z)));
  for (const i of seeds) grow(box, boxes[i].minX, boxes[i].minY, boxes[i].maxX, boxes[i].maxY);
  if (!Number.isFinite(box.minX)) for (const b of boxes) grow(box, b.minX, b.minY, b.maxX, b.maxY);
  const reach = Math.max(FRAME_CAP_MIN, FRAME_CAP_SHARE * Math.max(box.maxX - box.minX, box.maxY - box.minY));
  const cap = { minX: box.minX - reach, minY: box.minY - reach, maxX: box.maxX + reach, maxY: box.maxY + reach };
  const cell = Math.max(256, Math.max(cap.maxX - cap.minX, cap.maxY - cap.minY) / 200);
  const cellsOf = (b, gap) => {
    const out = [];
    const i0 = Math.floor((Math.max(b.minX - gap, cap.minX) - cap.minX) / cell), i1 = Math.floor((Math.min(b.maxX + gap, cap.maxX) - cap.minX) / cell);
    const j0 = Math.floor((Math.max(b.minY - gap, cap.minY) - cap.minY) / cell), j1 = Math.floor((Math.min(b.maxY + gap, cap.maxY) - cap.minY) / cell);
    for (let j = j0; j <= j1; j++) for (let i = i0; i <= i1; i++) out.push(j * 100000 + i);
    return out;
  };
  const hash = new Map();
  boxes.forEach((b, i) => { for (const k of cellsOf(b, 0)) { if (!hash.has(k)) hash.set(k, []); hash.get(k).push(i); } });
  const joined = new Set(seeds), queue = [...seeds];
  while (queue.length) {
    const i = queue.pop(), bi = boxes[i], fi = floors[i];
    grow(box, Math.max(cap.minX, bi.minX), Math.max(cap.minY, bi.minY), Math.min(cap.maxX, bi.maxX), Math.min(cap.maxY, bi.maxY));
    for (const k of cellsOf(bi, CONNECT_GAP)) for (const j of hash.get(k) ?? []) {
      if (joined.has(j)) continue;
      const bj = boxes[j], fj = floors[j];
      if (bj.minX > bi.maxX + CONNECT_GAP || bj.maxX < bi.minX - CONNECT_GAP || bj.minY > bi.maxY + CONNECT_GAP || bj.maxY < bi.minY - CONNECT_GAP) continue;
      if (fj.yMin > fi.yMax + CONNECT_STEP || fj.yMax < fi.yMin - CONNECT_STEP) continue;
      joined.add(j); queue.push(j);
    }
  }
  // One pass, not repeated: a floor that the frame cuts (margin included) extends the frame. A repeated pass would
  // chain through the floating decor of m07-04.
  const m = Math.max(FRAME_MARGIN_MIN, FRAME_MARGIN_SHARE * Math.max(box.maxX - box.minX, box.maxY - box.minY));
  const test = { minX: box.minX - m, minY: box.minY - m, maxX: box.maxX + m, maxY: box.maxY + m };
  for (const b of boxes) {
    if (b.maxX <= test.minX || b.minX >= test.maxX || b.maxY <= test.minY || b.minY >= test.maxY) continue;
    grow(box, Math.max(cap.minX, b.minX), Math.max(cap.minY, b.minY), Math.min(cap.maxX, b.maxX), Math.min(cap.maxY, b.maxY));
  }
  const margin = Math.max(FRAME_MARGIN_MIN, FRAME_MARGIN_SHARE * Math.max(box.maxX - box.minX, box.maxY - box.minY));
  return { minX: box.minX - margin, minY: box.minY - margin, maxX: box.maxX + margin, maxY: box.maxY + margin, far };
}

function playHeights(w) {
  const { vols, isFar } = playCore(w);
  const ys = w.objects.filter((o) => (o.cls.startsWith("AIVolume") || markerKind(o)) && o.props.Pos && !isFar(o.props.Pos.v[0], -o.props.Pos.v[2])).map((o) => o.props.Pos.v[1]);
  if (!ys.length) return [-Infinity, Infinity];
  const volYs = vols.map((o) => o.props.Pos.v[1]);
  const spread = volYs.length ? Math.max(...volYs) - Math.min(...volYs) : PLAY_HEIGHT_MARGIN;
  const margin = Math.min(PLAY_HEIGHT_MARGIN, Math.max(PLAY_HEIGHT_MARGIN_MIN, spread));
  return [Math.min(...ys) - margin, Math.max(...ys) + margin];
}

function collectGeometry(sources, [yLo, yHi], withInvisible) {
  const floors = [], walls = [];
  for (const { key, m, points } of sources) {
    for (const p of m.polies) {
      if (p.verts.length < 3 || !drawnSolid(m, p, withInvisible)) continue;
      const ny = m.planes[p.plane][1];
      const pts = p.verts.map((i) => points[i]);
      if (ny > FLOOR_MIN_NY) {
        const area = Math.abs(polyArea2D(pts));
        if (area < MIN_FLOOR_AREA) continue;
        const y = pts.reduce((s, q) => s + q[1], 0) / pts.length;
        if (y < yLo || y > yHi) continue;
        const ys = pts.map((q) => q[1]);
        floors.push({ key, verts: p.verts, pts, y, area, yMin: Math.min(...ys), yMax: Math.max(...ys) });
      } else if (Math.abs(ny) < WALL_MAX_NY) {
        const ys = pts.map((q) => q[1]);
        if (Math.max(...ys) - Math.min(...ys) < MIN_WALL_HEIGHT || Math.max(...ys) < yLo || Math.min(...ys) > yHi) continue;
        walls.push({ pts, yMin: Math.min(...ys), yMax: Math.max(...ys) });
      }
    }
  }
  return { floors, walls };
}

// Height bands from the area-weighted quantiles of the floor heights.
function heightBands(floors, n) {
  const sorted = [...floors].sort((a, b) => a.y - b.y);
  const total = sorted.reduce((s, f) => s + f.area, 0);
  const cuts = [];
  let acc = 0, k = 1;
  for (const f of sorted) {
    acc += f.area;
    while (k < n && acc >= (total * k) / n) { cuts.push(f.y); k++; }
  }
  const uniq = [...new Set(cuts.map((c) => Math.round(c)))];
  const lo = sorted.length ? Math.round(sorted[0].y) : 0, hi = sorted.length ? Math.round(sorted.at(-1).y) : 0;
  const edges = [lo, ...uniq.filter((c) => c > lo && c < hi), hi];
  return edges;
}

const bandOf = (edges, y) => { let b = 0; while (b < edges.length - 2 && y >= edges[b + 1]) b++; return b; };

// The union of polygons that share point indices: opposite edges cancel, the others chain into loops.
// With the nonzero fill rule the loops fill exactly the union, also where T-junctions leave edges inside.
function unionLoops(polys, points) {
  const edges = new Map();
  const add = (a, b) => {
    const rev = `${b},${a}`;
    if (edges.has(rev)) { const n = edges.get(rev) - 1; if (n) edges.set(rev, n); else edges.delete(rev); return; }
    const k = `${a},${b}`;
    edges.set(k, (edges.get(k) ?? 0) + 1);
  };
  for (const p of polys) for (let i = 0; i < p.length; i++) add(p[i], p[(i + 1) % p.length]);
  const out = new Map();
  for (const [k, n] of edges) {
    const [a, b] = k.split(",").map(Number);
    for (let i = 0; i < n; i++) { if (!out.has(a)) out.set(a, []); out.get(a).push(b); }
  }
  const loops = [];
  for (const start of [...out.keys()]) {
    while (out.get(start)?.length) {
      const loop = [start];
      let cur = out.get(start).pop();
      while (cur !== start) {
        loop.push(cur);
        const nx = out.get(cur);
        if (!nx?.length) break;
        cur = nx.pop();
      }
      loops.push(loop.map((i) => points[i]));
    }
  }
  return loops;
}

function simplifyLoop(pts) {
  const q = [];
  for (const [x, , z] of pts) {
    const p = [Math.round(x), Math.round(-z)];
    if (!q.length || q.at(-1)[0] !== p[0] || q.at(-1)[1] !== p[1]) q.push(p);
  }
  while (q.length > 1 && q[0][0] === q.at(-1)[0] && q[0][1] === q.at(-1)[1]) q.pop();
  let changed = true;
  while (changed && q.length > 2) {
    changed = false;
    for (let i = 0; i < q.length && q.length > 2; i++) {
      const a = q[(i + q.length - 1) % q.length], b = q[i], c = q[(i + 1) % q.length];
      const cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]);
      if (Math.abs(cross) <= 0.5 * Math.hypot(c[0] - a[0], c[1] - a[1])) { q.splice(i, 1); changed = true; i--; }
    }
  }
  return q.length >= 3 ? q : null;
}

function pathData(loops) {
  let d = "";
  for (const q of loops) {
    d += `M${q[0][0]} ${q[0][1]}`;
    for (let i = 1; i < q.length; i++) {
      const dx = q[i][0] - q[i - 1][0], dy = q[i][1] - q[i - 1][1];
      d += dx === 0 ? `v${dy}` : dy === 0 ? `h${dx}` : `l${dx} ${dy}`;
    }
    d += "z";
  }
  return d;
}

// A grid of the floor heights in the frame. A wall is drawn only where it stands on a floor or hangs down to one, at
// most WALL_FLOOR_GAP above the floor, in the cell of the wall or a cell next to it. This drops the walls of the
// hull and of a funnel that pass far above or far around the played floors.
const WALL_FLOOR_GAP = 64;

function floorGrid(floors, frame, cell) {
  const nx = Math.ceil((frame.maxX - frame.minX) / cell) + 1, ny = Math.ceil((frame.maxY - frame.minY) / cell) + 1;
  const cells = new Map();
  const mark = (i, j, f) => {
    if (i < 0 || j < 0 || i >= nx || j >= ny) return;
    const k = j * nx + i, list = cells.get(k);
    if (!list) cells.set(k, [[f.yMin, f.yMax]]);
    else if (!list.some((q) => q[0] <= f.yMin + 16 && q[1] >= f.yMax - 16)) list.push([f.yMin, f.yMax]);
  };
  for (const f of floors) {
    let x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
    for (const [x, , z] of f.pts) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, -z); y1 = Math.max(y1, -z); }
    if (x1 < frame.minX || x0 > frame.maxX || y1 < frame.minY || y0 > frame.maxY) continue;
    const i0 = Math.floor((x0 - frame.minX) / cell), i1 = Math.floor((x1 - frame.minX) / cell);
    const j0 = Math.floor((y0 - frame.minY) / cell), j1 = Math.floor((y1 - frame.minY) / cell);
    let any = false;
    for (let j = Math.max(0, j0); j <= Math.min(ny - 1, j1); j++) for (let i = Math.max(0, i0); i <= Math.min(nx - 1, i1); i++) {
      if (insidePolygon(f.pts, frame.minX + (i + 0.5) * cell, -(frame.minY + (j + 0.5) * cell))) { mark(i, j, f); any = true; }
    }
    if (!any) mark(Math.floor(((x0 + x1) / 2 - frame.minX) / cell), Math.floor(((y0 + y1) / 2 - frame.minY) / cell), f);
  }
  const standsOnFloor = (x, y, yMin, yMax) => {
    const i = Math.floor((x - frame.minX) / cell), j = Math.floor((y - frame.minY) / cell);
    for (let dj = -1; dj <= 1; dj++) for (let di = -1; di <= 1; di++) {
      const list = cells.get((j + dj) * nx + i + di);
      if (i + di >= 0 && i + di < nx && list?.some(([lo, hi]) => hi >= yMin - WALL_FLOOR_GAP && lo <= yMax)) return true;
    }
    return false;
  };
  const hasFloor = (x, y) => cells.has(Math.floor((y - frame.minY) / cell) * nx + Math.floor((x - frame.minX) / cell));
  return { standsOnFloor, hasFloor, cell };
}

// Liang-Barsky: the part of the segment inside the frame, or null.
function clipToFrame([ax, ay], [bx, by], f) {
  let t0 = 0, t1 = 1;
  const dx = bx - ax, dy = by - ay;
  for (const [p, q] of [[-dx, ax - f.minX], [dx, f.maxX - ax], [-dy, ay - f.minY], [dy, f.maxY - ay]]) {
    if (p === 0) { if (q < 0) return null; continue; }
    const t = q / p;
    if (p < 0) { if (t > t1) return null; t0 = Math.max(t0, t); } else { if (t < t0) return null; t1 = Math.min(t1, t); }
  }
  return [[ax + t0 * dx, ay + t0 * dy], [ax + t1 * dx, ay + t1 * dy]];
}

// Walls become 2D segments, clipped to the frame and to the floor grid. Segments on one line merge into intervals.
// The line key rounds the offset to the merge tolerance (about one pixel), so the two faces of a thin wall merge.
function wallSegments(walls, minLength, tolerance, frame, grid) {
  const lines = new Map();
  const add = (a, b) => {
    let ang = Math.atan2(b[1] - a[1], b[0] - a[0]);
    if (ang < 0) ang += Math.PI;
    if (ang >= Math.PI) ang -= Math.PI;
    const ux = Math.cos(ang), uy = Math.sin(ang);
    const off = -uy * a[0] + ux * a[1];
    const qOff = Math.round(off / tolerance);
    const key = `${Math.round(ang * 180)},${qOff}`;
    let t0 = ux * a[0] + uy * a[1], t1 = ux * b[0] + uy * b[1];
    if (t0 > t1) [t0, t1] = [t1, t0];
    if (!lines.has(key)) lines.set(key, { ux, uy, off: qOff * tolerance, iv: [] });
    lines.get(key).iv.push([t0, t1]);
  };
  for (const { pts, yMin, yMax } of walls) {
    const xs = pts.map((p) => [p[0], -p[2]]);
    let best = null, len = 0;
    for (let i = 0; i < xs.length; i++) for (let j = i + 1; j < xs.length; j++) {
      const l = Math.hypot(xs[j][0] - xs[i][0], xs[j][1] - xs[i][1]);
      if (l > len) { len = l; best = [xs[i], xs[j]]; }
    }
    if (len < minLength) continue;
    const clipped = clipToFrame(best[0], best[1], frame);
    if (!clipped) continue;
    const [a, b] = clipped;
    const l = Math.hypot(b[0] - a[0], b[1] - a[1]);
    const n = Math.max(1, Math.ceil(l / (grid.cell / 2)));
    let runStart = null;
    for (let k = 0; k <= n; k++) {
      const t = k / n, x = a[0] + t * (b[0] - a[0]), y = a[1] + t * (b[1] - a[1]);
      const on = grid.standsOnFloor(x, y, yMin, yMax);
      if (on && runStart === null) runStart = t;
      if ((!on || k === n) && runStart !== null) {
        const tEnd = on ? t : (k - 1) / n;
        if ((tEnd - runStart) * l >= minLength) add([a[0] + runStart * (b[0] - a[0]), a[1] + runStart * (b[1] - a[1])], [a[0] + tEnd * (b[0] - a[0]), a[1] + tEnd * (b[1] - a[1])]);
        runStart = null;
      }
    }
  }
  const segs = [];
  for (const { ux, uy, off, iv } of lines.values()) {
    iv.sort((p, q) => p[0] - q[0]);
    let cur = null;
    const flush = () => { if (cur && cur[1] - cur[0] >= minLength) segs.push([cur[0] * ux - off * uy, cur[0] * uy + off * ux, cur[1] * ux - off * uy, cur[1] * uy + off * ux].map(Math.round)); };
    for (const s of iv) {
      if (cur && s[0] <= cur[1] + tolerance) cur[1] = Math.max(cur[1], s[1]);
      else { flush(); cur = [...s]; }
    }
    flush();
  }
  return segs;
}

function markerKind(o) {
  const v = (k) => o.props[k]?.v;
  if (o.cls === "GameStartPoint") return "start";
  if (o.cls === "ExitTrigger" || v("TriggerType") === "Exit Trigger") return "exit";
  if ((o.cls === "SlidingSwitch" || o.cls === "RotatingSwitch") && v("PlayerActivate")) return "switch";
  if (o.cls === "ArchiveBin") return [1, 2, 3, 4, 5, 6].some((i) => v(`Type${i}`) === "Permission Set") ? "permission" : "archiveBin";
  if (o.cls === "IONode") return "ioNode";
  if (o.cls === "AILightCycle") return "lightCycle";
  return null;
}

function markersOf(w) {
  const out = [], n = {};
  for (const o of w.objects) {
    const kind = markerKind(o);
    if (!kind || !o.props.Pos) continue;
    const p = props(o);
    n[kind] = (n[kind] ?? 0) + 1;
    out.push({ kind, tag: `${LEGEND[kind].tag}${n[kind]}`, x: Math.round(p.Pos[0]), y: Math.round(-p.Pos[2]), h: Math.round(p.Pos[1]), label: p.Name });
  }
  return out;
}

function insidePolygon(pts, x, z) {
  let inside = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [xi, , zi] = pts[i], [xj, , zj] = pts[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}

const hasFloorUnder = (floors, [x, y, z]) =>
  floors.some((f) => f.yMax >= y - SUPPORT_BELOW && f.yMin <= y + SUPPORT_ABOVE && insidePolygon(f.pts, x, z));

// The AI volume centres and the player start: the points that must stand on a drawn floor.
function supportPoints(w) {
  return w.objects.filter((o) => (o.cls.startsWith("AIVolume") && o.props.Dims) || o.cls === "GameStartPoint").map((o) => ({ start: o.cls === "GameStartPoint", p: o.props.Pos.v }));
}

function floorSupport(floors, points) {
  const vols = points.filter((q) => !q.start);
  const held = vols.filter((q) => hasFloorUnder(floors, q.p)).length;
  const start = points.find((q) => q.start);
  return { share: vols.length ? held / vols.length : 1, held, volumes: vols.length, startOnFloor: start ? hasFloorUnder(floors, start.p) : null };
}

function aiVolumes(w) {
  return w.objects.filter((o) => o.cls.startsWith("AIVolume") && o.props.Dims).map((o) => {
    const p = props(o);
    return [Math.round(p.Pos[0] - p.Dims[0]), Math.round(-p.Pos[2] - p.Dims[2]), Math.round(2 * p.Dims[0]), Math.round(2 * p.Dims[2])];
  });
}

const esc = (s) => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");

function markerShape(m, r) {
  const { color, shape } = LEGEND[m.kind];
  const a = `fill="${color}" stroke="#ffffff" stroke-width="${r / 4}"`;
  const t = `<title>${esc(`${m.tag} ${m.kind} ${m.label} (y ${m.h})`)}</title>`;
  let shapeSvg;
  if (shape === "square") shapeSvg = `<rect x="${m.x - r}" y="${m.y - r}" width="${2 * r}" height="${2 * r}" ${a}>${t}</rect>`;
  else if (shape === "diamond") shapeSvg = `<path d="M${m.x} ${m.y - r}l${r} ${r}l${-r} ${r}l${-r} ${-r}z" ${a}>${t}</path>`;
  else if (shape === "triangle") shapeSvg = `<path d="M${m.x} ${m.y - r}l${r} ${2 * r}h${-2 * r}z" ${a}>${t}</path>`;
  else shapeSvg = `<circle cx="${m.x}" cy="${m.y}" r="${r}" ${a}>${t}</circle>`;
  const d = m.pointer && Math.hypot(...m.pointer);
  const pointer = d ? `<path fill="none" stroke="${color}" stroke-width="${r / 3}" stroke-dasharray="${r / 2}" d="M${m.x} ${m.y}l${Math.round((m.pointer[0] / d) * r * 4)} ${Math.round((m.pointer[1] / d) * r * 4)}"/>` : "";
  return `${pointer}${shapeSvg}<text x="${m.x + r * 1.3}" y="${m.y + r * 0.5}">${m.tag}</text>`;
}

// A marker outside the frame is drawn on the frame edge, with a line that points to its real position.
function pinToView(m, f) {
  if (!f.far.includes(m)) return m;
  const x = Math.min(Math.max(m.x, f.minX), f.maxX), y = Math.min(Math.max(m.y, f.minY), f.maxY);
  return { ...m, x, y, pointer: [m.x - x, m.y - y], label: `${m.label}, hors cadre à ${Math.round(Math.hypot(m.x - x, m.y - y))} unités` };
}

function niceScale(span) {
  const target = span / 5;
  const pow = 10 ** Math.floor(Math.log10(target));
  for (const k of [5, 2, 1]) if (k * pow <= target) return k * pow;
  return pow;
}

function render(id, w, buf, opts) {
  const points = supportPoints(w);
  const heights = playHeights(w);
  const placements = keyframedPlacements(id, w, buf, heights);
  const sources = polygonSources(w, placements);
  let geometry = collectGeometry(sources, heights, false);
  const invisibleFloors = geometry.floors.length < MIN_VISIBLE_FLOORS;
  if (invisibleFloors) {
    console.error(`${id}: ${geometry.floors.length} visible floors, the map also draws the invisible solid floors`);
    geometry = collectGeometry(sources, heights, true);
  }
  const { walls } = geometry;
  let floors = geometry.floors;
  // If no drawn floor holds the start, the map adds the invisible solid floors that hold it (the start pad of m11-01).
  const startPoint = points.find((q) => q.start);
  if (!invisibleFloors && startPoint && !hasFloorUnder(floors, startPoint.p)) {
    const under = collectGeometry(sources, heights, true).floors.filter((f) => hasFloorUnder([f], startPoint.p));
    if (under.length) { console.error(`${id}: no visible floor holds the start, the map adds ${under.length} invisible floors under it`); floors = [...floors, ...under]; }
  }
  let support = floorSupport(floors, points);
  const physicsSupport = support;
  let renderFloorCount = 0, renderPoints = [];
  if (support.share < LOW_FLOOR_SUPPORT) {
    const extra = renderFloors(w, placements, heights);
    const withRender = floorSupport([...floors, ...extra.floors], points);
    const keep = withRender.share > support.share;
    console.error(`${id}: physics floors hold ${support.held}/${support.volumes} AI volumes, with ${extra.floors.length} render triangles ${withRender.held}/${withRender.volumes}: ${keep ? "the map adds the render floors" : "the map keeps the physics floors only"}`);
    if (keep) { floors = [...floors, ...extra.floors]; support = withRender; renderFloorCount = extra.floors.length; renderPoints = extra.points; }
  }
  const edges = heightBands(floors, FLOOR_RAMP.length);
  const nBands = Math.max(1, edges.length - 1);
  const byBand = Array.from({ length: nBands }, () => new Map());
  for (const f of floors) {
    const b = bandOf(edges, f.y);
    if (!byBand[b].has(f.key)) byBand[b].set(f.key, []);
    byBand[b].get(f.key).push(f.verts);
  }
  const sourcePoints = new Map(sources.map((s) => [s.key, s.points]));
  sourcePoints.set("render", renderPoints);
  const modelPoints = (key) => sourcePoints.get(key);
  const markers = markersOf(w);
  const frame = frameBox(w, floors, markers);
  const { minX, minY, maxX, maxY } = frame;
  const span = Math.max(maxX - minX, maxY - minY);
  const pad = Math.round(span * 0.03);
  const view = { minX: minX - pad, minY: minY - pad, maxX: maxX + pad, maxY: maxY + pad };
  const loopInView = (q) => q.some(([x, y]) => x >= view.minX && x <= view.maxX && y >= view.minY && y <= view.maxY) ||
    (Math.min(...q.map((p) => p[0])) < view.maxX && Math.max(...q.map((p) => p[0])) > view.minX && Math.min(...q.map((p) => p[1])) < view.maxY && Math.max(...q.map((p) => p[1])) > view.minY);
  const bandPaths = byBand.map((models) => {
    const loops = [];
    for (const [key, polys] of models) for (const l of unionLoops(polys, modelPoints(key))) { const q = simplifyLoop(l); if (q && loopInView(q)) loops.push(q); }
    return pathData(loops);
  });
  if (frame.far.length) console.error(`${id}: ${frame.far.map((m) => m.tag).join(", ")} far from the AI volumes, drawn on the frame edge`);
  const scaleLen = niceScale(maxX - minX);
  const vb = [Math.floor(minX - pad), Math.floor(minY - pad), Math.ceil(maxX - minX + 2 * pad), Math.ceil(maxY - minY + 2 * pad + span * 0.06)];
  const sw = Math.max(2, Math.round(span / 900));
  // One pixel of the 1200-pixel-wide image, in world units.
  const pixel = (view.maxX - view.minX) / 1200;
  const grid = floorGrid(floors, view, Math.max(64, span / 400));
  // The share of each frame edge that crosses a floor: a high share means the frame cuts a room.
  const edgeShare = (pts) => Math.round((100 * pts.filter(([x, y]) => grid.hasFloor(x, y)).length) / pts.length) / 100;
  const along = (n, f) => Array.from({ length: n + 1 }, (_, k) => f(k / n));
  const frameEdgeFloor = {
    west: edgeShare(along(100, (t) => [minX, minY + t * (maxY - minY)])), east: edgeShare(along(100, (t) => [maxX, minY + t * (maxY - minY)])),
    north: edgeShare(along(100, (t) => [minX + t * (maxX - minX), minY])), south: edgeShare(along(100, (t) => [minX + t * (maxX - minX), maxY])),
  };
  const segs = wallSegments(walls, Math.max(opts.minWall, opts.minWallPixels * pixel), Math.max(4, pixel), view, grid);
  const wallD = segs.map(([x1, y1, x2, y2]) => `M${x1} ${y1}l${x2 - x1} ${y2 - y1}`).join("");
  const vols = aiVolumes(w);
  const r = Math.max(8, Math.round(span / 140));
  const sy = vb[1] + vb[3] - Math.round(span * 0.03), sx = vb[0] + pad;
  const fs = Math.round(span / 60);
  const svg = [
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="${vb.join(" ")}" width="1200" height="${Math.round((1200 * vb[3]) / vb[2])}">`,
    `<title>${esc(id)}</title>`,
    `<g stroke="none" fill-rule="nonzero">`,
    ...bandPaths.map((d, i) => (d ? `<path fill="${FLOOR_RAMP[Math.min(i, FLOOR_RAMP.length - 1)]}" d="${d}"/>` : "")),
    `</g>`,
    opts.aiVolumes ? `<g fill="none" stroke="${AI_VOLUME_COLOR}" stroke-width="${sw / 2}" stroke-opacity="0.8">${vols.map((v) => `<rect x="${v[0]}" y="${v[1]}" width="${v[2]}" height="${v[3]}"/>`).join("")}</g>` : "",
    `<path fill="none" stroke="${WALL_COLOR}" stroke-width="${sw}" stroke-linecap="round" d="${wallD}"/>`,
    `<g font-family="sans-serif" font-weight="bold" font-size="${Math.round(r * 1.5)}" fill="#1f2937" stroke="#ffffff" stroke-width="${r / 3}" paint-order="stroke">${markers.map((m) => markerShape(pinToView(m, frame), r)).join("")}</g>`,
    `<g fill="${WALL_COLOR}" stroke="${WALL_COLOR}" font-family="sans-serif" font-size="${fs}"><path stroke-width="${sw * 2}" fill="none" d="M${sx} ${sy - fs / 2}v${fs / 2}h${scaleLen}v${-fs / 2}"/><text stroke="none" x="${sx + scaleLen + fs / 2}" y="${sy}">${scaleLen} unités</text></g>`,
    `</svg>`,
  ].join("\n");
  return { svg, frameEdgeFloor, invisibleFloors, support, physicsSupport, renderFloorCount, placed: sources.length - drawableModels(w).length, edges, segs: segs.length, floors: floors.length, vols: vols.length, markers, bounds: { minX: Math.round(minX), maxX: Math.round(maxX), minZ: Math.round(-maxY), maxZ: Math.round(-minY), minY: edges[0], maxY: edges.at(-1) }, scaleLen };
}

function mapWorld(id) {
  const found = findRetailWorld(gameDir, id);
  if (!found) throw new Error(`${id}: not found in ${gameDir}`);
  const w = readWorld(found.data, { renderGeometry: true });
  const bad = w.sections.filter((s) => !s.ok);
  if (bad.length) throw new Error(`${id}: sections out of place: ${bad.map((s) => s.name).join(", ")}`);
  const tries = [{ minWall: MIN_WALL_LENGTH, minWallPixels: 2, aiVolumes: true }, { minWall: MIN_WALL_LENGTH * 2, minWallPixels: 4, aiVolumes: true }, { minWall: MIN_WALL_LENGTH * 4, minWallPixels: 8, aiVolumes: true }, { minWall: MIN_WALL_LENGTH * 4, minWallPixels: 8, aiVolumes: false }];
  let res, used;
  for (const t of tries) {
    res = render(id, w, found.data, t);
    used = t;
    if (Buffer.byteLength(res.svg) <= MAX_BYTES) break;
    console.error(`${id}: ${Buffer.byteLength(res.svg)} bytes with walls of ${t.minWall} or more${t.aiVolumes ? "" : " and no AI volume"}, over ${MAX_BYTES}`);
  }
  if (used !== tries[0]) console.error(`${id}: map drawn with walls of ${used.minWall} or more${used.aiVolumes ? "" : " and no AI volume"} to fit the size limit`);
  const file = `${id}.svg`;
  writeFileSync(join(outDir, file), res.svg);
  const counts = {};
  for (const m of res.markers) counts[m.kind] = (counts[m.kind] ?? 0) + 1;
  return {
    id, map: file, source: found.file.split("/").pop(), size: Buffer.byteLength(res.svg), bounds: res.bounds, heights: res.edges,
    scaleBar: res.scaleLen, invisibleFloors: res.invisibleFloors, floorSupport: { ...res.support, share: Math.round(res.support.share * 100) / 100 }, physicsFloorShare: Math.round(res.physicsSupport.share * 100) / 100, renderFloorTriangles: res.renderFloorCount, keyframedPlacements: res.placed, frameEdgeFloor: res.frameEdgeFloor, wallMinLength: used.minWall, aiVolumes: used.aiVolumes ? res.vols : 0, floorPolygons: res.floors, wallSegments: res.segs, counts,
    markers: res.markers.map(({ kind, tag, label, x, y, h }) => ({ tag, kind, label, x, z: -y, y: h })),
  };
}

if (args.includes("--legend")) { console.log(JSON.stringify(LEGEND)); process.exit(0); }
if (!outDir) { console.error("usage: node ltworld-map.mjs --out <dir> [--game <dir>] <world>... | --all"); process.exit(2); }
mkdirSync(outDir, { recursive: true });
const ids = all ? retailWorldIds().filter((id) => !id.endsWith("cin")) : args;
let failed = 0;
for (const id of ids) {
  try { console.log(JSON.stringify(mapWorld(id))); }
  catch (e) { failed++; console.log(JSON.stringify({ id, map: null, error: e.message })); }
}
process.exit(failed ? 1 : 0);
