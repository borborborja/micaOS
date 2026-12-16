#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/previews
node tools/lamp.cjs build/host-include
"${CXX:-c++}" -std=c++17 -O2 -Wno-unknown-pragmas -Ibuild/host-include -Itests/host -Ilibraries/Halo/src -IHaloWatch \
  tests/host/render.cpp libraries/Halo/src/halo_{draw,ui,list,nav,roll}.cpp HaloWatch/src/halo_assets.cpp HaloWatch/src/studio.cpp -o build/render
(cd build/previews && ../render)
for file in build/previews/*.rgba; do
  ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba -s 466x466 -i "$file" -frames:v 1 "${file%.rgba}.png"
done
