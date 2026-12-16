#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
version="${1:-$(git describe --always --dirty)}"
arduino=("${ARDUINO_CLI:-arduino-cli}")
if [[ -n "${HALOWATCH_ARDUINO_CONFIG:-}" ]]; then
  arduino+=(--config-file "$HALOWATCH_ARDUINO_CONFIG")
fi
fqbn='esp32:esp32:esp32s3:FlashSize=32M,PSRAM=opi,FlashMode=qio,PartitionScheme=app5M_fat24M_32MB,USBMode=hwcdc,CDCOnBoot=cdc'

"${arduino[@]}" compile --build-path "$PWD/build/firmware" --libraries libraries --fqbn "$fqbn" HaloWatch
python3 tools/halo_music.py HaloWatch
npm ci --prefix installer
npm run build --prefix installer
python3 tools/package_installer.py "$version" --channel "${HALOWATCH_RELEASE_CHANNEL:-candidate}"
