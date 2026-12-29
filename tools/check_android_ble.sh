#!/usr/bin/env bash
# Start a blank API 34 AVD with its own data directory. No adb commands sent to
# other devices. The Bluetooth controller is Android's local netsim simulator.
set -euo pipefail
umask 077
export MICA_TEST_LAN=0
lanflags=()
if [[ $# -eq 1 && "$1" == "--lan" ]]; then
  export MICA_TEST_LAN=1
  lanflags=(-DMICA_LAN_TEST -pthread -lmbedtls -lmbedx509)
  shift
fi
if [[ $# -gt 1 || ( $# -eq 1 && "$1" != "--local" ) ]]; then
  echo "Usage: tools/check_android_ble.sh [--local|--lan]" >&2
  exit 2
fi
cd "$(dirname "$0")/.."
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
export PATH="$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH"
export MICA_BLE_PYTHON="${MICA_BLE_PYTHON:-$PWD/build/ble-lab/env/bin/python}"
if [[ $# -eq 0 ]]; then
  "$MICA_BLE_PYTHON" -c 'from bumble import pairing; import grpc'
fi
[[ -s build/test.ogg ]] || { echo "Run tools/check_native.sh first." >&2; exit 1; }
case "$(uname -m)" in
  aarch64|arm64) arch=arm64; abi=arm64-v8a;;
  x86_64) arch=x86_64; abi=x86_64;;
  *) echo "Use a native Android Emulator architecture." >&2; exit 1;;
esac
tag=google_apis
[[ -s "$ANDROID_HOME/system-images/android-34/$tag/$abi/system.img" ]] || tag=default
image=system-images/android-34/$tag/$abi
[[ -s "$ANDROID_HOME/$image/system.img" ]] || { echo "Install $image." >&2; exit 1; }
port=5678
serial=emulator-$port
if adb devices | grep -q '^emulator-'; then
  echo "This test needs a separate netsim session. Close other Android emulators first." >&2
  exit 1
fi
export ANDROID_AVD_HOME
ANDROID_AVD_HOME="$(mktemp -d "$PWD/build/ble-avd.XXXXXXXX")"
export MICA_NETSIM="mica_radio_$(basename "$ANDROID_AVD_HOME" | cut -d. -f2)"
avd="$ANDROID_AVD_HOME/$MICA_NETSIM.avd"
cleanup(){
  if [[ -n "${emulator_pid:-}" ]]; then
    if adb -s "$serial" emu avd name 2>/dev/null | tr -d '\r' | grep -Fxq "$MICA_NETSIM"; then
      adb -s "$serial" emu kill >/dev/null 2>&1 || true
    else
      kill "$emulator_pid" 2>/dev/null || true
    fi
    wait "$emulator_pid" || true
    # adb can list the previous emulator briefly after its process exits.
    # Let that registration disappear before the next cold boot.
    for ((attempt=0;attempt<25;attempt++)); do
      if ! adb devices | grep -q "^${serial}[[:space:]]"; then break; fi
      sleep 0.2
    done
  fi
  rm -rf "$ANDROID_AVD_HOME"
}
trap cleanup EXIT
mkdir "$avd"
printf 'avd.ini.encoding=UTF-8\npath=%s\ntarget=android-34\n' "$avd" > "$ANDROID_AVD_HOME/$MICA_NETSIM.ini"
cat > "$avd/config.ini" <<AVD
avd.ini.encoding=UTF-8
image.sysdir.1=$image/
tag.id=$tag
tag.display=$tag
abi.type=$abi
hw.cpu.arch=$arch
hw.device.name=pixel_6
hw.lcd.height=2400
hw.lcd.width=1080
hw.lcd.density=420
hw.keyboard=no
hw.ramSize=2048
hw.camera.front=none
hw.camera.back=none
disk.dataPartition.size=3G
AVD
# A fresh 6 GiB filesystem, with space allocated as the test writes to it.
# Only this temporary AVD is touched. Use the SDK's own Android ext4 tools.
if [[ "${MICA_AVD_SPARSE:-0}" == 1 ]]; then
  "${PYTHON:-python3}" -c 'import sys;open(sys.argv[1],"xb").truncate(6*1024**3)' "$avd/userdata-qemu.img"
  "$ANDROID_HOME/emulator/bin64/mkfs.ext4" -q -b 4096 -F -L data "$avd/userdata-qemu.img"
fi
emulator -avd "$MICA_NETSIM" -no-window -no-audio -no-snapshot -no-boot-anim \
    -port "$port" -gpu swiftshader_indirect -memory 2048 -cores 2 > "$ANDROID_AVD_HOME/log" 2>&1 &
emulator_pid=$!
if [[ $# -eq 0 ]]; then
  c++ -std=c++17 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all \
    -Itests/ble -Itests/host -IHaloWatch/src tests/ble/watch_peer.cpp HaloWatch/src/studio.cpp \
    -DMICA_BACKUP_TEST -Ibuild/mbedtls-3.6.6/include -Lbuild/mbed-host/library HaloWatch/src/backup.cpp \
    ${lanflags[@]+"${lanflags[@]}"} -lmbedcrypto -lz -o "$ANDROID_AVD_HOME/watch"
fi
for ((i=0;i<120;i++)); do
  if ! kill -0 "$emulator_pid" 2>/dev/null; then tail -20 "$ANDROID_AVD_HOME/log"; exit 1; fi
  if [[ "$(adb -s "$serial" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" == 1 ]]; then
    adb -s "$serial" emu avd name | tr -d '\r' | grep -Fxq "$MICA_NETSIM"
    # A new Google APIs image can restart its persistent font provider while
    # provisioning. WebView holds a provider reference, so Android kills the
    # whole test process (DEPENDENCY_DIED) if we launch into that restart.
    # Only wait on this disposable AVD. Never retry a failed instrument run.
    first_pid=""
    for ((attempt=0;attempt<90;attempt++)); do
      [[ "$tag" == google_apis ]] || break
      pid="$(adb -s "$serial" shell pidof com.google.android.gms.persistent 2>/dev/null | tr -d '\r' || true)"
      if [[ -n "$pid" ]]; then
        if [[ -n "$first_pid" && "$pid" != "$first_pid" ]]; then
          echo "AVD · font provider restarted before instrumentation"
          break
        fi
        first_pid="$pid"
      fi
      sleep 1
    done
    if [[ "$MICA_TEST_LAN" == 1 ]]; then
      adb -s "$serial" emu redir add udp:41484:41482 | grep -q '^OK'
    fi
    if [[ $# -eq 1 ]]; then
      MICA_NETSIM="" MICA_TEST_CALENDAR=1 MICA_TEST_WRIST=1 tools/check_android.sh "$serial"
    else
      tools/check_android.sh "$serial"
    fi
    exit
  fi
  sleep 1
done
tail -20 "$ANDROID_AVD_HOME/log"
exit 1
