#!/usr/bin/env bash
# No adb, USB port, physical flash or phone required. Pass a signed .mica
# file to also exercise the UART downloader in Espressif's QEMU.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
classes=$(mktemp -d "$PWD/build/pocket-usb.XXXXXXXX")
trap 'rm -rf "$classes"' EXIT
src=companion/android/src/cat/micaos/pocket
apk=build/android/Mica-candidate.apk
javac --release 8 -encoding UTF-8 -d "$classes" "$src"/{WatchSettings,EspUsb,UsbFirmware,StudioSerial}.java tests/usb/*.java
java -cp "$classes" cat.micaos.pocket.StudioSerialCheck
java -cp "$classes" cat.micaos.pocket.UsbCheck "$apk" "$@"
if [[ $# -eq 1 ]]; then
  java -cp "$classes" cat.micaos.pocket.UsbRomCheck "$apk" "$1"
  java -Dmica.format=true -cp "$classes" cat.micaos.pocket.UsbRomCheck "$apk" "$1"
fi
