# Tron 2.0

This folder holds the game code of Tron 2.0 (Monolith, 2003) for this engine: the client shell, the server
objects, the client FX and the resource modules. It is a full copy, next to `NOLF2/`. It does not use the
NOLF2 game code: a change here does not change NOLF2, and a change in `NOLF2/` does not change Tron.

The engine (`runtime/`, `libs/`, `sdk/`) is the same for both games.

## Origin: tools/sync-tron.mjs

The code comes from the [tron-2.0](https://github.com/Mheaus/tron-2.0) repository, where the port is
made and tested. `tools/sync-tron.mjs` copies it here. Do not change the files of this folder by hand:
change them in tron-2.0, then sync again.

```sh
node tools/sync-tron.mjs <tron-2.0 checkout>            # copy the files of its main branch
node tools/sync-tron.mjs <tron-2.0 checkout> --check    # list the files that differ, write nothing
```

The tool reads the files from git, not from the work tree. It copies the sources as they are and changes
only the paths in the `CMakeLists.txt` files, the scripts and the documents. It refuses all game data:
the retail `.rez`, `.ltb`, `.dat`, `.dtx`, `.wav` and `.bik` files never come into this repository.
`sync-tron.json` records the source commit and the files of each group. Only `CMakeLists.txt` and this
file belong to this folder: the tool never writes them.

| tron-2.0         | Here                                  |
|------------------|---------------------------------------|
| game/shared      | TRON/Shared                           |
| game/client      | TRON/ClientShellDLL                   |
| game/client/base | TRON/ClientShellDLL/ClientShellShared |
| game/server      | TRON/ObjectDLL                        |
| game/server/base | TRON/ObjectDLL/ObjectShared           |
| game/clientfx    | TRON/ClientFxDLL                      |
| game/res/client  | TRON/ClientRes                        |
| game/res/server  | TRON/ServerRes                        |
| platform/linux   | TRON/linux                            |
| tools/test, tools/world, tools/sandbox | TRON/tools/test, TRON/tools/world, TRON/tools/sandbox |

`ClientShellShared` and `ObjectShared` keep the names of their NOLF2 sources, so that
`diff -r NOLF2/ClientShellDLL/ClientShellShared TRON/ClientShellDLL/ClientShellShared` shows the Tron changes.

## Build

```sh
cmake -S . -B build -DBUILD_TRON=ON
cmake --build build
```

`-DBUILD_NOLF2=OFF` builds the engine and Tron only. On Linux, the Docker image of `docker/linux` has the
whole toolchain: see [docs/linux.md](docs/linux.md).

## Documents

- [docs/linux.md](docs/linux.md): build, run and play on Linux, in Docker.
- [docs/test-bot.md](docs/test-bot.md): the test bot (`LT_TESTBOT`) and its driver `tools/test/testbot.mjs`.
- [docs/sandbox.md](docs/sandbox.md): test scenarios in small built worlds.
- [docs/save-versions.md](docs/save-versions.md): how to change the save format.

You need a retail copy of Tron 2.0 to play. Its data stays outside the repository.
