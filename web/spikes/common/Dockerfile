# Playwright 1.65.1, published 2026-11-13 (npm and MCR).
FROM mcr.microsoft.com/playwright:v1.65.1-noble@sha256:1507cbfc550a63a6b7396791ca4f00df17beb56342d2447b3f106c306f525579
# PulseAudio with a null sink gives Firefox an audio device (published 2025-01-07).
RUN apt-get update && apt-get install -y --no-install-recommends \
      pulseaudio=1:16.1+dfsg1-2ubuntu10.1 && rm -rf /var/lib/apt/lists/*
WORKDIR /opt/pw
RUN npm init -y >/dev/null && npm install --save-exact playwright@1.65.1 && npm ls playwright
COPY entrypoint.sh /usr/local/bin/spike-entrypoint
ENTRYPOINT ["/usr/local/bin/spike-entrypoint"]
WORKDIR /spikes
