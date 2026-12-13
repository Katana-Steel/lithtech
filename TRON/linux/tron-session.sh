#!/bin/bash
# Interactive headless session for play tests.
#   tron-session.sh start                 start the container and the game (TRON_ARGS adds game arguments)
#   tron-session.sh shot <name>           save a screenshot to <build dir>/shots/<name>.png
#   tron-session.sh click <x> <y>         left click at a point of the 1024x768 screen
#   tron-session.sh key <keys...>         send keys (xdotool names: Return Escape Up w ...)
#   tron-session.sh hold <key> <seconds>  hold a key down
#   tron-session.sh log [lines]           show the end of the game log
#   tron-session.sh alive                 print whether the game process still runs
#   tron-session.sh bt                    print the frames of the last crash from <build dir>/rundir/core
#   tron-session.sh stop                  stop the container
# TRON_ARCH=arm64|amd64 picks the build (default: this machine): build-tron-arm64 or build-tron.
set -euo pipefail

name=${TRON_SESSION:-tron-session}
repo=$(cd "$(dirname "$0")/../.." && pwd)
game_dir=${TRON_GAME_DIR:-$HOME/games/tron2}
. "$repo/platform/linux/tron-arch.sh"
run() { docker exec "$name" bash -c "export DISPLAY=:99; $1"; }

case "${1:-}" in
  start)
    docker rm -f "$name" >/dev/null 2>&1 || true
    docker run -d --name "$name" --platform "linux/$tron_arch" \
      -e LT_CONSOLE_STDERR=1 -e LT_DEBUG_ERRORS=1 -e LT_DEBUG_CRASH=1 ${LT_DEBUG_INPUT:+-e LT_DEBUG_INPUT=$LT_DEBUG_INPUT} ${LT_DEBUG_SPRITES:+-e LT_DEBUG_SPRITES=$LT_DEBUG_SPRITES} ${LT_DEBUG_TARGET:+-e LT_DEBUG_TARGET=$LT_DEBUG_TARGET} ${LT_DEBUG_DIALOGUE:+-e LT_DEBUG_DIALOGUE=$LT_DEBUG_DIALOGUE} ${LT_DEBUG_COMMANDS:+-e LT_DEBUG_COMMANDS=$LT_DEBUG_COMMANDS} ${LT_DEBUG_FPS:+-e LT_DEBUG_FPS=$LT_DEBUG_FPS} ${LT_TIMESCALE:+-e LT_TIMESCALE=$LT_TIMESCALE} ${LT_DEBUG_ANIM:+-e LT_DEBUG_ANIM=$LT_DEBUG_ANIM} ${LT_DEBUG_ATTACHFX:+-e LT_DEBUG_ATTACHFX=$LT_DEBUG_ATTACHFX} ${LT_DEBUG_MODELKEYS:+-e LT_DEBUG_MODELKEYS=$LT_DEBUG_MODELKEYS} ${LT_DEBUG_CMDFILE:+-e LT_DEBUG_CMDFILE=$LT_DEBUG_CMDFILE} ${LT_DEBUG_INPUTFILE:+-e LT_DEBUG_INPUTFILE=$LT_DEBUG_INPUTFILE} ${LT_DEBUG_DAMAGE:+-e LT_DEBUG_DAMAGE=$LT_DEBUG_DAMAGE} ${LT_DEBUG_AI:+-e LT_DEBUG_AI=$LT_DEBUG_AI} ${LT_DEBUG_CLIENTFX:+-e LT_DEBUG_CLIENTFX=$LT_DEBUG_CLIENTFX} ${LT_DEBUG_LIGHTCYCLE:+-e LT_DEBUG_LIGHTCYCLE=$LT_DEBUG_LIGHTCYCLE} ${LT_DEBUG_UTILITY:+-e LT_DEBUG_UTILITY=$LT_DEBUG_UTILITY} ${LT_LC_AUTOPILOT:+-e LT_LC_AUTOPILOT=$LT_LC_AUTOPILOT} ${LT_DEBUG_LC_HALFLENGTH:+-e LT_DEBUG_LC_HALFLENGTH=$LT_DEBUG_LC_HALFLENGTH} ${LT_LC_ROUTE:+-e LT_LC_ROUTE=$LT_LC_ROUTE} \
      -v "$repo":/src -v "$game_dir":/game:ro -w "/src/$tron_build/rundir" \
      "$tron_image" sleep infinity >/dev/null
    run 'Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &'
    sleep 2
    run 'export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1) SDL_AUDIODRIVER=dummy ALSOFT_DRIVERS=null;
         rm -f core; ulimit -c unlimited;
         nohup ./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez '"${TRON_ARGS:-}"' > lithtech.log 2>&1 &'
    echo started
    ;;
  shot)
    mkdir -p "$repo/$tron_build/shots"
    run "import -window root /src/$tron_build/shots/$2.png"
    echo "$tron_build/shots/$2.png"
    ;;
  click)
    run "xdotool mousemove $2 $3 && sleep 0.2 && xdotool mousedown 1 && sleep 0.1 && xdotool mouseup 1"
    ;;
  key)
    shift
    for k in "$@"; do run "xdotool keydown $k && sleep 0.12 && xdotool keyup $k"; sleep 0.3; done
    ;;
  hold)
    run "xdotool keydown $2 && sleep $3 && xdotool keyup $2"
    ;;
  log)
    run "grep -a -v '^warn:' lithtech.log | tail -${2:-30}"
    ;;
  alive)
    run 'ps -o stat= -C Lithtech | grep -qv Z && echo alive || echo dead'
    ;;
  bt)
    if [ "$tron_arch" = arm64 ]; then
      run "gdb -batch -q -ex 'bt ${2:-40}' ./Lithtech core 2>&1 | grep '^#'"
      exit
    fi
    node "$repo/platform/linux/rosetta-core-frames.mjs" "$repo/$tron_build/rundir/core" "${2:-40}" |
      while read -r file offset; do
        case "$file" in
          /*) printf '%s %s ' "${file##*/}" "$offset"
              run "addr2line -f -C -e $file $offset | head -1" ;;
          *) echo "$file $offset" ;;
        esac
      done
    ;;
  stop)
    docker rm -f "$name" >/dev/null && echo stopped
    ;;
  *)
    sed -n 2,10p "$0"
    exit 1
    ;;
esac
