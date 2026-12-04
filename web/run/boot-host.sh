#!/bin/bash
# Boots the web build in the installed Google Chrome on this Mac: headed, on the real GPU.
#   web/run/boot-host.sh [seconds] [scenario]
# HOST_BROWSER=firefox uses the installed Firefox over WebDriver BiDi instead; it takes the focus.
# Chrome starts in the background (`open -g`) with its own profile, so it does not take the focus and
# does not touch the owner's profile. The page server listens on 127.0.0.1 only.
# Needs Playwright on the host: PLAYWRIGHT_DIR is the folder above node_modules/playwright.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SECONDS_TO_RUN=${1:-90}
SCENARIO=${2:-boot}
GAME_DIR=${TRON_GAME_DIR:-$HOME/games/tron2}
EXPORT=${WEB_HOST_BUILD:-/tmp/web-engine-host-build}
CHROME=${CHROME_BINARY:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}
: "${PLAYWRIGHT_DIR:?set PLAYWRIGHT_DIR to the folder that holds node_modules/playwright}"

# Copies the five files that the page loads out of the build volume, with their brotli copies if the
# build wrote them. -p keeps the times: the server sends a copy only if it is not older than its file.
rm -rf "$EXPORT" && mkdir -p "$EXPORT"
docker run --rm --name "web-engine-export-$$" -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build:ro -v "$EXPORT":/out \
  emscripten/emsdk:7.0.1-arm64 bash -c 'cd /build && for f in OUT/Lithtech.mjs OUT/Lithtech.wasm OUT/libffmpeg-bink.so OUT/libffmpeg-bink.COPYING.LGPLv2.1 \
    NOLF2/ClientShellDLL/TRON/libCShell.so NOLF2/ObjectDLL/TRON/libObject.lto NOLF2/ClientFxDLL/libClientFx.fxd; do
      cp -p --parents "$f" /out/; [ -f "$f.br" ] && cp -p --parents "$f.br" /out/; done; true'

mkdir -p "$ROOT/web/run/out/$SCENARIO"
cd "$ROOT/web/run"
if [ "${HOST_BROWSER:-chrome}" = firefox ]; then
  # A second Firefox hands over to the owner's running Firefox and exits; MOZ_NO_REMOTE keeps it apart.
  export BROWSER_FIREFOX=1 MOZ_NO_REMOTE=1 BROWSER_PROFILE=${BROWSER_PROFILE:-/tmp/web-engine-firefox-profile}
else
  export BROWSER_CDP="$CHROME" BROWSER_PROFILE=${BROWSER_PROFILE:-/tmp/web-engine-chrome-profile}
fi
PAGE_PORT=${PAGE_PORT:-38778} \
  PLAYWRIGHT_DIR="$PLAYWRIGHT_DIR" node boot-browser.mjs "$EXPORT" "$GAME_DIR" "$SECONDS_TO_RUN" \
  "$ROOT/web/run/out/$SCENARIO/browser.log" "$SCENARIO" "$ROOT/web/run/out/$SCENARIO"
