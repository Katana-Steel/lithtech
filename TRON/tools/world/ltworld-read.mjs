// Reads a LithTech Jupiter world file (version 85) as the engine loader does, and prints its sections.
// Usage: node ltworld-read.mjs <world.dat> [--objects] [--class <name>]
// readWorld(buf, { renderGeometry: true }) also keeps the vertex positions, vertex normals and triangle indices
// of the render blocks. Each blind object entry keeps its data offset (at).
// It checks that each section ends where the header says that the next one starts.
import { readFileSync } from "node:fs";

class Reader {
  constructor(buf) { this.b = buf; this.p = 0; }
  u8() { return this.b.readUInt8(this.p++); }
  u16() { const v = this.b.readUInt16LE(this.p); this.p += 2; return v; }
  u32() { const v = this.b.readUInt32LE(this.p); this.p += 4; return v; }
  i32() { const v = this.b.readInt32LE(this.p); this.p += 4; return v; }
  f32() { const v = this.b.readFloatLE(this.p); this.p += 4; return v; }
  vec() { return [this.f32(), this.f32(), this.f32()]; }
  str() { const n = this.u16(); const s = this.b.toString("latin1", this.p, this.p + n); this.p += n; return s; }
  cstr() { const e = this.b.indexOf(0, this.p); const s = this.b.toString("latin1", this.p, e); this.p = e + 1; return s; }
  skip(n) { this.p += n; }
}

