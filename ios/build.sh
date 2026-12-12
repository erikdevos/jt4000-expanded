#!/usr/bin/env bash
# Builds the iPhone app as an unsigned .ipa: build/ios/JT4000Editor-unsigned.ipa.
#
# Needs a Mac with Xcode (the iPhone SDK) and the editor as a site in build/site (`just site`). It is
# built here without an Xcode project: the app is one folder (a Swift program, the editor files, an
# Info.plist, the icons) that a sideloading tool signs with your own Apple ID.
#
#   NO_COMPILE=1 ios/build.sh      only assemble and pack the folder, to check the packing without Xcode
set -euo pipefail
cd "$(dirname "$0")/.."

SITE="${SITE:-build/site}"
OUT="${1:-build/ios}"
NAME=JT4000Editor
APP="$OUT/Payload/$NAME.app"

[ -f "$SITE/index.html" ] || { echo "error: $SITE/index.html is missing: run 'just site' first" >&2; exit 1; }
[ -f "$SITE/expanded.wasm" ] || { echo "error: $SITE/expanded.wasm is missing: the app would have no simulator" >&2; exit 1; }

rm -rf "$OUT" && mkdir -p "$APP"

if [ -z "${NO_COMPILE:-}" ]; then
  SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
  xcrun --sdk iphoneos swiftc -O -parse-as-library -module-name "$NAME" -sdk "$SDK" \
    -target arm64-apple-ios16.0 \
    ios/Shared/*.swift ios/App/*.swift -o "$APP/$NAME" \
    -framework UIKit -framework WebKit -framework CoreMIDI -framework AVFoundation -framework Network
else
  echo "NO_COMPILE: no program in the app, packing only"
fi

cp -R "$SITE" "$APP/Editor"
cp ios/Shared/webmidi-polyfill.js "$APP/"
cp ios/App/Info.plist "$APP/Info.plist"
# icons: the name is what Info.plist lists, the size is in the name of the file
cp ios/App/icons/AppIcon-120.png "$APP/AppIcon60x60@2x.png"
cp ios/App/icons/AppIcon-180.png "$APP/AppIcon60x60@3x.png"
cp ios/App/icons/AppIcon-152.png "$APP/AppIcon76x76@2x~ipad.png"
cp ios/App/icons/AppIcon-167.png "$APP/AppIcon83.5x83.5@2x~ipad.png"

(cd "$OUT" && zip -qr "$NAME-unsigned.ipa" Payload)
echo "built $OUT/$NAME-unsigned.ipa ($(du -h "$OUT/$NAME-unsigned.ipa" | cut -f1))"
