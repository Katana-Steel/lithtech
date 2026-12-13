// Builds a LithTech Jupiter world file (version 85) from a JSON description, for a test sandbox.
// Usage: node ltworld-build.mjs <description.json> <out.dat>
//
// The description holds only our own content. Textures are retail names that the game
// loads from the player's data at run time. The file has:
// - one convex room (an axis-aligned box seen from inside), as the PhysicsBSP world model;
// - optional blocks inside the room ("blocks": [{ "min", "max" }]): solid boxes in the PhysicsBSP, or, with
//   "worldModel": "<name>", a separate world model and a WorldModel object of that name (a crate that does not move);
//   "object": { "class", "props" } gives that object another class and more properties. A SlidingDoor must set
//   "AWMType": ["longint", 1], a hidden property that DEdit writes: without it, the door does not move;
// - render data: one render block, Gouraud sections with vertex colors (no lightmap);
// - a light grid of one cell, no blind data, no blockers, no vis data;
// - the objects of the description (class, properties).
import { readFileSync, writeFileSync } from "node:fs";

const WIF_MAINWORLD = 1 << 2, WIF_PHYSICSBSP = 1 << 4;
const SURF_SOLID = 1 << 0, SURF_GOURAUDSHADE = 1 << 12;
const PT = { string: 0, vector: 1, color: 2, real: 3, flags: 4, bool: 5, longint: 6, rotation: 7 };
const ePCShader_Gouraud = 1;

class Writer {
  constructor() { this.chunks = []; this.size = 0; }
  raw(buf) { this.chunks.push(buf); this.size += buf.length; }
  u8(v) { const b = Buffer.alloc(1); b.writeUInt8(v); this.raw(b); }
  u16(v) { const b = Buffer.alloc(2); b.writeUInt16LE(v); this.raw(b); }
  u32(v) { const b = Buffer.alloc(4); b.writeUInt32LE(v >>> 0); this.raw(b); }
  i32(v) { const b = Buffer.alloc(4); b.writeInt32LE(v); this.raw(b); }
  f32(v) { const b = Buffer.alloc(4); b.writeFloatLE(v); this.raw(b); }
  vec(v) { v.forEach((x) => this.f32(x)); }
  str(s) { const b = Buffer.from(s, "latin1"); this.u16(b.length); this.raw(b); }
  cstr(s) { this.raw(Buffer.from(s + "\0", "latin1")); }
  buffer() { return Buffer.concat(this.chunks); }
}

const sub = (a, b) => a.map((x, i) => x - b[i]);
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

// The six faces of a box seen from inside. Each face has its inward normal and four corners
// in the order that the engine expects: cross(v1 - v0, v2 - v0) points along the normal.
function boxFaces(min, max) {
  const [x0, y0, z0] = min, [x1, y1, z1] = max;
  const faces = [
    { name: "floor", n: [0, 1, 0], v: [[x0, y0, z0], [x0, y0, z1], [x1, y0, z1], [x1, y0, z0]] },
    { name: "ceiling", n: [0, -1, 0], v: [[x0, y1, z0], [x1, y1, z0], [x1, y1, z1], [x0, y1, z1]] },
    { name: "west", n: [1, 0, 0], v: [[x0, y0, z0], [x0, y1, z0], [x0, y1, z1], [x0, y0, z1]] },
    { name: "east", n: [-1, 0, 0], v: [[x1, y0, z0], [x1, y0, z1], [x1, y1, z1], [x1, y1, z0]] },
    { name: "south", n: [0, 0, 1], v: [[x0, y0, z0], [x1, y0, z0], [x1, y1, z0], [x0, y1, z0]] },
    { name: "north", n: [0, 0, -1], v: [[x0, y0, z1], [x0, y1, z1], [x1, y1, z1], [x1, y0, z1]] },
  ];
  for (const f of faces) {
    if (dot(cross(sub(f.v[1], f.v[0]), sub(f.v[2], f.v[0])), f.n) <= 0) throw new Error(`face ${f.name}: bad winding`);
    f.d = dot(f.n, f.v[0]);
  }
  return faces;
}