export function readWorld(buf, opts = {}) {
  const r = new Reader(buf);
  const w = { sections: [] };
  const h = (w.header = {
    version: r.u32(), objectDataPos: r.u32(), blindObjectDataPos: r.u32(), lightGridPos: r.u32(),
    collisionDataPos: r.u32(), particleBlockerDataPos: r.u32(), renderDataPos: r.u32(),
  });
  if (h.version !== 85) throw new Error(`world version ${h.version}, the loader takes 85`);
  r.skip(32);
  w.info = r.b.toString("latin1", r.p + 4, r.p + 4 + r.b.readUInt32LE(r.p)); r.skip(4 + w.info.length);
  w.extentsMin = r.vec(); w.extentsMax = r.vec(); w.offset = r.vec();
  const treeMin = r.vec(), treeMax = r.vec(), treeNodes = r.u32(), terrainDepth = r.u32();
  let bitsUsed = 0, byte = 0, bit = 8;
  const layout = () => { if (bit === 8) { byte = r.u8(); bit = 0; } const sub = byte & (1 << bit); bit++; bitsUsed++; if (sub) for (let i = 0; i < 4; i++) layout(); };
  layout();
  w.tree = { treeMin, treeMax, treeNodes, terrainDepth, bitsUsed };
  const nModels = r.u32();
  w.models = [];
  for (let i = 0; i < nModels; i++) {
    const dummy = r.u32();
    const m = { dummy, start: r.p, flags: r.u32(), name: r.str() };
    const [nPoints, nPlanes, nSurfaces, nUserPortals, nPolies, nLeafs, nVerts, visSize, nLeafLists, nNodes] = Array.from({ length: 10 }, () => r.u32());
    Object.assign(m, { nPoints, nPlanes, nSurfaces, nUserPortals, nPolies, nLeafs, nVerts, visSize, nLeafLists, nNodes });
    m.min = r.vec(); m.max = r.vec(); m.translation = r.vec();
    const namesLen = r.u32(), nTex = r.u32();
    const texStart = r.p; m.textures = [];
    for (let t = 0; t < nTex; t++) m.textures.push(r.cstr());
    if (r.p - texStart !== namesLen) throw new Error(`model ${m.name}: texture names ${r.p - texStart} != ${namesLen}`);
    const polyVerts = []; for (let k = 0; k < nPolies; k++) polyVerts.push(r.u8());
    for (let k = 0; k < nLeafs; k++) { const n = r.u16(); if (n === 0xffff) r.u16(); else for (let j = 0; j < n; j++) { r.u16(); r.skip(r.u16()); } }
    m.planes = []; for (let k = 0; k < nPlanes; k++) m.planes.push([...r.vec(), r.f32()]);
    m.surfaces = []; for (let k = 0; k < nSurfaces; k++) m.surfaces.push({ flags: r.u32(), texture: r.u16(), textureFlags: r.u16() });
    m.polies = []; for (let k = 0; k < nPolies; k++) { const surface = r.u32(), plane = r.u32(); const verts = []; for (let j = 0; j < polyVerts[k]; j++) verts.push(r.u32()); m.polies.push({ surface, plane, verts }); }
    m.nodes = []; for (let k = 0; k < nNodes; k++) m.nodes.push({ poly: r.u32(), leaf: r.u16(), sides: [r.i32(), r.i32()] });
    m.points = []; for (let k = 0; k < nPoints; k++) m.points.push(r.vec());
    m.root = r.i32(); m.sections = r.u32();
    m.end = r.p;
    w.models.push(m);
  }
  w.staticLightObjectsAt = r.p;
  section(w, "objects", h.objectDataPos, r.p);
  r.p = h.objectDataPos;
  const nObj = r.u32(); w.objects = [];
  for (let i = 0; i < nObj; i++) {
    const len = r.u16(), start = r.p, cls = r.str(), nProps = r.u32(), props = {};
    for (let k = 0; k < nProps; k++) {
      const at = r.p, name = r.str(), code = r.u8(), flags = r.u32(), plen = r.u16(), ps = r.p;
      let v;
      if (code === 0) v = r.str();
      else if (code === 1 || code === 2) v = r.vec();
      else if (code === 3) v = r.f32();
      else if (code === 4) v = r.u32();
      else if (code === 6) v = r.f32();
      else if (code === 5) v = r.u8();
      else if (code === 7) v = [r.f32(), r.f32(), r.f32(), r.f32()];
      r.p = ps + plen; props[name] = { code, flags, v, at, dataAt: ps, end: r.p };
    }
    if (r.p - start !== len) throw new Error(`object ${i} ${cls}: length ${r.p - start} != ${len}`);
    w.objects.push({ cls, props, start: start - 2, end: r.p });
  }
  section(w, "blind", h.blindObjectDataPos, r.p);
  r.p = h.blindObjectDataPos;
  const nBlind = r.u32(); w.blind = [];
  for (let i = 0; i < nBlind; i++) { const size = r.u32(), id = r.u32(); w.blind.push({ size, id, at: r.p }); r.skip(size); }
  section(w, "lightgrid", h.lightGridPos, r.p);
  r.p = h.lightGridPos;
  w.lightGrid = { base: r.vec(), size: r.vec(), dims: [r.i32(), r.i32(), r.i32()], compressed: r.u32() };
  r.skip(w.lightGrid.compressed);
  section(w, "collision", h.collisionDataPos, r.p);
  r.p = h.collisionDataPos;
  const nBlockers = r.u32();
  w.blockers = nBlockers;
  for (let i = 0; i < nBlockers; i++) { r.vec(); r.f32(); const n = r.u32(); r.skip(n * 12); }
  w.blockerDummy = r.u32();
  section(w, "particleblocker", h.particleBlockerDataPos, r.p);
  r.p = h.particleBlockerDataPos;
  const nPB = r.u32(); w.particleBlockers = nPB;
  for (let i = 0; i < nPB; i++) { r.vec(); r.f32(); const n = r.u32(); r.skip(n * 12); }
  w.particleDummy = r.u32();
  section(w, "render", h.renderDataPos, r.p);
  r.p = h.renderDataPos;
  w.render = readRenderWorld(r, opts);
  const nLG = r.u32(); w.lightGroups = nLG;
  if (nLG) w.lightGroupsAt = r.p;
  else w.end = r.p;
  w.fileSize = buf.length;
  return w;
}

function section(w, name, expected, actual) { w.sections.push({ name, expected, actual, ok: expected === actual }); }

