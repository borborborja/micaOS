#!/usr/bin/env bash
# Requires the full Apple SDKs in the selected Xcode installation. No signing.
set -euo pipefail
cd "$(dirname "$0")/.."
for sdk in iphonesimulator watchsimulator;do
  xcrun --sdk "$sdk" --show-sdk-path
done
build=(-project companion/apple/MicaPocket.xcodeproj -configuration Release -derivedDataPath "$PWD/build/ios" CODE_SIGNING_ALLOWED=NO)
xcodebuild "${build[@]}" -scheme MicaWrist -destination 'generic/platform=watchOS Simulator' build
xcodebuild "${build[@]}" -scheme MicaPocket -destination 'generic/platform=iOS Simulator' build
app='build/ios/Build/Products/Release-iphonesimulator/MicaPocket.app'
wrist="$app/Watch/MicaWrist.app"
[[ -x "$app/MicaPocket" && -x "$wrist/MicaWrist" ]]
python3 -B tools/diary.py build/ios/expected-Calendari.html
cmp build/ios/expected-Calendari.html "$app/Calendari.html"
python3 -B tools/atelier.py build/ios/expected-Taller.html
cmp build/ios/expected-Taller.html "$app/Taller.html"
phone_id=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$app/Info.plist")
[[ "$phone_id" == "$(/usr/libexec/PlistBuddy -c 'Print :WKCompanionAppBundleIdentifier' "$wrist/Info.plist")" ]]
echo "Mica Pocket + Mica Wrist · both simulators built, current workshop verified and companion embedded."