// The six faces of a solid box seen from outside: the outward normals, the corners in the reverse order.
function blockFaces(min, max) {
  return boxFaces(min, max).map((f) => {
    const n = f.n.map((x) => -x), v = [f.v[0], f.v[3], f.v[2], f.v[1]];
    if (dot(cross(sub(v[1], v[0]), sub(v[2], v[0])), n) <= 0) throw new Error(`block face ${f.name}: bad winding`);
    return { name: f.name, n, v, d: dot(n, v[0]) };
  });
}

// The BSP nodes: a chain for each box. A node is the plane of one face. For the room (normals inward), the back side is
// the solid outside and the front side goes to the next face. For a block (normals outward), the back side goes to the
// next face of the block, and the front side, the open space, goes to the first face of the next block. A point behind
// each face of a block is in the block (solid). Two parents can share a node: a point query walks one path.
function writeNodes(w, nRoom, nBlocks) {
  const firstBlock = (b) => (b < nBlocks ? nRoom + 6 * b : -1);
  for (let i = 0; i < nRoom; i++) { w.u32(i); w.u16(0); w.i32(-2); w.i32(i + 1 < nRoom ? i + 1 : firstBlock(0)); }
  for (let b = 0; b < nBlocks; b++) {
    for (let k = 0; k < 6; k++) {
      const i = nRoom + 6 * b + k;
      w.u32(i); w.u16(0); w.i32(k < 5 ? i + 1 : -2); w.i32(firstBlock(b + 1));
    }
  }
}

function writeBsp(w, flags, name, faces, min, max, translation, textures, writeNodeList) {
  w.u32(flags);
  w.str(name);
  const nPoints = faces.length * 4;
  [nPoints, faces.length, faces.length, 0, faces.length, 0, nPoints, 0, 0, faces.length].forEach((v) => w.u32(v));
  w.vec(min); w.vec(max); w.vec(translation);
  const names = Buffer.from(textures.map((t) => t + "\0").join(""), "latin1");
  w.u32(names.length); w.u32(textures.length); w.raw(names);
  faces.forEach(() => w.u8(4));
  faces.forEach((f) => { w.vec(f.n); w.f32(f.d); });
  faces.forEach((f) => { w.u32(SURF_SOLID | SURF_GOURAUDSHADE); w.u16(f.texture); w.u16(0); });
  faces.forEach((f, i) => { w.u32(i); w.u32(i); [0, 1, 2, 3].forEach((k) => w.u32(i * 4 + k)); });
  writeNodeList();
  faces.forEach((f) => f.v.forEach((p) => w.vec(p)));
  w.i32(0);
  w.u32(0);
}

function writePhysicsBsp(w, room, faces, textures, nBlocks) {
  writeBsp(w, WIF_MAINWORLD | WIF_PHYSICSBSP, "PhysicsBSP", faces, room.min, room.max, [0, 0, 0], textures, () => writeNodes(w, 6, nBlocks));
}

// A block as its own world model: a chain of six nodes, the front side of each is open.
function writeBlockModel(w, block, faces, textures) {
  const center = block.min.map((x, i) => (x + block.max[i]) / 2);
  writeBsp(w, 2, block.worldModel, faces, block.min, block.max, center, textures, () => {
    for (let k = 0; k < 6; k++) { w.u32(k); w.u16(0); w.i32(k < 5 ? k + 1 : -2); w.i32(-1); }
  });
}

