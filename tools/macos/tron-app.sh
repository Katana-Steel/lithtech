#!/bin/bash
# Usage: tron-app.sh <build dir> <Tron 2.0 install dir> <run dir> [app path]
# Makes a Tron.app that starts the game in the run dir (make the run dir first with tron-rundir.sh).
# The bundle holds links to the build, a launcher script and an icon made from the retail Tron.exe and Game.rez.
# Nothing of the retail data goes into the repository.
set -euo pipefail

build=$(cd "$1" && pwd)
game=$(cd "$2" && pwd)
rundir=$(cd "$3" && pwd)
app=${4:-$(dirname "$rundir")/Tron.app}
tools=$(cd "$(dirname "$0")" && pwd)

[ -x "$rundir/Lithtech" ] || { echo "No Lithtech in $rundir: run tron-rundir.sh first" >&2; exit 1; }

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"

# dyld resolves @executable_path through the links, so ANGLE and FFmpeg load from the build dir.
for f in Lithtech libEGL.dylib libGLESv2.dylib $(cd "$build/OUT" && ls libav*.dylib 2>/dev/null); do
  ln -s "$build/OUT/$f" "$app/Contents/MacOS/$f"
done

cat > "$app/Contents/MacOS/Tron" <<EOF
#!/bin/bash
cd "$rundir"
exec "\$(dirname "\$0")/Lithtech" -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez "\$@"
EOF
chmod +x "$app/Contents/MacOS/Tron"

cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>Tron 2.0</string>
  <key>CFBundleDisplayName</key><string>Tron 2.0</string>
  <key>CFBundleIdentifier</key><string>org.lithtech.tron2</string>
  <key>CFBundleExecutable</key><string>Tron</string>
  <key>CFBundleIconFile</key><string>Tron</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

# Icon: the 16 and 32 pixel sizes use the 32x32 icon of the retail Tron.exe.
# The larger sizes use the disc of the retail help image HelpImg_Disc.dtx (196x196 pixels).
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
node "$tools/pe-icon.mjs" "$game/Tron.exe" "$work/tron.ico"
sips -s format png "$work/tron.ico" --out "$work/small.png" >/dev/null
node "$tools/rez-dtx.mjs" "$game/Game.rez" Interface/HUD/HelpImages/HelpImg_Disc.dtx "$work/disc.tga"
sips -s format png "$work/disc.tga" --out "$work/disc.png" >/dev/null
sips -c 196 196 --cropOffset 30 15 "$work/disc.png" --out "$work/large.png" >/dev/null
mkdir "$work/Tron.iconset"
icon() { sips -z $2 $2 "$work/$1.png" --out "$work/Tron.iconset/$3.png" >/dev/null; }
for size in 16 32; do
  icon small $size icon_${size}x${size}
  icon small $((size * 2)) icon_${size}x${size}@2x
done
for size in 128 256 512; do
  icon large $size icon_${size}x${size}
  icon large $((size * 2)) icon_${size}x${size}@2x
done
iconutil -c icns "$work/Tron.iconset" -o "$app/Contents/Resources/Tron.icns"

echo "App ready: $app"
