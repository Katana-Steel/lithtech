#!/usr/bin/env node
// Prints the game code addresses on the guest stack of a Rosetta core dump.
//
// Under Rosetta the kernel writes an aarch64 core of the translator, which gdb
// cannot read. The x86 registers live in the arm64 registers: x4 holds the guest
// rsp. This script reads x4 of the faulting thread and prints, from the top of
// the stack, every value that points into one of the game binaries, as
// "<file> <offset>". Resolve the offsets with addr2line. Return addresses are
// mixed with function pointers, so read the list as a heuristic backtrace.
//
// usage: rosetta-core-frames.mjs <core> [max_lines]
import { openSync, readSync } from "node:fs";

const GAME_FILES = ["/Lithtech", ".so", ".lto", ".fxd"];
const SYSTEM_DIRS = ["/usr/", "/lib"];
const NT_PRSTATUS = 1;
const NT_FILE = 0x46494c45;

const fd = openSync(process.argv[2], "r");
const maxLines = process.argv[3] ? Number(process.argv[3]) : 40;
const read = (pos, size) => {
  const buf = Buffer.alloc(size);
  readSync(fd, buf, 0, size, pos);
  return buf;
};
const fail = (msg) => {
  console.error(msg);
  process.exit(1);
};

const elf = read(0, 64);
const phoff = Number(elf.readBigUInt64LE(0x20));
const phentsize = elf.readUInt16LE(0x36);
const phnum = elf.readUInt16LE(0x38);
const loads = [];
const notes = [];
for (let i = 0; i < phnum; i++) {
  const ph = read(phoff + i * phentsize, 56);
  const type = ph.readUInt32LE(0);
  const off = Number(ph.readBigUInt64LE(8));
  const vaddr = ph.readBigUInt64LE(16);
  const filesz = Number(ph.readBigUInt64LE(32));
  if (type === 1) loads.push({ vaddr, off, filesz });
  else if (type === 4) notes.push({ off, filesz });
}

const files = [];
let regs = null;
for (const note of notes) {
  const data = read(note.off, note.filesz);
  let pos = 0;
  while (pos < note.filesz) {
    const namesz = data.readUInt32LE(pos);
    const descsz = data.readUInt32LE(pos + 4);
    const ntype = data.readUInt32LE(pos + 8);
    pos += 12 + ((namesz + 3) & ~3);
    const desc = data.subarray(pos, pos + descsz);
    pos += (descsz + 3) & ~3;
    if (ntype === NT_PRSTATUS && regs === null && desc.readInt16LE(12) !== 0) {
      regs = [];
      for (let r = 0; r < 31; r++) regs.push(desc.readBigUInt64LE(112 + 8 * r));
    } else if (ntype === NT_FILE) {
      const count = Number(desc.readBigUInt64LE(0));
      const names = desc.subarray(16 + 24 * count).toString("utf8").split("\0");
      for (let j = 0; j < count; j++) {
        const start = desc.readBigUInt64LE(16 + 24 * j);
        const end = desc.readBigUInt64LE(24 + 24 * j);
        files.push({ start, end, name: names[j] });
      }
    }
  }
}
if (regs === null) fail("no thread with a signal in the core");

files.sort((a, b) => (a.start < b.start ? -1 : a.start > b.start ? 1 : 0));
const base = new Map();
for (const f of files) if (!base.has(f.name) || f.start < base.get(f.name)) base.set(f.name, f.start);

function owner(addr) {
  let lo = 0;
  let hi = files.length;
  while (lo < hi) {
    const mid = (lo + hi) >> 1;
    if (files[mid].start <= addr) lo = mid + 1;
    else hi = mid;
  }
  const f = files[lo - 1];
  return f && addr < f.end ? f.name : null;
}

const rsp = regs[4];
console.log(`guest rsp 0x${rsp.toString(16)}`);
const seg = loads.find((l) => l.vaddr <= rsp && rsp < l.vaddr + BigInt(l.filesz));
if (!seg) fail("guest rsp is outside the core segments");
const from = seg.off + Number(rsp - seg.vaddr);
const stack = read(from, seg.off + seg.filesz - from);
let shown = 0;
for (let p = 0; p + 8 <= stack.length && shown < maxLines; p += 8) {
  const value = stack.readBigUInt64LE(p);
  const name = owner(value);
  if (name && GAME_FILES.some((s) => name.endsWith(s)) && !SYSTEM_DIRS.some((s) => name.startsWith(s))) {
    console.log(`${name} 0x${(value - base.get(name)).toString(16)}`);
    shown++;
  }
}