// The WorldModel object of a block model, with the properties of a retail world model that does not move.
function blockObject(block) {
  const center = block.min.map((x, i) => (x + block.max[i]) / 2);
  return { class: block.object?.class ?? "WorldModel", props: {
    Name: ["string", block.worldModel], Pos: ["vector", center], Rotation: ["rotation", [0, 0, 0, 0]],
    RenderGroup: ["longint", 0], Template: ["bool", false], DebrisType: ["string", "Nothing"], SurfaceOverride: ["string", "Unknown"],
    Visible: ["bool", true], Solid: ["bool", true], Rayhit: ["bool", true], Gravity: ["bool", false], BlendMode: ["string", "None"],
    BlockLight: ["bool", false], BoxPhysics: ["bool", false], FogDisable: ["bool", false], IsKeyframed: ["bool", false],
    StartHidden: ["bool", false], Alpha: ["real", 1], Attachments: ["string", ""], RemoveAttachments: ["bool", true],
    AttachDir: ["vector", [0, 200, 0]], HitPoints: ["real", 100], MaxHitPoints: ["real", 100], CanDamage: ["bool", false],
    NeverDestroy: ["bool", true], Mass: ["real", 2000], ...(block.object?.props ?? {}) } };
}

export const PROP_TYPES = PT;

// One property as the world file stores it: name, type code, flags, data length, data.
export function encodeProp(name, type, value, flags = 0) {
  const pw = new Writer();
  const code = PT[type];
  if (code === undefined) throw new Error(`${name}: unknown property type ${type}`);
  if (type === "string") pw.str(value);
  else if (type === "vector" || type === "color") pw.vec(value);
  else if (type === "real") pw.f32(value);
  else if (type === "flags") pw.u32(value);
  else if (type === "longint") pw.f32(value);
  else if (type === "bool") pw.u8(value ? 1 : 0);
  else if (type === "rotation") value.forEach((x) => pw.f32(x));
  const data = pw.buffer();
  const w = new Writer();
  w.str(name); w.u8(code); w.u32(flags); w.u16(data.length); w.raw(data);
  return w.buffer();
}

// One object: its length, class name, property count and properties (encoded already).
export function encodeObjectRaw(cls, propChunks) {
  const ow = new Writer();
  ow.str(cls);
  ow.u32(propChunks.length);
  propChunks.forEach((c) => ow.raw(c));
  const data = ow.buffer();
  if (data.length > 0xffff) throw new Error(`object ${cls}: ${data.length} bytes, the format takes 65535`);
  const w = new Writer();
  w.u16(data.length); w.raw(data);
  return w.buffer();
}

export function encodeObject(o) {
  return encodeObjectRaw(o.class, Object.entries(o.props).map(([name, [type, value]]) => {
    try { return encodeProp(name, type, value); } catch (e) { throw new Error(`${o.class}.${e.message}`); }
  }));
}

function writeObjects(w, objects) {
  w.u32(objects.length);
  for (const o of objects) w.raw(encodeObject(o));
}

function vertexColor(light, n) {
  const k = 0.6 + 0.4 * Math.max(0, dot(n, [0, 1, 0]));
  const c = light.map((x) => Math.max(0, Math.min(255, Math.round(x * k))));
  return ((0xff << 24) | (c[0] << 16) | (c[1] << 8) | c[2]) >>> 0;
}

function writeRenderData(w, room, faces, textures, extraFaces = []) {
  w.u32(1);
  const center = room.min.map((x, i) => (x + room.max[i]) / 2), half = room.max.map((x, i) => (x - room.min[i]) / 2);
  w.vec(center); w.vec(half);
  const all = [...faces, ...extraFaces];
  const used = [...new Set(all.map((f) => f.texture))];
  w.u32(used.length);
  const order = [];
  for (const t of used) {
    const fs = all.filter((f) => f.texture === t);
    order.push(...fs);
    w.str(textures[t]); w.str(""); w.u8(ePCShader_Gouraud); w.u32(fs.length * 2); w.str("");
    w.u32(0); w.u32(0); w.u32(0);
  }
  const scale = room.textureScale || 256;
  w.u32(order.length * 4);
  for (const f of order) {
    const ax = Math.abs(f.n[0]) > 0.5 ? [2, 1] : Math.abs(f.n[1]) > 0.5 ? [0, 2] : [0, 1];
    for (const p of f.v) {
      w.vec(p); w.f32(p[ax[0]] / scale); w.f32(-p[ax[1]] / scale); w.f32(0); w.f32(0);
      w.u32(vertexColor(room.light, f.n)); w.vec(f.n);
    }
  }
  w.u32(order.length * 2);
  order.forEach((f, i) => {
    const b = i * 4, poly = Math.max(0, faces.indexOf(f));
    [[b, b + 1, b + 2], [b, b + 2, b + 3]].forEach((t) => { t.forEach((x) => w.u32(x)); w.u32(poly); });
  });
  w.u32(0); w.u32(0); w.u32(0);
  w.u8(0); w.u32(0); w.u32(0);
  w.u32(0);
  w.u32(0);
}

