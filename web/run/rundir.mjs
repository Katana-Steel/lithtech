// Builds the engine's working directory in the Emscripten file system, like docker/linux/tron-rundir.sh.
// The retail files stay on their own mount (read-only); /run holds symbolic links and writable copies.

export const REZ_ARGS = ['-rez', 'GameDLL.rez', '-rez', 'Gamep3.rez', '-rez', 'Gamep4.rez', '-rez', 'gamep5.rez', '-rez', 'gamep6.rez'];

// Name in the run dir -> name in the retail install. The client opens the first four in lower case.
const REZ_LINKS = {
  'engine.rez': 'Engine.REZ',
  'game.rez': 'Game.rez',
  'game2.rez': 'Game2.rez',
  'sound.rez': 'Sound.rez',
  'GameDLL.rez': 'GameDLL.rez',
  'Gamep3.rez': 'Gamep3.rez',
  'Gamep4.rez': 'Gamep4.rez',
  'gamep5.rez': 'gamep5.rez',
  'gamep6.rez': 'gamep6.rez',
};

// The retail archives that the engine needs. The page checks a picked folder against this list.
export const RETAIL_REZ = Object.values(REZ_LINKS);

// Run dir path -> key of the modules object.
const MODULE_FILES = {
  'libCShell.so': 'cshell',
  'Game/libObject.lto': 'object',
  'Game/libClientFx.fxd': 'clientfx',
  'libObject.lto': 'object',
  'libClientFx.fxd': 'clientfx',
};

function copyTree(FS, from, to) {
  FS.mkdir(to);
  for (const name of FS.readdir(from)) {
    if (name === '.' || name === '..') continue;
    const src = `${from}/${name}`;
    const dst = `${to}/${name}`;
    if (FS.isDir(FS.stat(src).mode)) copyTree(FS, src, dst);
    else FS.writeFile(dst, FS.readFile(src));
  }
}

const exists = (FS, path) => {
  try {
    FS.lookupPath(path);
    return true;
  } catch {
    return false;
  }
};

// FS: the Emscripten FS object. dataDir: where the retail files are mounted.
// modules: { cshell, object, clientfx } as Uint8Array.
// persistDir: a persistent mount for the player data, or null to keep it in memory. The retail
// Profiles and autoexec.cfg seed it once; later boots keep what the player changed.
export function makeRunDir(FS, dataDir, modules, log, { persistDir = null, persistentFiles = [] } = {}) {
  FS.mkdir('/run');
  FS.mkdir('/run/Game');
  for (const [link, target] of Object.entries(REZ_LINKS)) FS.symlink(`${dataDir}/${target}`, `/run/${link}`);
  for (const [path, key] of Object.entries(MODULE_FILES)) FS.writeFile(`/run/${path}`, modules[key]);
  if (exists(FS, `${dataDir}/Movies`)) FS.symlink(`${dataDir}/Movies`, '/run/Movies');
  else log('run dir: the retail files have no Movies folder, the game starts without the startup movies');
  const retailProfiles = exists(FS, `${dataDir}/Profiles`);
  if (!retailProfiles) log('run dir: the retail files have no Profiles/Default.prf, so the game cannot make its first profile');
  if (persistDir) {
    if (!exists(FS, `${persistDir}/Profiles`) && retailProfiles) {
      copyTree(FS, `${dataDir}/Profiles`, `${persistDir}/Profiles`);
      log(`run dir: seeded ${persistDir}/Profiles from the retail files`);
    } else if (!exists(FS, `${persistDir}/Profiles`)) {
      FS.mkdir(`${persistDir}/Profiles`);
    }
    if (!exists(FS, `${persistDir}/Save`)) FS.mkdir(`${persistDir}/Save`);
    if (!exists(FS, `${persistDir}/autoexec.cfg`)) FS.writeFile(`${persistDir}/autoexec.cfg`, FS.readFile(`${dataDir}/autoexec.cfg`));
    FS.symlink(`${persistDir}/Profiles`, '/run/Profiles');
    FS.symlink(`${persistDir}/Save`, '/run/Save');
    for (const name of persistentFiles) {
      if (exists(FS, `${persistDir}/${name}`)) FS.writeFile(`/run/${name}`, FS.readFile(`${persistDir}/${name}`));
    }
  } else {
    FS.writeFile('/run/autoexec.cfg', FS.readFile(`${dataDir}/autoexec.cfg`));
    if (retailProfiles) copyTree(FS, `${dataDir}/Profiles`, '/run/Profiles');
    else FS.mkdir('/run/Profiles');
  }
  FS.chdir('/run');
  log(`run dir ready: ${FS.readdir('/run').filter((n) => n[0] !== '.').join(' ')}`);
}
