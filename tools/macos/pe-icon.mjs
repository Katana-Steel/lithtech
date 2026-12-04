#!/usr/bin/env node
// usage: pe-icon.mjs <file.exe> <out.ico>
// Writes the largest RT_ICON image of a 32-bit Windows executable as a one-image .ico file.
import { readFileSync, writeFileSync } from "node:fs";

const RT_ICON = 3;
const data = readFileSync(process.argv[2]);
const fail = (msg) => {
  console.error(`pe-icon: ${msg}`);
  process.exit(1);
};
const pe = data.readUInt32LE(0x3c);
const numSections = data.readUInt16LE(pe + 6);
const optSize = data.readUInt16LE(pe + 20);
const opt = pe + 24;
const dataDirs = opt + (data.readUInt16LE(opt) === 0x10b ? 96 : 112);
const rsrcRva = data.readUInt32LE(dataDirs + 2 * 8);
const sections = [];
for (let i = 0; i < numSections; i++) {
  const s = opt + optSize + 40 * i + 8;
  sections.push({ virtSize: data.readUInt32LE(s), virtAddr: data.readUInt32LE(s + 4), rawSize: data.readUInt32LE(s + 8), rawAddr: data.readUInt32LE(s + 12) });
}

function fileOffset(rva) {
  const s = sections.find((x) => x.virtAddr <= rva && rva < x.virtAddr + Math.max(x.virtSize, x.rawSize));
  if (!s) fail(`RVA 0x${rva.toString(16)} is in no section`);
  return s.rawAddr + rva - s.virtAddr;
}

const rsrc = fileOffset(rsrcRva);
function entries(offset) {
  const count = data.readUInt16LE(offset + 12) + data.readUInt16LE(offset + 14);
  const list = [];
  for (let i = 0; i < count; i++) list.push([data.readUInt32LE(offset + 16 + 8 * i), data.readUInt32LE(offset + 20 + 8 * i)]);
  return list;
}

let best = null;
for (const [typeId, typeOff] of entries(rsrc)) {
  if (typeId !== RT_ICON) continue;
  for (const [, nameOff] of entries(rsrc + (typeOff & 0x7fffffff))) {
    for (const [, langOff] of entries(rsrc + (nameOff & 0x7fffffff))) {
      const rva = data.readUInt32LE(rsrc + langOff);
      const size = data.readUInt32LE(rsrc + langOff + 4);
      const image = data.subarray(fileOffset(rva), fileOffset(rva) + size);
      const width = image.readInt32LE(4);
      const height2 = image.readInt32LE(8);
      const bpp = image.readUInt16LE(14);
      if (!best || width > best.width || (width === best.width && bpp > best.bpp)) {
        best = { width, height: Math.floor(height2 / 2), bpp, image };
      }
    }
  }
}
if (!best) fail(`${process.argv[2]} has no icon`);

const header = Buffer.alloc(6 + 16);
header.writeUInt16LE(0, 0);
header.writeUInt16LE(1, 2);
header.writeUInt16LE(1, 4);
header.writeUInt8(best.width & 255, 6);
header.writeUInt8(best.height & 255, 7);
header.writeUInt16LE(1, 10);
header.writeUInt16LE(best.bpp, 12);
header.writeUInt32LE(best.image.length, 14);
header.writeUInt32LE(6 + 16, 18);
writeFileSync(process.argv[3], Buffer.concat([header, best.image]));
