#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
prepare=0
if [[ "${1:-}" == --prepare ]]; then
  : "${MICA_OTA_PUBLIC_KEY:?Use a trusted public key for a separate signing step}"
  prepare=1
  shift
fi
version="${1:-$(python3 tools/package_installer.py --version)}"
tools/firmware.sh
tools/simulator.sh
python3 tools/halo_music.py HaloWatch
npm ci --prefix installer --no-audit --no-fund
npm run build --prefix installer
if [[ "$prepare" == 1 ]]; then exit 0; fi
python3 tools/package_installer.py "$version" --channel "${MICA_RELEASE_CHANNEL:-candidate}"
