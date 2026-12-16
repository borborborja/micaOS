#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -f build/apple/voice.dat || ! -f build/test.ogg ]]; then tools/check_native.sh --audio-only; fi
swift=(xcrun swiftc -parse-as-library -swift-version 5 -target "$(uname -m)-apple-macos14.0")
src=companion/apple
common=("$src"/{Sound,Wire,Assistant,LocalAction,Link,Library}.swift)
"${swift[@]}" -typecheck "$src"/*.swift
"${swift[@]}" -O "${common[@]}" tests/apple/Check.swift -o build/apple/check
build/apple/check "$@"
if [[ "${MICA_APPLE_PREVIEWS:-}" == 1 ]]; then
  mkdir -p build/previews
  "${swift[@]}" "${common[@]}" "$src"/{Design,PocketView}.swift tests/apple/Layout.swift -o build/apple/layout
  build/apple/layout
fi
