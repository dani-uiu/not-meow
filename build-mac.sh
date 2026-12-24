#!/bin/sh
# Builds Not Meow.app (Apple silicon and Intel in one) and NotMeow-mac.zip.
# Needs the Xcode command line tools: xcode-select --install
set -e
cd "$(dirname "$0")"
VERSION="${VERSION:-0.4.0}"
APP="build/Not Meow.app"
rm -rf build && mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"

SRC="src/mac/main.m src/app.c src/ui.c src/model.c src/gfx.c src/font.c src/sprites.c src/totp.c src/json.c src/canvas.c src/ical.c src/checks.c src/bridge.c src/update.c src/shop.c src/groups.c src/repeat.c src/history.c src/notice.c src/vendor/qrcodegen.c"

clang -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 -O2 -std=gnu11 -fobjc-arc \
      -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-deprecated-declarations \
      $SRC -o "$APP/Contents/MacOS/NotMeow" \
      -framework Cocoa -framework QuartzCore -framework UniformTypeIdentifiers -framework UserNotifications -weak_framework ServiceManagement

sed "s/VERSION/$VERSION/g" res/mac/Info.plist > "$APP/Contents/Info.plist"
cp res/notmeow.icns "$APP/Contents/Resources/notmeow.icns"
cp res/mac/status_*.png "$APP/Contents/Resources/"
printf 'APPL????' > "$APP/Contents/PkgInfo"

codesign --force --deep -s - "$APP"      # no Apple developer account: signed only by itself
(cd build && ditto -c -k --keepParent "Not Meow.app" NotMeow-mac.zip)
ls -l build/NotMeow-mac.zip "$APP/Contents/MacOS/NotMeow"
