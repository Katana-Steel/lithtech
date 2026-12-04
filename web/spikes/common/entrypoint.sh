#!/bin/sh
pulseaudio --daemonize=yes --exit-idle-time=-1 --system=false -n \
  --load="module-null-sink sink_name=null" --load="module-native-protocol-unix" >/dev/null 2>&1 || true
exec "$@"
