#!/bin/bash
# Usage: tron-rundir.sh [<build dir> <Tron 2.0 install dir> <run dir>]
# Links the Linux build and the retail Tron 2.0 data into one run dir.
# The retail data stays in place. The run dir only holds links and copies of the config files.
# Without arguments, it uses the build for TRON_ARCH (default: this machine), /game and <build dir>/rundir.
set -euo pipefail

if [ $# -eq 0 ]; then
  . "$(dirname "$0")/tron-arch.sh"
  build=$(cd "$(dirname "$0")/../.." && pwd)/$tron_build
  set -- "$build" /game "$build/rundir"
fi
build=$(realpath "$1")
game=$(realpath "$2")
dest=$3

mkdir -p "$dest/Game"
cd "$dest"

ln -sf "$build/OUT/Lithtech" Lithtech
ln -sf "$build/NOLF2/ClientRes/TRON/libCRes.so" libCRes.so
ln -sf "$build/NOLF2/ServerRes/TRON/libSRes.so" libSRes.so
ln -sf "$build/NOLF2/ClientShellDLL/TRON/libCShell.so" libCShell.so
ln -sf "$build/libs/ServerDir/libServerDir.so" libServerDir.so
ln -sf "$build/NOLF2/ObjectDLL/TRON/libObject.lto" Game/libObject.lto
ln -sf "$build/NOLF2/ClientFxDLL/libClientFx.fxd" Game/libClientFx.fxd
ln -sf Game/libObject.lto libObject.lto
ln -sf Game/libClientFx.fxd libClientFx.fxd

# The Linux client opens these four names in lower case.
ln -sf "$game/Engine.REZ" engine.rez
ln -sf "$game/Game.rez" game.rez
ln -sf "$game/Game2.rez" game2.rez
ln -sf "$game/Sound.rez" sound.rez
# GameDLL.rez holds the retail CRES.DLL. The client reads the dialogue text from its string table.
for patch in GameDLL.rez Gamep3.rez Gamep4.rez gamep5.rez gamep6.rez; do
  ln -sf "$game/$patch" "$patch"
done
# The startup movies. The game opens Movies\DisnLogo.bik and the others relative to the run dir.
ln -sfn "$game/Movies" Movies

[ -f autoexec.cfg ] || cp "$game/autoexec.cfg" autoexec.cfg
[ -d Profiles ] || cp -r "$game/Profiles" Profiles

echo "Run dir ready: $dest"
