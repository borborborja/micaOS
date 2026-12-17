#!/usr/bin/env bash
# Build the native macOS app with Command Line Tools. Xcode is only needed for iOS.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$PWD/build/apple"
app="$out/Mica Pocket.app"
icons="$out/AppIcon.iconset"
mkdir -p "$icons" "$app/Contents/MacOS" "$app/Contents/Resources"
src=companion/apple
python3 tools/diary.py "$app/Contents/Resources/Calendari.html"
python3 tools/atelier.py "$app/Contents/Resources/Taller.html"
cp "$src/Resources/Mac.plist" "$app/Contents/Info.plist"
for size in 16 32 128 256 512; do
  for scale in 1 2; do
    suffix=""
    if [[ $scale == 2 ]]; then suffix=@2x; fi
    sips -Z $((size * scale)) "$src/Resources/Assets.xcassets/AppIcon.appiconset/AppIcon.png" \
      --out "$icons/icon_${size}x${size}${suffix}.png" >/dev/null
  done
done
iconutil -c icns "$icons" -o "$app/Contents/Resources/AppIcon.icns"
products=()
for arch in ${MICA_APPLE_ARCHS:-arm64 x86_64}; do
  xcrun swiftc -swift-version 5 -parse-as-library -O -whole-module-optimization -target "$arch-apple-macos14.0" \
    -module-name MicaPocket "$src"/*.swift -o "$out/MicaPocket-$arch"
  products+=("$out/MicaPocket-$arch")
done
xcrun lipo -create "${products[@]}" -output "$app/Contents/MacOS/MicaPocket"
codesign --force --options runtime --sign "${MICA_MAC_SIGN_ID:--}" "$app"
codesign --verify --deep --strict --verbose=2 "$app"
file "$app/Contents/MacOS/MicaPocket"
ditto -c -k --norsrc --keepParent "$app" "$out/Mica-Pocket-macOS.zip"
echo "$out/Mica-Pocket-macOS.zip"
