#!/usr/bin/env bash
# Build the application with the same core and flags on a workstation or CI.
set -euo pipefail
cd "$(dirname "$0")/.."
# Keep the release date and diagnostic __FILE__ values independent of
# the checkout, developer account and local clock. The build timestamp
# is metadata only. The OTA revision is derived from the version string.
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1797379200}"
if [[ -z "${ARDUINO_CLI:-}" && -x build/tools/arduino-cli && -f build/arduino/arduino-cli.yaml ]]; then
  ARDUINO_CLI="$PWD/build/tools/arduino-cli"
  HALOWATCH_ARDUINO_CONFIG="$PWD/build/arduino/arduino-cli.yaml"
fi
arduino=("${ARDUINO_CLI:-arduino-cli}")
if [[ -n "${HALOWATCH_ARDUINO_CONFIG:-}" ]]; then
  arduino+=(--config-file "$HALOWATCH_ARDUINO_CONFIG")
fi
fqbn='esp32:esp32:esp32s3:FlashSize=32M,PSRAM=opi,FlashMode=qio,PartitionScheme=app5M_fat24M_32MB,USBMode=hwcdc,CDCOnBoot=cdc'
libs="$PWD/libraries"
sketch="$PWD/HaloWatch"
output="$PWD/build/firmware"
if [[ "${1:-}" == "--test-qemu" ]]; then
  shift
  python3 tests/qemu/prepare.py
  libs="$PWD/build/qemu/sim/libraries"
  sketch="$PWD/build/qemu/sim/HaloWatch"
  output="$PWD/build/qemu/test-firmware"
fi
compile=(compile --libraries "$libs" --fqbn "$fqbn")
properties=$("${arduino[@]}" "${compile[@]}" --show-properties "$sketch")
prop() { printf '%s\n' "$properties" | sed -n "s|^$1=||p"; }
toolchain="$(prop compiler.path)$(prop compiler.c.cmd)"
[[ -x "$toolchain" && "$(prop runtime.platform.path)" == */3.3.11 ]] || { echo "Install esp32:esp32@3.3.11 with arduino-cli." >&2; exit 1; }
maps="\"-ffile-prefix-map=$PWD=/micaos\""
for spec in runtime.platform.path:arduino-esp32 compiler.sdk.path:esp-idf compiler.path:xtensa-tools; do
  directory="$(prop "${spec%:*}")"
  if [[ -n "$directory" ]]; then
    # GCC's standard headers are siblings of bin/. Their paths also affect
    # .debug_line and therefore the ELF digest written into the ESP image.
    directory="${directory%/}"
    if [[ "${spec%:*}" == compiler.path && "$directory" == */bin ]]; then
      directory="${directory%/bin}"
    fi
    maps+=" \"-ffile-prefix-map=$directory=/${spec#*:}\""
  fi
done
mkdir -p build
python3 tools/embed.py
if [[ "${MICA_POCKET_CHANNEL:-}" == 1 ]]; then
  python3 tools/pocket_ota.py configure
  maps+=" -DMICA_POCKET_CHANNEL=1"
fi
node tools/lamp.cjs build/mica/include
# dr_mp3 0.7.4, MIT-0. Only decode spoken replies returned by OpenClaw.
decoder=build/mica/include/dr_mp3.h
if [[ ! -s "$decoder" ]]; then
  curl -fsSL --retry 3 'https://raw.githubusercontent.com/mackron/dr_libs/aec2dd20667f54acfdb66031217df6d240f56c52/dr_mp3.h' -o "$decoder.part"
  mv "$decoder.part" "$decoder"
fi
echo "f5c8020eeebb79877184432efdd2651f24869f5bb8f379d45450fd0aed1ee915  $decoder" | shasum -a 256 -c -
archive=build/opus.tar.gz
if [[ ! -f $archive ]]; then
  curl -fsSL --retry 3 https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz -o "$archive.part"
  mv "$archive.part" "$archive"
fi
echo "6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1  $archive" | shasum -a 256 -c -
opus="$PWD/build/opus-1.6.1"
[[ -d $opus ]] || tar -xzf "$archive" -C build
# Opus uses one scratch arena in PSRAM. All codec access is serialized by RecordingState.
if [[ ! -f build/opus-s3/libopus.a || tools/firmware.sh -nt build/opus-s3/.built ]]; then
  cmake -S "$opus" -B build/opus-s3 -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_SYSTEM_PROCESSOR=xtensa \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_C_COMPILER="$toolchain" \
    -DCMAKE_C_FLAGS="-mlongcalls -ffunction-sections -fdata-sections -fno-tree-switch-conversion -fstack-usage \"-ffile-prefix-map=$opus=/opus\"" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG" \
    -DOPUS_FIXED_POINT=ON -DOPUS_ENABLE_FLOAT_API=OFF -DOPUS_DISABLE_INTRINSICS=ON \
    -DOPUS_NONTHREADSAFE_PSEUDOSTACK=ON -DOPUS_VAR_ARRAYS=OFF -DOPUS_USE_ALLOCA=OFF
  cmake --build build/opus-s3 --parallel 6 --target opus
  touch build/opus-s3/.built
fi
"${arduino[@]}" "${compile[@]}" --build-path "$output" \
  --build-property "compiler.c.extra_flags=$maps" \
  --build-property "compiler.c.elf.extra_flags=-Wl,--wrap=xTaskCreatePinnedToCore,--wrap=vApplicationGetIdleTaskMemory" \
  --build-property "compiler.S.extra_flags=$maps" \
  --build-property "compiler.cpp.extra_flags=$maps -I \"$opus/include\" -I \"$PWD/build/mica/include\"" \
  --build-property "build.extra_libs=\"$PWD/build/opus-s3/libopus.a\"" "$@" "$sketch"
