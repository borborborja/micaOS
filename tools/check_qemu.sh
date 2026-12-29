#!/usr/bin/env bash
# Flash and QMP sockets are disposable files. Never opens a physical USB port.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD/build/qemu"
mkdir -p "$root/out"
if [[ -z "${MICA_QEMU_BIN:-}" ]]; then
  if [[ ! -d "$root/source" ]]; then
    git clone --depth 1 --branch esp-develop-9.2.2-20260417 https://github.com/espressif/qemu.git "$root/source"
  fi
  [[ "$(git -C "$root/source" rev-parse HEAD)" == 40edccac415693c5130f91c01d84176ae6008566 ]]
  for patch in "$PWD/tests/qemu/"esp32s3-{32m,gdma,uart}.patch; do
    if ! git -C "$root/source" apply --reverse --check --unidiff-zero "$patch" >/dev/null 2>&1; then
      git -C "$root/source" apply --unidiff-zero "$patch"
    fi
  done
  if [[ ! -f "$root/out/build.ninja" ]]; then
    (cd "$root/out" && ../source/configure --python="${PYTHON:-python3}" --target-list=xtensa-softmmu \
        --without-default-features --enable-tcg --enable-gcrypt --enable-pixman --enable-fdt=system \
        --disable-docs --disable-werror)
  fi
  ninja -C "$root/out" -j5 qemu-system-xtensa
fi
if [[ "${MICA_QEMU_EXISTING_BUILD:-}" == 1 ]]; then
  cmp "$PWD/build/firmware/HaloWatch.ino.bin" "$PWD/build/installer/firmware.bin"
  export MICA_OTA_PUBLIC_KEY="$PWD/build/installer/ota-public.pem"
else
  tools/firmware.sh
fi
tools/firmware.sh --test-qemu
for test in smoke scenario screen portal rollback factory routes pocket_lan; do
  python3 "tests/qemu/$test.py" | tee "$root/$test.log"
done
