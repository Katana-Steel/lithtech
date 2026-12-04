#!/bin/bash
# Boots the web build in Node inside the emsdk image, with the retail files mounted read-only.
#   web/run/boot-node.sh [seconds] [extra engine arguments...]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SECONDS_TO_RUN=${1:-60}
shift || true
GAME_DIR=${TRON_GAME_DIR:-$HOME/games/tron2}
docker run --rm --name "web-engine-node-$$" -v "$ROOT":/src:ro -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build:ro -v "$GAME_DIR":/game:ro \
  -w /src/web/run emscripten/emsdk:7.0.1-arm64 \
  timeout --signal=KILL "$SECONDS_TO_RUN" node --stack-size=4096 boot-node.mjs /build /game "$@"
