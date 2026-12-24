#!/bin/bash
set -euo pipefail
app=AirPlayMath.app
arch=$(uname -m)
zip="$PWD/build/AirPlayMath-macOS-$arch.zip"
(cd build/native && ditto -c -k --sequesterRsrc --keepParent "$app" "$zip")
check=$(mktemp -d)
ditto -x -k "$zip" "$check"
cd "$check"
codesign --verify --deep --strict "$app"
plutil -lint "$app/Contents/Info.plist"
exe="$app/Contents/MacOS/AirPlayMath"
file "$exe"
export QT_LOGGING_RULES="qt.qpa.plugin=true"
export GST_DEBUG=2
"$exe" --self-test
"$exe" --receiver-test
shasum -a 256 "$zip"
