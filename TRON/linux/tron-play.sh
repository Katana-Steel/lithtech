#!/bin/bash
# Play the Linux build from a web browser on this machine.
#   tron-play.sh start   start the game and open http://localhost:6080/vnc.html (TRON_ARGS adds game arguments)
#   tron-play.sh stop    stop the game
# The ports listen on 127.0.0.1 only. Sound streams as MP3 on a second port, about 1-2 s behind the picture.
# Mouse look stops when the browser pointer reaches the edge of the page; move it back to keep turning.
# TRON_ARCH=arm64|amd64 picks the build (default: this machine): build-tron-arm64 or build-tron.
set -euo pipefail

name=${TRON_PLAY_NAME:-tron-play}
repo=$(cd "$(dirname "$0")/../.." && pwd)
game_dir=${TRON_GAME_DIR:-$HOME/games/tron2}
port=${TRON_PLAY_PORT:-6080}
audio_port=${TRON_AUDIO_PORT:-6081}
. "$repo/platform/linux/tron-arch.sh"
run() { docker exec "$name" bash -c "export DISPLAY=:99; $1"; }

case "${1:-}" in
  start)
    docker rm -f "$name" >/dev/null 2>&1 || true
    docker run -d --name "$name" --platform "linux/$tron_arch" \
      -p "127.0.0.1:$port:6080" -p "127.0.0.1:$audio_port:6081" \
      ${LT_DEBUG_FPS:+-e LT_DEBUG_FPS=$LT_DEBUG_FPS} ${LT_TIMESCALE:+-e LT_TIMESCALE=$LT_TIMESCALE} \
      -v "$repo":/src -v "$game_dir":/game:ro -w "/src/$tron_build/rundir" \
      "$tron_image" sleep infinity >/dev/null
    run 'Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &'
    sleep 2
    run 'x11vnc -display :99 -forever -shared -nopw -localhost -quiet >/tmp/x11vnc.log 2>&1 &'
    run 'websockify --web /usr/share/novnc 6080 localhost:5900 >/tmp/websockify.log 2>&1 &'
    # The game plays into a null sink. ffmpeg streams the sink monitor as MP3; it serves one
    # listener per run, so the loop restarts it when the browser tab reconnects.
    run 'pulseaudio --start --exit-idle-time=-1 --disallow-exit >/tmp/pulse.log 2>&1;
         pactl load-module module-null-sink sink_name=game >/dev/null; pactl set-default-sink game'
    run 'nohup bash -c "while true; do ffmpeg -hide_banner -loglevel error -f pulse -i game.monitor -ac 2 -c:a libmp3lame -b:a 160k -f mp3 -content_type audio/mpeg -listen 1 http://0.0.0.0:6081/sound.mp3; sleep 1; done" >/tmp/ffmpeg.log 2>&1 &'
    # A small player page, served by websockify next to noVNC. It reconnects when the stream restarts.
    run 'cat > /usr/share/novnc/sound.html <<EOF
<!doctype html><meta charset="utf-8"><title>Tron 2.0 sound</title>
<body style="background:#111;color:#ddd;font:16px sans-serif;padding:24px">
<p>Sound of the game (1-2 s behind the picture). Press play if it does not start.</p>
<audio id="a" controls autoplay preload="none"></audio>
<script>const a=document.getElementById("a");a.src="http://"+location.hostname+":'"$audio_port"'/sound.mp3";a.onerror=()=>setTimeout(()=>{a.src=a.src.split("?")[0]+"?"+Date.now();a.play()},1500);</script>
</body>
EOF'
    # VNC sends absolute pointer positions: see LT_MOUSE_ABSOLUTE in runtime/kernel/src/sys/linux/client.cpp.
    run 'export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1) SDL_AUDIODRIVER=pulseaudio ALSOFT_DRIVERS=pulse LT_MOUSE_ABSOLUTE=1 LT_CONSOLE_STDERR=1 LT_DEBUG_ERRORS=1;
         nohup ./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez +ScreenGlowEnable 1 '"${TRON_ARGS:-}"' > lithtech.log 2>&1 &'
    url="http://localhost:$port/vnc.html?autoconnect=1&resize=scale"
    sound="http://localhost:$port/sound.html"
    echo "Game starting. Picture: $url"
    echo "Sound (open in a second tab, about 1-2 s behind the picture): $sound"
    if [ "${TRON_PLAY_OPEN:-1}" = 1 ] && command -v open >/dev/null; then open "$url"; open "$sound"; fi
    ;;
  stop)
    docker rm -f "$name" >/dev/null && echo stopped
    ;;
  *)
    sed -n 2,5p "$0"
    exit 1
    ;;
esac