export function buildWorld(desc) {
  const room = desc.room;
  const textures = [...new Set(Object.values(room.textures))];
  const faces = boxFaces(room.min, room.max);
  for (const f of faces) f.texture = textures.indexOf(room.textures[f.name] ?? room.textures.default);
  if (faces.some((f) => f.texture < 0)) throw new Error("room.textures needs a texture for each face or a default");
  const blockTexture = textures.indexOf(room.textures.block ?? room.textures.default);
  const blocks = desc.blocks ?? [];
  for (const b of blocks) {
    if (b.min.some((x, i) => x < room.min[i] || x >= b.max[i]) || b.max.some((x, i) => x > room.max[i])) throw new Error(`block ${JSON.stringify(b)}: not inside the room`);
    b.faces = blockFaces(b.min, b.max);
    b.faces.forEach((f) => (f.texture = blockTexture));
  }
  const mainBlocks = blocks.filter((b) => !b.worldModel), modelBlocks = blocks.filter((b) => b.worldModel);
  const mainFaces = [...faces, ...mainBlocks.flatMap((b) => b.faces)];
  const pad = 64;
  const extMin = room.min.map((x) => x - pad), extMax = room.max.map((x) => x + pad);

  const w = new Writer();
  w.u32(85);
  const headerAt = w.size;
  for (let i = 0; i < 6 + 8; i++) w.u32(0);
  const info = Buffer.from(desc.info || "", "latin1");
  w.u32(info.length); w.raw(info);
  w.vec(extMin); w.vec(extMax); w.vec([0, 0, 0]);
  w.vec(extMin); w.vec(extMax); w.u32(1); w.u32(0); w.u8(0);
  w.u32(1 + modelBlocks.length);
  w.u32(0);
  writePhysicsBsp(w, room, mainFaces, textures, mainBlocks.length);
  for (const b of modelBlocks) { w.u32(0); writeBlockModel(w, b, b.faces, textures); }
  const pos = {};
  pos.objects = w.size; writeObjects(w, [...desc.objects, ...modelBlocks.map(blockObject)]);
  pos.blind = w.size; w.u32(0);
  pos.lightgrid = w.size;
  w.vec(extMin); w.vec(extMax.map((x, i) => x - extMin[i])); w.i32(1); w.i32(1); w.i32(1);
  w.u32(4); w.u8(0x80); (room.ambient || [64, 64, 64]).forEach((c) => w.u8(c));
  pos.collision = w.size; w.u32(0); w.u32(0);
  pos.particle = w.size; w.u32(0); w.u32(0);
  pos.render = w.size; writeRenderData(w, room, mainFaces, textures, modelBlocks.flatMap((b) => b.faces));
  const buf = w.buffer();
  [pos.objects, pos.blind, pos.lightgrid, pos.collision, pos.particle, pos.render].forEach((v, i) => buf.writeUInt32LE(v, headerAt + i * 4));
  return buf;
}

if (process.argv[1] && process.argv[1].endsWith("ltworld-build.mjs")) {
  const [, , input, output] = process.argv;
  if (!input || !output) { console.error("usage: ltworld-build.mjs <description.json> <out.dat>"); process.exit(2); }
  const buf = buildWorld(JSON.parse(readFileSync(input, "utf8")));
  writeFileSync(output, buf);
  console.log(`${output}: ${buf.length} bytes`);
}
