# Save versions of the Tron port

The Tron port writes a save version into each object of a save. The load code of an object
reads a field only if the save is at the version that added the field, or later:

```cpp
if( g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronClusterBurst )
	LOAD_FLOAT( m_fBurstTime );
```

`CClusterDisc::Load` in `NOLF2/ObjectDLL/TRON/ProjectileClusterDisc.cpp` is an example.

## Numbers

- The versions 1 to 71 are frozen: `NOLF2/Shared/VersionMgr.h` declares them and
  `NOLF2/Shared/TRON/TronVersionMgr.cpp` gives their numbers. Saves exist at these numbers.
  Do not change them and do not add a version there.
- Each version after 71 is one line of `NOLF2/Shared/TRON/TronSaveVersionList.h`. The line
  position gives the number: the first line is 72, the next line 73, and so on.
- The current save version (`s_nSaveVersion`) is the number of the last line, or 71 if the list is empty.
- `.gitattributes` merges the list with `merge=union`. Two branches that each append a line merge
  without a conflict, and the lines stay in merge order.
- `TronVersionMgr.cpp` stops the build if a frozen version is not below 72 or if a
  listed version is not between 72 and the current version.

### Add a save version

1. Append one line at the end of `NOLF2/Shared/TRON/TronSaveVersionList.h`:

   ```cpp
   TRON_SAVE_VERSION(DiscTrail)
   ```

   This gives `CVersionMgr::kSaveVersion__TronDiscTrail`. Never write a number. Do not edit
   `VersionMgr.h`, `TronVersionMgr.cpp` or `s_nSaveVersion`.
2. In `Save`, write the new field. In `Load`, read it only if
   `g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronDiscTrail`,
   and give it a default value for an older save.
3. To bring the changes of `tron-linux` into your branch, use `git rebase tron-linux`. A
   `git merge tron-linux` puts your line before the new lines of `tron-linux`, and the versions of
   `tron-linux` then get other numbers. After a sync, and before you ask for a merge, run:

   ```sh
   tools/tron/check-save-versions.sh            # base tron-linux; prints the numbers
   tools/tron/check-save-versions.sh --fix      # moves your lines after the lines of tron-linux
   ```

The number of a new version is final only when the branch merges into `tron-linux`. Before
that, a save that the build of your branch writes can have another number after the merge.
Do not keep such saves: the `.build` file next to a save shows the commit that wrote it.

## Provenance of a save

### Commit of the build

At each build, CMake writes `generated/TronGitCommit/TronGitCommit.h` in the build dir with
`LT_GIT_COMMIT`: the short commit, and `-dirty` if a file has a change or is new and not ignored. Only
`TronVersionMgr.cpp` compiles again when the commit changes. The log shows it at start:

```text
Tron client: commit dd46b4e9d, save version 71
Tron server: commit dd46b4e9d, save version 71
```

In Docker, git cannot read the `.git` of a worktree (it points to a path of the host). Give the commit
from the host, else the build logs a CMake warning and the commit is `unknown`:

```sh
docker run --rm --platform linux/arm64 -e LT_GIT_COMMIT="$(tools/tron/git-commit.sh)" -v "$PWD":/src -w /src \
  lithtech-tron-build:arm64 bash -c 'cmake -S . -B build-tron-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TRON=ON -DBUILD_NOLF2=OFF && ninja -C build-tron-arm64'
```

### The `.build` file

After the game writes a save file, it writes a text file with the same name and `.build` at the
end, for example `Save/Player/SinglePlayer/Slot03/Slot03.sav.build`. The save file does not change.

```text
commit=dd46b4e9d-dirty
save_version=72
date=2026-12-02T20:19:56Z
save_size=663357
```

The date is UTC. The game writes it for the slot saves, the quick save (`Quick.sav`), the reload
save (`Reload.sav`), the keep-alive save of a level change (`Kpalv.sav`), and the transition saves
(`Trans.sav` and the level files in `Working`; no retail level has a `TransitionArea`).

### Log at load

Before and after it reads a save file, the game logs the version of the save, the commit that
wrote it and the current build:

```text
Save: load Save/Player/SinglePlayer/Slot04/Slot04.sav, written with save version 71 by commit e68648c23-dirty on 2026-12-02T20:19:01Z. This build: save version 71, commit e68648c23-dirty
Save: loaded Save/Player/SinglePlayer/Slot04/Slot04.sav, the objects hold save version 71
```

- A save of a build before this feature has no `.build` file: the log says
  `no build file: the commit that wrote it is unknown`.
- `the objects hold save version N` is the version that the objects read from the save file.
- If the save version is higher than the version of the build, the log shows
  `Save: WARNING ... newer than version N of this build`. The build does not know the newer data:
  the load can fail or read wrong values.
- If `save_size` is not the size of the save, an older build wrote the save after the `.build`
  file. The log shows `Save: WARNING the build file of ... is old` and does not use its version.

Search a log with `grep -E "Save:|Tron (client|server):"`.
