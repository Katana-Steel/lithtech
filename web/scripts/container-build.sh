#!/bin/bash
# Runs inside emscripten/emsdk (see web/build.sh).
set -euo pipefail
ROOT=/src
BUILD=/build
JOBS=${JOBS:-$(nproc)}

# pkgconf 1.8.1-2build1 is the Ubuntu 24.04 release version. The emsdk image has no pkg-config.
if ! command -v pkg-config >/dev/null; then
  (apt-get -qq update && DEBIAN_FRONTEND=noninteractive apt-get -qq install -y pkgconf=1.8.1-2build1) >/dev/null 2>&1
fi

if [ ! -f /deps/mpg123/lib/libmpg123.a ]; then
  "$ROOT/web/spikes/mp3-decode/fetch.sh" >/dev/null
  rm -rf /tmp/mpg123 && mkdir -p /tmp/mpg123
  tar xjf "$ROOT/web/spikes/mp3-decode/out/src/mpg123-1.33.7.tar.bz2" -C /tmp/mpg123 --strip-components=1
  (cd /tmp/mpg123 && emconfigure ./configure -q --host=wasm32-unknown-emscripten --prefix=/deps/mpg123 \
     --with-cpu=generic --disable-shared --enable-static --disable-components --enable-libmpg123 CFLAGS="-O2 -fPIC" \
     && emmake make -s -j"$JOBS" && emmake make -s install) >/dev/null 2>&1
fi

# The startup movies: FFmpeg with the Bink decoders, one side module (LGPL 2.1 or later).
if [ ! -f /deps/ffmpeg-bink/lib/libffmpeg-bink.so ]; then
  rm -rf /deps/ffmpeg-bink
  bash "$ROOT/docker/linux/ffmpeg-bink.sh" --wasm /deps/ffmpeg-bink /tmp/ffmpeg-bink-build >/tmp/ffmpeg-bink-build.log 2>&1 \
    || { tail -30 /tmp/ffmpeg-bink-build.log; exit 1; }
fi

# Direct3D 9 headers only, from the dxvk-native tag the Linux image builds (2021, zlib licence).
DXVK_TGZ=/deps/dxvk-native-1.9.2b.tar.gz
if [ ! -d /deps/dxvk-native/include ]; then
  curl -sSL -o $DXVK_TGZ https://github.com/Joshua-Ashton/dxvk-native/archive/refs/tags/native-1.9.2b.tar.gz
  echo "cc8779310632793f8ef3e9111584bcf3260d82f447ebed83dee91acf5af7ae71  $DXVK_TGZ" | sha256sum -c - >/dev/null
  rm -rf /deps/dxvk-native && mkdir -p /deps/dxvk-native
  tar xzf $DXVK_TGZ -C /deps/dxvk-native --strip-components=1 dxvk-native-native-1.9.2b/include
fi

if [ "${1:-}" = clean ]; then rm -rf $BUILD/* $BUILD/.[!.]* 2>/dev/null || true; shift; fi
if [ ! -f $BUILD/CMakeCache.txt ]; then
  cmake -S "$ROOT" -B $BUILD -DCMAKE_TOOLCHAIN_FILE="$ROOT/web/cmake/emscripten-toolchain.cmake" \
    -C "$ROOT/web/cmake/web-cache.cmake" -DMPG123_PREFIX=/deps/mpg123 -DDXVK_NATIVE_PREFIX=/deps/dxvk-native \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
fi
cmake -DFFMPEG_BINK_PREFIX=/deps/ffmpeg-bink -DWEB_SAFE_HEAP=${WEB_SAFE_HEAP:-OFF} -DWEB_LINE_TABLES=${WEB_LINE_TABLES:-OFF} \
  -DENABLE_NULL_RENDER=${WEB_NULL_RENDER:-OFF} -DWEB_WASM_EXCEPTIONS=${WEB_WASM_EXCEPTIONS:-ON} \
  -DWEB_DEBUG=${WEB_DEBUG:-OFF} -DWEB_OPT=${WEB_OPT:-O3} $BUILD >/dev/null
emmake make -C $BUILD -j"$JOBS" "$@"
# The engine loads the side module from its own folder. Ship the licence text beside it.
mkdir -p $BUILD/OUT
cp /deps/ffmpeg-bink/lib/libffmpeg-bink.so $BUILD/OUT/
cp /deps/ffmpeg-bink/share/ffmpeg/COPYING.LGPLv2.1 $BUILD/OUT/libffmpeg-bink.COPYING.LGPLv2.1
node "$ROOT/web/scripts/brotli.mjs" $BUILD
