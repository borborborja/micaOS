#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
version="${1:-$(python3 tools/package_installer.py --version)}"
tools/firmware.sh
tools/simulator.sh
python3 tools/halo_music.py HaloWatch
npm ci --prefix installer --no-audit --no-fund
npm run build --prefix installer
python3 tools/package_installer.py "$version" --channel "${MICA_RELEASE_CHANNEL:-candidate}"
