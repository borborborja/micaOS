#!/usr/bin/env bash
# Runs only on an emulator. Both APKs use a local test certificate.
set -euo pipefail
cd "$(dirname "$0")/.."
serial="${1:?Pass an emulator serial such as emulator-5676}"
[[ $serial =~ ^emulator-[0-9]+$ ]] || { echo "Use a disposable emulator." >&2; exit 1; }
sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
bt="$sdk/build-tools/35.0.0"
if [[ -z "${JAVA_HOME:-}" && -d /opt/homebrew/opt/openjdk@17 ]]; then export JAVA_HOME=/opt/homebrew/opt/openjdk@17; fi
if [[ -n "${JAVA_HOME:-}" ]]; then export PATH="$JAVA_HOME/bin:$PATH"; fi
platform="$sdk/platforms/android-35/android.jar"
src="$PWD/companion/android/src/cat/micaos/pocket"
adb=("$sdk/platform-tools/adb" -s "$serial")
[[ "$("${adb[@]}" shell getprop ro.kernel.qemu | tr -d '\r')" == 1 ]] || { echo "Emulator required"; exit 1; }
unset MICA_KEYSTORE
tools/android.sh
temp=$(mktemp -d "$PWD/build/android/test.XXXXXX")
trap 'rm -rf "$temp"' EXIT
base=$PWD
mkdir "$temp/assets"
c++ -std=c++17 -IHaloWatch/src tests/voice.cpp -o "$temp/check"
"$temp/check" "$temp/assets/voice.sample"
cp build/test.ogg "$temp/assets/test.ogg"
cp tests/intents.tsv "$temp/assets/intents.tsv"
cd "$temp"
mkdir classes test dex
javac --release 8 -encoding UTF-8 -classpath "$platform" -d classes "$src"/*.java
javac --release 8 -encoding UTF-8 -classpath "$platform:classes" -d test "$base/tests/android/Check.java"
jar cf test.jar -C test .
"$bt/aapt2" link -I "$platform" --manifest "$base/tests/android/AndroidManifest.xml" -A assets -o base.apk
"$bt/d8" --min-api 33 --lib "$platform" --classpath classes --output dex test.jar
(cd dex && zip -q ../base.apk classes*.dex)
"$bt/zipalign" -P 16 -f 4 base.apk aligned.apk
"$bt/apksigner" sign --ks "$base/private-mica/android-candidate.p12" --ks-pass "file:$base/private-mica/android-candidate.pass" --out test.apk aligned.apk
"${adb[@]}" install -r --no-incremental "$base/build/android/Mica-candidate.apk"
"${adb[@]}" install -r --no-incremental test.apk
"${adb[@]}" shell am instrument -w cat.micaos.pocket.test/cat.micaos.pocket.Check | tee result.log
grep -q 'MICA ANDROID PASS' result.log
