#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -f build/apple/voice.dat || ! -f build/test.ogg ]]; then tools/check_native.sh --audio-only; fi
swift=(xcrun swiftc -parse-as-library -swift-version 5 -target "$(uname -m)-apple-macos14.0")
src=companion/apple
common=("$src"/{Character,Sound,Wire,PocketRelay,Assistant,LocalAction,Link,Agenda,CalendarPage,Wake,Library}.swift)
scene=("$src"/{Sculpture,Stage}.swift)
watch=("$src"/{Character,Seed,WristLink}.swift "$src"/Watch/*.swift)
plutil -lint "$src"/Resources/{Mac,iOS}.plist "$src"/Watch/{Watch.entitlements,Watch.plist} "$src"/MicaPocket.xcodeproj/project.pbxproj
# Parse the native branches without claiming a watchOS or iOS build.
xcrun swiftc -frontend -parse -target arm64-apple-watchos10.0 -D MICA_HEALTH "${watch[@]}"
xcrun swiftc -frontend -parse -target arm64-apple-ios17.0 "$src"/*.swift
sdk="$(xcrun --sdk macosx --show-sdk-path)"
support="$sdk/System/iOSSupport"
if test -d "$support/System/Library/Frameworks/ARKit.framework";then
  xcrun swiftc -parse-as-library -typecheck -swift-version 5 -target "$(uname -m)-apple-ios17.0-macabi" \
    -sdk "$sdk" -F "$support/System/Library/Frameworks" -I "$support/usr/lib/swift" "$src"/*.swift
  # Check the dedicated iPhone adapter against the SDK's AlarmKit declarations.
  # Availability is disabled only for this compile-only check, never in the app.
  if [[ -d "$support/System/Library/Frameworks/AlarmKit.framework" ]]; then
    xcrun swiftc -parse-as-library -typecheck -swift-version 5 -target "$(uname -m)-apple-ios26.0-macabi" \
      -Xfrontend -disable-availability-checking -D MICA_CHECK_ALARMKIT -sdk "$sdk" \
      -F "$support/System/Library/Frameworks" -I "$support/usr/lib/swift" "$src"/Wake.swift
  fi
fi
"${swift[@]}" -typecheck "$src"/*.swift
"${swift[@]}" "$src"/Wake.swift tests/apple/WakeCheck.swift -o build/apple/wake
build/apple/wake
"${swift[@]}" -O "${common[@]}" tests/apple/Check.swift -o build/apple/check
build/apple/check "$@"
python3 tools/diary.py build/apple/Calendari.html
python3 tools/atelier.py build/apple/Taller.html
python3 tests/apple/workshop_inputs.py
node tests/smooth.cjs build/apple/Sol.micapet
"${swift[@]}" "${common[@]}" tests/apple/CalendarCheck.swift -o build/apple/calendar-check
build/apple/calendar-check
"${swift[@]}" "${common[@]}" "$src"/{Seed,Workshop}.swift tests/apple/StudioCheck.swift -o build/apple/studio
if [[ "${MICA_APPLE_PREVIEWS:-}" == 1 ]]; then
  mkdir -p build/previews
  build/apple/studio --render
else
  build/apple/studio
fi
"${swift[@]}" -D MICA_HEALTH "${watch[@]}" tests/apple/WristCheck.swift -o build/apple/wrist
"${swift[@]}" "$src"/{Wire,Character}.swift "${scene[@]}" tests/apple/StageCapture.swift -o build/apple/stage
build/apple/wrist
# RealityKit rendering requires a GPU and a logged-in GUI, so leave it off in headless CI.
if [[ "${MICA_APPLE_PREVIEWS:-}" == 1 ]]; then
  mkdir -p build/previews
  build/apple/wrist --render
  if swift -e 'import CoreGraphics;import Darwin;exit(CGDisplayIsAsleep(CGMainDisplayID())==0 ? 0:1)'; then
    build/apple/stage --render
  else
    echo "RealityKit GPU snapshot skipped because the main display is asleep"
    build/apple/stage
  fi
  "${swift[@]}" "${common[@]}" "${scene[@]}" "$src"/{Seed,Design,CharacterStage,Workshop,PocketView}.swift tests/apple/Layout.swift -o build/apple/layout
  build/apple/layout
fi
