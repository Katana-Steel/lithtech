#!/bin/bash
# Serves the web build on this Mac for a test by hand, until Ctrl+C.
#   web/run/serve-host.sh [port]        # default 38790; open http://127.0.0.1:<port>/index.html
# The server listens on 127.0.0.1 only. The page reads the retail files from the folder that the player picks.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PORT=${1:-38790}
EXPORT=${WEB_HOST_BUILD:-/tmp/web-engine-host-build}

rm -rf "$EXPORT" && mkdir -p "$EXPORT"
docker run --rm --name "web-engine-export-$$" -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build:ro -v "$EXPORT":/out \
  emscripten/emsdk:7.0.1-arm64 bash -c 'cd /build && for f in OUT/Lithtech.mjs OUT/Lithtech.wasm OUT/libffmpeg-bink.so OUT/libffmpeg-bink.COPYING.LGPLv2.1 \
    NOLF2/ClientShellDLL/TRON/libCShell.so NOLF2/ObjectDLL/TRON/libObject.lto NOLF2/ClientFxDLL/libClientFx.fxd; do
      cp -p --parents "$f" /out/; [ -f "$f.br" ] && cp -p --parents "$f.br" /out/; done; true'

cd "$ROOT/web/run"
exec node --input-type=module -e "
import path from 'node:path';
import { serve } from './serve.mjs';
const here = process.cwd();
const { origin } = await serve({ '/build/': '$EXPORT', '/run/': here, '/': path.join(here, 'browser') }, $PORT);
console.log('serve: open ' + origin + '/index.html (Ctrl+C stops the server)');
"
