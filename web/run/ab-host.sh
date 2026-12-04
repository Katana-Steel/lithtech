#!/bin/bash
# Runs one scenario in two installed Chromes at the same time, one per arm, to compare two settings.
#   web/run/ab-host.sh <seconds> <scenario> <query A> <query B>
# The two arms share the load of the machine, so their ratio holds when the load changes.
# Each arm has its own profile, CDP port, page port and log: web/run/out/<scenario>-ab/{a,b}.log.
# CHROMIUM_ARGS and HOST_WINDOW apply to both arms. Needs PLAYWRIGHT_DIR, as boot-host.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SECONDS_TO_RUN=$1 SCENARIO=$2 QUERY_A=$3 QUERY_B=$4
GAME_DIR=${TRON_GAME_DIR:-$HOME/games/tron2}
EXPORT=${WEB_HOST_BUILD:-/tmp/web-engine-host-build}
CHROME=${CHROME_BINARY:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}
PROFILE_BASE=${AB_PROFILE_BASE:-/tmp/web-engine-chrome-ab}
: "${PLAYWRIGHT_DIR:?set PLAYWRIGHT_DIR to the folder that holds node_modules/playwright}"

rm -rf "$EXPORT" && mkdir -p "$EXPORT"
docker run --rm --name "web-engine-export-$$" -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build:ro -v "$EXPORT":/out \
  emscripten/emsdk:7.0.1-arm64 bash -c 'cd /build && for f in OUT/Lithtech.mjs OUT/Lithtech.wasm OUT/libffmpeg-bink.so OUT/libffmpeg-bink.COPYING.LGPLv2.1 \
    NOLF2/ClientShellDLL/TRON/libCShell.so NOLF2/ObjectDLL/TRON/libObject.lto NOLF2/ClientFxDLL/libClientFx.fxd; do
      cp -p --parents "$f" /out/; [ -f "$f.br" ] && cp -p --parents "$f.br" /out/; done; true'

OUT="$ROOT/web/run/out/$SCENARIO-ab"
mkdir -p "$OUT/a" "$OUT/b"
cd "$ROOT/web/run"
arm() {
  BROWSER_CDP="$CHROME" BROWSER_PROFILE="$PROFILE_BASE-$1" CDP_PORT=$2 PAGE_PORT=$3 PAGE_QUERY="$4" \
    node boot-browser.mjs "$EXPORT" "$GAME_DIR" "$SECONDS_TO_RUN" "$OUT/$1.log" "$SCENARIO" "$OUT/$1" | tail -1
}
arm a 39301 38781 "$QUERY_A" &
PID_A=$!
arm b 39302 38782 "$QUERY_B" &
PID_B=$!
STATUS=0
wait $PID_A || STATUS=1
wait $PID_B || STATUS=1
exit $STATUS