function readRenderWorld(r, opts) {
  const nBlocks = r.u32(); const blocks = [];
  for (let i = 0; i < nBlocks; i++) {
    const b = { center: r.vec(), halfDims: r.vec(), sections: [] };
    const nSec = r.u32();
    for (let s = 0; s < nSec; s++) {
      const sec = { tex: [r.str(), r.str()], shader: r.u8(), tris: r.u32(), effect: r.str() };
      sec.lmW = r.u32(); sec.lmH = r.u32(); sec.lmSize = r.u32(); r.skip(sec.lmSize);
      b.sections.push(sec);
    }
    b.nVerts = r.u32();
    // SRBVertex: position, two UV pairs, colour, normal (44 bytes). The triangles follow in section order.
    if (opts.renderGeometry) {
      b.positions = new Float32Array(b.nVerts * 3); b.normals = new Float32Array(b.nVerts * 3);
      for (let k = 0; k < b.nVerts; k++) {
        const at = r.p + k * 44;
        for (let c = 0; c < 3; c++) { b.positions[k * 3 + c] = r.b.readFloatLE(at + c * 4); b.normals[k * 3 + c] = r.b.readFloatLE(at + 32 + c * 4); }
      }
    }
    r.skip(b.nVerts * 44);
    b.nTris = r.u32();
    if (opts.renderGeometry) {
      b.indices = new Uint32Array(b.nTris * 3);
      for (let k = 0; k < b.nTris; k++) for (let c = 0; c < 3; c++) b.indices[k * 3 + c] = r.b.readUInt32LE(r.p + k * 16 + c * 4);
    }
    r.skip(b.nTris * 16);
    const nSky = r.u32(); for (let k = 0; k < nSky; k++) { const n = r.u8(); r.skip(n * 12 + 16); }
    const nOcc = r.u32(); for (let k = 0; k < nOcc; k++) { const n = r.u8(); r.skip(n * 12 + 16 + 4); }
    b.nSky = nSky; b.nOcc = nOcc;
    const nLG = r.u32(); b.nLG = nLG;
    for (let k = 0; k < nLG; k++) {
      r.skip(r.u16()); r.vec(); r.skip(r.u32());
      const nSecLM = r.u32();
      for (let s = 0; s < nSecLM; s++) { const nSub = r.u32(); for (let t = 0; t < nSub; t++) { r.u32(); r.u32(); r.u32(); r.u32(); r.skip(r.u32()); } }
    }
    b.childFlags = r.u8(); b.children = [r.u32(), r.u32()];
    blocks.push(b);
  }
  const nWM = r.u32(); const wms = [];
  for (let i = 0; i < nWM; i++) { const name = r.str(); wms.push({ name, ...readRenderWorld(r, opts) }); }
  return { blocks, worldModels: wms };
}

if (process.argv[1] && process.argv[1].endsWith("ltworld-read.mjs")) {
  const file = process.argv[2];
  const w = readWorld(readFileSync(file));
  const showObjects = process.argv.includes("--objects");
  const ci = process.argv.indexOf("--class");
  console.log("header", w.header, "info", JSON.stringify(w.info));
  console.log("extents", w.extentsMin, w.extentsMax, "offset", w.offset, "tree", w.tree);
  for (const m of w.models.slice(0, 8)) console.log(`model ${m.name} flags 0x${m.flags.toString(16)} points ${m.nPoints} planes ${m.nPlanes} surfaces ${m.nSurfaces} polies ${m.nPolies} leafs ${m.nLeafs} nodes ${m.nNodes} vis ${m.visSize} root ${m.root} textures ${m.textures.length}`);
  console.log(`models ${w.models.length}, flags: ${[...new Set(w.models.map((m) => m.flags.toString(16)))].join(" ")}`);
  for (const s of w.sections) console.log(`section ${s.name}: expected ${s.expected}, reader at ${s.actual} ${s.ok ? "ok" : "MISMATCH"}`);
  const counts = {}; for (const o of w.objects) counts[o.cls] = (counts[o.cls] || 0) + 1;
  console.log("objects", w.objects.length, JSON.stringify(counts));
  console.log("blind", JSON.stringify(w.blind.slice(0, 5)), w.blind.length, "lightgrid", JSON.stringify(w.lightGrid), "blockers", w.blockers, w.blockerDummy, "particle", w.particleBlockers, w.particleDummy);
  const rb = w.render.blocks;
  console.log(`render blocks ${rb.length}, render world models ${w.render.worldModels.length}, light groups ${w.lightGroups}, end ${w.end} of ${w.fileSize}`);
  if (rb.length) console.log("block 0", JSON.stringify({ ...rb[0], sections: rb[0].sections.slice(0, 3) }));
  const shaders = {}; for (const b of rb) for (const s of b.sections) shaders[s.shader] = (shaders[s.shader] || 0) + 1;
  console.log("shader codes", JSON.stringify(shaders));
  if (showObjects || ci > 0) for (const o of w.objects) if (ci < 0 || o.cls === process.argv[ci + 1]) console.log(o.cls, JSON.stringify(Object.fromEntries(Object.entries(o.props).map(([k, p]) => [k, p.v]))));
}
