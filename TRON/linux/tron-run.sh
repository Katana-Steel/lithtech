#!/bin/bash
# Usage: tron-run.sh [<run dir>] <seconds> [Lithtech arguments...]
# Starts Tron 2.0 on a virtual X display with Mesa software Vulkan (lavapipe),
# takes a screenshot after <seconds>, then stops the game.
# Without <run dir>, it uses the run dir of the build for TRON_ARCH (default: this machine).
set -uo pipefail

if [[ $1 =~ ^[0-9]+$ ]]; then
  . "$(dirname "$0")/tron-arch.sh"
  rundir=$(cd "$(dirname "$0")/../.." && pwd)/$tron_build/rundir
else
  rundir=$1
  shift
fi
seconds=$1
shift

export DISPLAY=:99
export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)
export SDL_AUDIODRIVER=dummy
export ALSOFT_DRIVERS=null
export DXVK_LOG_LEVEL=${DXVK_LOG_LEVEL:-warn}
if [ -n "${CRASHTRACE:-}" ]; then export LD_PRELOAD=$CRASHTRACE; fi

Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &
xvfb=$!
sleep 2

cd "$rundir"
./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez "$@" > lithtech.log 2>&1 &
game=$!

for _ in $(seq "$seconds"); do
  kill -0 "$game" 2>/dev/null || break
  sleep 1
done

import -window root screenshot.png 2>/dev/null
if kill -0 "$game" 2>/dev/null; then
  echo "game still running after ${seconds}s"
  kill "$game"; sleep 1; kill -9 "$game" 2>/dev/null
else
  wait "$game"; echo "game exited with code $?"
fi
kill "$xvfb" 2>/dev/null
tail -40 lithtech.log
