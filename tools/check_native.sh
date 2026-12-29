#!/usr/bin/env bash
# Host tests share the same Opus flags and mbedTLS parser as the firmware.
# --audio-only builds the two media fixtures for Android and Apple tests.
set -euo pipefail
cd "$(dirname "$0")/.."
py="${PYTHON:-python3}"
mkdir -p build/apple
cxx=("${CXX:-c++}" -std=c++17 -O2 -IHaloWatch/src)
check=("${cxx[@]}" -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all)
"${cxx[@]}" tests/voice.cpp -o build/voice
build/voice build/apple/voice.dat

sourceDir=build/opus-1.6.1
if [[ ! -f build/opus.tar.gz ]]; then
  curl -fsSL --retry 3 https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz -o build/opus.tar.gz.part
  mv build/opus.tar.gz.part build/opus.tar.gz
fi
echo '6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1  build/opus.tar.gz' | shasum -a 256 -c -
[[ -d $sourceDir ]] || tar -xzf build/opus.tar.gz -C build
cmake -S "$sourceDir" -B build/opus-host -DOPUS_FIXED_POINT=ON -DOPUS_ENABLE_FLOAT_API=OFF \
  -DOPUS_DISABLE_INTRINSICS=ON -DOPUS_NONTHREADSAFE_PSEUDOSTACK=ON \
  -DOPUS_VAR_ARRAYS=OFF -DOPUS_USE_ALLOCA=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/opus-host --target opus --parallel 5
"${cxx[@]}" -I"$sourceDir/include" tests/codec.cpp build/opus-host/libopus.a -o build/codec
build/codec build/test.ogg
ffprobe -loglevel error -show_entries stream=codec_name,duration,channels build/test.ogg
ffmpeg -v error -i build/test.ogg -f null -
if [[ "${1:-}" == '--audio-only' ]]; then exit 0; fi

if [ ! -f build/mbedtls.tar.bz2 ]; then
  curl -fsSL --retry 3 'https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.6/mbedtls-3.6.6.tar.bz2' -o build/mbedtls.tar.bz2
fi
echo '8fb65fae8dcae5840f793c0a334860a411f884cc537ea290ce1c52bb64ca007a  build/mbedtls.tar.bz2' | shasum -a 256 -c -
if [ ! -d build/mbedtls-3.6.6 ]; then tar -xf build/mbedtls.tar.bz2 -C build; fi
cmake -S build/mbedtls-3.6.6 -B build/mbed-host -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/mbed-host --parallel 6 --target mbedtls

mbed=(-Ibuild/mbedtls-3.6.6/include -Lbuild/mbed-host/library)
ble=(-Itests/ble -Itests/host)
"${check[@]}" "${mbed[@]}" tests/model.cpp -lmbedcrypto -o build/model
build/model
"${check[@]}" tests/wifi_join.cpp -o build/wifi-join
build/wifi-join
"${check[@]}" tests/connections.cpp -o build/connections
build/connections
"${check[@]}" tests/wake.cpp -o build/wake
build/wake
"${check[@]}" -Ilibraries/Halo/src tests/raise.cpp -o build/raise
build/raise
"${check[@]}" -Ilibraries/Halo/src tests/cover.cpp -o build/cover
build/cover
"${check[@]}" -Ilibraries/Halo/src tests/output.cpp -o build/output-check
build/output-check
"${check[@]}" -Itests/host tests/diagnosis.cpp -pthread -o build/diagnosis
build/diagnosis
"${check[@]}" tests/mini.cpp -o build/mini
build/mini
ffmpeg -v error -y -f lavfi -i 'testsrc2=s=640x480:r=1' -frames:v 1 -c:v mjpeg -q:v 3 -pix_fmt yuvj420p -f image2 build/camera-test.jpeg
"${check[@]}" -Itests/host tests/camera.cpp -pthread -o build/camera-test
build/camera-test build/camera-test.jpeg
node tools/lamp.cjs build/host-include
node sdk/schema.cjs --check
node sdk/mica.cjs build build/designs designs/faces/*.micaface designs/apps/*.micaapp extras/aire/*.micaface
node tests/design.cjs
node tests/catalogue.cjs
node --test tests/calendar_parser.cjs
"${check[@]}" tests/design.cpp -o build/test-design
build/test-design
"${check[@]}" tests/portable.cpp -o build/test-portable
build/test-portable
"${cxx[@]}" -fsanitize=undefined -fno-sanitize-recover=all -Wno-unknown-pragmas -Ibuild/host-include -Itests/host -Ilibraries/Halo/src -IHaloWatch \
  tests/host/render_design.cpp libraries/Halo/src/halo_{draw,ui,list,nav,roll}.cpp \
  HaloWatch/src/halo_assets.cpp HaloWatch/src/studio.cpp -o build/render-design
build/render-design
"${check[@]}" -Itests/host tests/studio.cpp HaloWatch/src/studio.cpp -o build/studio
build/studio
"${check[@]}" "${mbed[@]}" tests/access.cpp -lmbedcrypto -o build/access
build/access
"${check[@]}" "${ble[@]}" tests/ancs.cpp HaloWatch/src/ancs.cpp -o build/ancs
build/ancs
"${check[@]}" "${ble[@]}" tests/phone.cpp HaloWatch/src/studio.cpp -lz -o build/phone
build/phone
"${check[@]}" "${ble[@]}" "${mbed[@]}" tests/pocket_lan.cpp HaloWatch/src/studio.cpp \
  -lmbedtls -lmbedx509 -lmbedcrypto -lz -pthread -o build/pocket-lan
build/pocket-lan
"$py" tests/pocket_lan.py build/pocket-lan
"${check[@]}" "${ble[@]}" "${mbed[@]}" -DMICA_BACKUP_TEST tests/backup.cpp HaloWatch/src/studio.cpp -lmbedcrypto -lz -o build/test-backup
build/test-backup
"${check[@]}" -Itests/net "${ble[@]}" "${mbed[@]}" tests/net/terminal.cpp -lmbedtls -lmbedx509 -lmbedcrypto -pthread -o build/terminal
"$py" tests/net/check.py
"$py" tools/export_intents.py --check
"$py" -m unittest discover -s tools/openclaw -p 'test_*.py'
"$py" tests/qualify.py
"$py" tools/check_halo_locales.py
tools/render.sh
version=$("$py" tools/package_installer.py --version)
if [[ -f build/micaOS-$version.mica ]]; then
  "${check[@]}" "${mbed[@]}" -Ibuild/mica/include tests/ota.cpp -lmbedcrypto -o build/ota-check
  build/ota-check "build/micaOS-$version.mica"
else
  echo 'No signed candidate found. Build tools/build_installer.sh before release checks.' >&2
  exit 1
fi
