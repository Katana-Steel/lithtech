#!/bin/bash
# Usage (in the container): tron-bot.sh <run dir> [Lithtech arguments...]
# Starts the game on a virtual X display with Mesa software Vulkan (lavapipe), for the test bot driver:
#   node tools/tron/testbot.mjs --docker arm64|amd64 ...
# The driver passes LT_TESTBOT and the other variables, and mounts the repository at its host path.
set -uo pipefail
rundir=$1
shift

export DISPLAY=:99
export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)
export SDL_AUDIODRIVER=dummy
export ALSOFT_DRIVERS=null
export DXVK_LOG_LEVEL=${DXVK_LOG_LEVEL:-warn}

Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &
sleep 2
cd "$rundir"
exec ./Lithtech "$@"
