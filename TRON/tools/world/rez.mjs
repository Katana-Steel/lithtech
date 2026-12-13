// Reads the resource files (.rez) of the player's game data, to find a retail world at run time.
// It writes nothing into the repository.
import { closeSync, existsSync, openSync, readSync } from "node:fs";
import { join } from "node:path";

// The mount order of the game: Game.rez and Game2.rez, then the -rez files of the driver. A later file wins.
export const REZ_ORDER = ["Game.rez", "Game2.rez", "GameDLL.rez", "Gamep3.rez", "Gamep4.rez", "gamep5.rez", "gamep6.rez"];

const typeName = (t) => {
  const b = Buffer.alloc(4);
  b.writeUInt32LE(t);
  return b.toString("latin1").replace(/\0/g, "").split("").reverse().join("");
};

// Lists the resources of one .rez file: { path: "WORLDS/RETAILSINGLEPLAYER/M02-03.DAT", pos, size }.
export function listRez(file) {
  const fd = openSync(file, "r");
  const read = (pos, len) => {
    const b = Buffer.alloc(len);
    readSync(fd, b, 0, len, pos);
    return b;
  };
  const out = [];
  try {
    const h = read(0, 168);
    const cstr = (b, o) => {
      const e = b.indexOf(0, o);
      return [b.toString("latin1", o, e), e + 1];
    };
    const walk = (pos, size, prefix) => {
      const buf = read(pos, size);
      let off = 0;
      while (off < size) {
        const kind = buf.readUInt32LE(off);
        if (kind === 1) {
          const dPos = buf.readUInt32LE(off + 4), dSize = buf.readUInt32LE(off + 8);
          const [name, next] = cstr(buf, off + 16);
          off = next;
          walk(dPos, dSize, `${prefix}${name}/`);
        } else {
          const rPos = buf.readUInt32LE(off + 4), rSize = buf.readUInt32LE(off + 8), type = typeName(buf.readUInt32LE(off + 20));
          const nKeys = buf.readUInt32LE(off + 24);
          let [name, next] = cstr(buf, off + 28);
          [, next] = cstr(buf, next);
          off = next + nKeys * 4;
          out.push({ path: `${prefix}${name}.${type}`.toUpperCase(), pos: rPos, size: rSize });
        }
      }
    };
    walk(h.readUInt32LE(131), h.readUInt32LE(135), "");
  } finally {
    closeSync(fd);
  }
  return out;
}

export function readRezEntry(file, entry) {
  const fd = openSync(file, "r");
  try {
    const b = Buffer.alloc(entry.size);
    readSync(fd, b, 0, entry.size, entry.pos);
    return b;
  } finally {
    closeSync(fd);
  }
}

// Finds a resource in the game data as the game does: the last .rez file of the mount order that has it.
export function findResource(gameDir, path) {
  const want = path.replace(/\\/g, "/").toUpperCase();
  for (const name of [...REZ_ORDER].reverse()) {
    const file = join(gameDir, name);
    if (!existsSync(file)) continue;
    const entry = listRez(file).find((e) => e.path === want);
    if (entry) return { file, entry, data: readRezEntry(file, entry) };
  }
  return null;
}

// A retail single player world by its short name (m02-03) or a world path (worlds/retailsingleplayer/m02-03).
export function findRetailWorld(gameDir, name) {
  const path = name.includes("/") ? name : `worlds/retailsingleplayer/${name}`;
  return findResource(gameDir, path.endsWith(".dat") ? path : `${path}.dat`);
}

export const defaultGameDir = () => process.env.TRON_GAME_DIR ?? join(process.env.HOME, "games", "tron2");
