#!/usr/bin/env bash
# Keep the client and the matching installer inside the signed .app.
set -euo pipefail
cd "$(dirname "$0")/.."
dest="$PWD/build/panel"
temp=$(mktemp -d "$dest/web-build.XXXXXXXX")
trap 'rm -rf "$temp"' EXIT
app="$temp/Mica Web.app"
contents="$app/Contents"
mkdir -p "$contents"/{MacOS,Helpers,Resources}
for f in Mica-Pont-arm64 mica-unpack mica-apple mica-whisper; do
  cp "$dest/native/$f" "$contents/Helpers/$f"
  codesign --verify --strict "$contents/Helpers/$f"
done
cp build/Installa-micaOS.html "$contents/Resources/"
cp "$dest/native/THIRD-PARTY.txt" "$contents/Resources/"
cp LICENSE "$contents/Resources/"
cp -R licenses "$contents/Resources/licenses"
cp build/installer/THIRD-PARTY.txt "$contents/Resources/Installer-THIRD-PARTY.txt"
cp "build/apple/Mica Pocket.app/Contents/Resources/AppIcon.icns" "$contents/Resources/"
python3 - "$contents/Info.plist" <<'PY'
import plistlib,sys
from pathlib import Path
src=plistlib.loads(Path("companion/apple/Resources/Mac.plist").read_bytes())
data=dict(CFBundleName="Mica Web",CFBundleDisplayName="Mica Web",CFBundleIdentifier="cat.micaos.web",
          CFBundlePackageType="APPL",CFBundleExecutable="MicaWeb",CFBundleIconFile="AppIcon",
          CFBundleDevelopmentRegion="ca",CFBundleInfoDictionaryVersion="6.0",
          CFBundleVersion=src["CFBundleVersion"],CFBundleShortVersionString=src["CFBundleShortVersionString"],
          LSMinimumSystemVersion="14.0",LSUIElement=True,NSHighResolutionCapable=True)
Path(sys.argv[1]).write_bytes(plistlib.dumps(data))
PY
xcrun swiftc -swift-version 5 -parse-as-library -O -target arm64-apple-macos14.0 tools/openclaw/WebLauncher.swift \
  -o "$contents/MacOS/MicaWeb"
codesign --force --options runtime --sign "${MICA_MAC_SIGN_ID:--}" "$app"
codesign --verify --deep --strict --verbose=2 "$app"
"$contents/MacOS/MicaWeb" --check
if [[ -d "$dest/Mica Web.app" ]]; then mv "$dest/Mica Web.app" "$temp/last.app"; fi
mv "$app" "$dest/Mica Web.app"
