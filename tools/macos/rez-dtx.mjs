#!/usr/bin/env node
// usage: rez-dtx.mjs <file.rez> <path in the rez> <out.tga>
// Writes the first mipmap of a 32-bit DTX texture from a LithTech rez file as a TGA image.
import { openSync, readSync, writeFileSync } from "node:fs";

const [rezPath, wantedArg, outPath] = process.argv.slice(2);
const wanted = wantedArg.toUpperCase().replaceAll("\\", "/");
const fd = openSync(rezPath, "r");
const fail = (msg) => {
  console.error(`rez-dtx: ${msg}`);
  process.exit(1);
};
const read = (pos, size) => {
  const buf = Buffer.alloc(size);
  readSync(fd, buf, 0, size, pos);
  return buf;
};
const cstr = (buf, off) => {
  const end = buf.indexOf(0, off);
  return [buf.toString("latin1", off, end), end + 1];
};
// The type is four characters stored in reverse order, padded with zeros.
const typeName = (value) => {
  const b = Buffer.alloc(4);
  b.writeUInt32LE(value);
  return [...b.toString("latin1").replaceAll("\0", "")].reverse().join("");
};

function find(pos, size, prefix) {
  const buf = read(pos, size);
  let off = 0;
  while (off < size) {
    const kind = buf.readUInt32LE(off);
    const dataPos = buf.readUInt32LE(off + 4);
    const dataSize = buf.readUInt32LE(off + 8);
    if (kind === 1) {
      const [name, after] = cstr(buf, off + 16);
      const found = find(dataPos, dataSize, `${prefix}${name}/`);
      if (found) return found;
      off = after;
    } else {
      const resType = buf.readUInt32LE(off + 20);
      const numKeys = buf.readUInt32LE(off + 24);
      const [name, afterName] = cstr(buf, off + 28);
      const [, after] = cstr(buf, afterName);
      off = after + numKeys * 4;
      if (`${prefix}${name}.${typeName(resType)}`.toUpperCase() === wanted) return read(dataPos, dataSize);
    }
  }
  return null;
}

const root = read(131, 8);
const dtx = find(root.readUInt32LE(0), root.readUInt32LE(4), "");
if (!dtx) fail(`${wantedArg} is not in ${rezPath}`);

// DTX header: 164 bytes. Byte 26 is the pixel format; 3 is 32-bit BGRA.
const width = dtx.readUInt16LE(8);
const height = dtx.readUInt16LE(10);
if (dtx[26] !== 3) fail(`${wantedArg} is not a 32-bit DTX (format ${dtx[26]})`);
const tga = Buffer.alloc(18);
tga[2] = 2;
tga.writeUInt16LE(width, 12);
tga.writeUInt16LE(height, 14);
tga[16] = 32;
tga[17] = 0x28;
writeFileSync(outPath, Buffer.concat([tga, dtx.subarray(164, 164 + width * height * 4)]));
