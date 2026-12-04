# Shared harness for the phase 0 browser spikes

- `Dockerfile`: the spike image `web-browser-spikes:1.65.1-2`.
  - Base `mcr.microsoft.com/playwright:v1.65.1-noble`, pinned by digest `sha256:1507cbfc550a63a6b7396791ca4f00df17beb56342d2447b3f106c306f525579`. It was published on 2026-11-13 (npm `playwright@1.65.1`: 2026-11-13).
  - npm `playwright@1.65.1`, the same version as the image.
  - `pulseaudio=1:16.1+dfsg1-2ubuntu10.1` (Ubuntu noble-updates, published 2025-01-07). It has a null sink, because Firefox keeps its `AudioContext` suspended when no sound server exists.

    Its dependencies are not pinned: apt chose them at build time. That build added these 9 packages:
    - `pulseaudio-utils 1:16.1+dfsg1-2ubuntu10.1`
    - `libasound2-plugins 1.2.7.1-1ubuntu5`
    - `libfftw3-single3 3.3.10-1ubuntu3`
    - `libltdl7 2.4.7-7build1`
    - `libsnapd-glib-2-1 1.64-0ubuntu5`
    - `libspeexdsp1 1.2.1-1ubuntu3`
    - `libtdb1 1.4.10-1build1`
    - `libwrap0 7.6.q-33`

    Their publication dates were not checked one by one.
- Browser engines in that image: Chromium 159.0.8154.6, Firefox 159.0, WebKit 27.2 (the Playwright Linux build of WebKit, not Safari).
- `run.sh <spike> <cmd…>`: runs a command in a container named `web-browser-<spike>`, which uses these mounts:
  - `web/spikes` at `/spikes`;
  - the named volume `web-browser-data` at `/data`, for generated files and browser profiles.

  The container publishes no port. The page server and the browsers run in the same container on 127.0.0.1.
- `server.mjs`: a static server that sends `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`.
- `browsers.mjs`: launches each engine.
  - It uses a persistent profile by default. Ephemeral WebKit contexts have no OPFS.
  - Chromium uses SwiftShader, and its fake audio output.
  - Firefox uses PulseAudio.

Run headed with `xvfb-run -a` inside the container. In Docker, WebGL is always software (SwiftShader or llvmpipe).

The browser profiles were cleared once with a throwaway `alpine:3.20` container. That tag floats and is not pinned. It ran only `rm -rf` on the data volume.
