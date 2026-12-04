#!/bin/bash
# Boots the web build in headless Chromium (engine in a Worker) inside the Playwright image.
#   web/run/boot-browser.sh [seconds] [scenario]
# Scenarios are in web/run/scenarios.mjs. Screenshots go to web/run/out/<scenario>/.
# The page server listens on 127.0.0.1 inside the container. No port is published.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SECONDS_TO_RUN=${1:-90}
SCENARIO=${2:-boot}
GAME_DIR=${TRON_GAME_DIR:-$HOME/games/tron2}
IMAGE=web-browser-spikes:1.65.1-2
docker image inspect "$IMAGE" >/dev/null 2>&1 || docker build -t "$IMAGE" "$ROOT/web/spikes/common"
mkdir -p "$ROOT/web/run/out/$SCENARIO"
docker run --rm --init --name "web-engine-browser-$$" --shm-size=2g -e CHROMIUM_ARGS -e BROWSER_PROFILE -e PAGE_PORT -e PAGE_QUERY -e DEBUG \
  -v "$ROOT/web/run":/src/web/run -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build:ro -v "$GAME_DIR":/game:ro \
  ${WEB_PROFILE_VOLUME:+-v "$WEB_PROFILE_VOLUME":/profile} \
  -w /src/web/run "$IMAGE" node boot-browser.mjs /build /game "$SECONDS_TO_RUN" \
  "/src/web/run/out/$SCENARIO/browser.log" "$SCENARIO" "/src/web/run/out/$SCENARIO"
