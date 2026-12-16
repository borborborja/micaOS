#!/usr/bin/env bash
# Package the bridge as a native Apple Silicon command-line executable.
set -euo pipefail
cd "$(dirname "$0")/.."
py="${BRIDGE_PYTHON:-$PWD/build/panel/env/bin/python}"
out="$PWD/build/panel"
python3 -m tools.browser
tools/pack_whisper.sh
mkdir -p "$out/native" "$out/work"
sign=()
if [[ -n "${MICA_MAC_SIGN_ID:-}" ]]; then sign+=(--codesign-identity "$MICA_MAC_SIGN_ID"); fi
"$py" -m PyInstaller --noconfirm --clean --console --onefile ${sign[@]+"${sign[@]}"} \
  --distpath "$out/native" --specpath "$out" --workpath "$out/work" \
  --add-data "$PWD/tools/openclaw/panel.html:." --add-data "$PWD/build/Mica-Web.html:." --hidden-import=serial --collect-data certifi \
  --name Mica-Pont-arm64 tools/openclaw/panel.py
xcrun swiftc -parse-as-library -O -target arm64-apple-macos14.0 tools/openclaw/AppleModel.swift -o "$out/native/mica-apple"
xcrun swiftc -parse-as-library -O -target arm64-apple-macos14.0 companion/apple/{Sound,Wire}.swift tools/openclaw/Unpack.swift -o "$out/native/mica-unpack"
codesign --force --options runtime --sign "${MICA_MAC_SIGN_ID:--}" "$out/native/mica-unpack"
codesign --force --options runtime --sign "${MICA_MAC_SIGN_ID:--}" "$out/native/mica-apple"
for binary in "$out/native/Mica-Pont-arm64" "$out/native/mica-apple" "$out/native/mica-unpack"; do
  codesign --verify --strict "$binary"
done
"$out/native/Mica-Pont-arm64" --help >/dev/null
"$py" tools/bridge_licenses.py > "$out/native/THIRD-PARTY.txt"
cat "$PWD/build/whisper/whisper.cpp-1.9.2/LICENSE" >> "$out/native/THIRD-PARTY.txt"
shasum -a 256 build/Mica-Web.html | cut -d ' ' -f1 > "$out/client.sha256"
