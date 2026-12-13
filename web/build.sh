#!/bin/bash
# Builds the browser version of the engine and Tron game code in the pinned emsdk image.
#   web/build.sh            configure (first time) and build
#   web/build.sh clean      remove the build volume content first
# The build tree lives in the Docker volume web-engine-build, mounted at /build.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
git -C "$ROOT" submodule update --init json cppcodec >/dev/null
# git in the container cannot read the .git of a worktree, so the commit comes from the host.
LT_GIT_COMMIT="$("$ROOT/TRON/tools/build/git-commit.sh")"
export LT_GIT_COMMIT
docker run --rm --name "web-engine-build-$$" -e WEB_SAFE_HEAP -e WEB_LINE_TABLES -e WEB_NULL_RENDER -e WEB_WASM_EXCEPTIONS -e WEB_DEBUG -e WEB_OPT -e JOBS -e LT_GIT_COMMIT -v "$ROOT":/src \
  -v web-engine-emcache:/emsdk/upstream/emscripten/cache -v web-engine-deps:/deps -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build \
  -w /src emscripten/emsdk:7.0.1-arm64 web/scripts/container-build.sh "$@"
