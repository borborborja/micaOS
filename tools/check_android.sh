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
http="$sdk/platforms/android-35/optional/org.apache.http.legacy.jar"
src="$PWD/companion/android/src/cat/micaos/pocket"
adb=("$sdk/platform-tools/adb" -s "$serial")
[[ "$("${adb[@]}" shell getprop ro.kernel.qemu | tr -d '\r')" == 1 ]] || { echo "Emulator required"; exit 1; }
unset MICA_KEYSTORE
apk="$PWD/build/android/Mica-candidate.apk"
if [[ -n "${MICA_TEST_APK:-}" ]]; then
  apk="$MICA_TEST_APK"
  [[ "$apk" = /* && -s "$apk" ]] || { echo "Use an absolute path to the candidate APK"; exit 1; }
  "$bt/apksigner" verify "$apk"
else
  tools/android.sh
fi
temp=$(mktemp -d "$PWD/build/android/test.XXXXXX")
trap 'rm -rf "$temp"' EXIT
base=$PWD
mkdir "$temp/assets"
c++ -std=c++17 -IHaloWatch/src tests/voice.cpp -o "$temp/check"
"$temp/check" "$temp/assets/voice.sample"
cp build/test.ogg "$temp/assets/test.ogg"
if [[ -n "${MICA_WHISPER_TEST_MODEL:-}" ]]; then
  # Synthetic speech and pinned weights only in the instrumentation APK.
  cp "$MICA_WHISPER_TEST_MODEL" "$temp/assets/ggml-small-q5_1.bin"
  # Keep the original 22.05 kHz Catalan recording to exercise Pocket's resampler.
  espeak-ng -v ca -s 140 -w "$temp/assets/speech-ca.wav" "Bon dia, avui parlarem en català. Demà al matí aniré a la biblioteca de Girona a buscar un llibre per llegir."
  espeak-ng -v es -s 140 -w "$temp/es.wav" "Buenos días. Esta tarde voy a la biblioteca de Madrid a buscar un libro para leer en casa."
  ffmpeg -y -v error -i "$temp/es.wav" -ar 16000 -ac 1 "$temp/assets/speech-es.wav"
fi
cp tests/intents.tsv tests/drafts.tsv tests/coat.js "$temp/assets/"
node tests/smooth.cjs "$temp/assets/Sol.micapet"
if [[ -n "${MICA_TEST_WEB_BACKUPS:-}" ]]; then
  cp "$MICA_TEST_WEB_BACKUPS"/from-web.{json,zip} "$MICA_TEST_WEB_BACKUPS"/from-{Sol,Xispa}.zip "$temp/assets/"
fi
if [[ -n "${MICA_TEST_POCKET:-}" ]]; then
  cp "$MICA_TEST_POCKET"/{invitation.json,wrong.json,spoken.pcm} "$temp/assets"
fi
cd "$temp"
mkdir classes test dex
# Ephemeral loopback certificate, only in the disposable instrumentation APK.
printf '[req]\ndistinguished_name=dn\nx509_extensions=ext\n[dn]\n[ext]\nsubjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:TRUE\n' > cal.cnf
openssl req -newkey rsa:2048 -nodes -x509 -days 1 -subj '/CN=Calendar Fixture' -config cal.cnf -keyout cal.pem -out assets/test.crt 2>/dev/null
openssl pkcs8 -topk8 -nocrypt -in cal.pem -outform DER -out assets/test.der
extra=$(python3 "$base/tools/android_libs.py")
javac --release 8 -encoding UTF-8 -classpath "$platform:$http:$extra" -d classes "$src"/*.java
javac --release 8 -encoding UTF-8 -classpath "$platform:classes:$extra" -d test "$base/tests/android/Check.java" "$base/tests/android/ChatCheck.java" "$base/tests/android/LanCheck.java" "$base/tests/android/CalendarCheck.java" "$base/tests/android/CalendarPageCheck.java" "$base/tests/android/StudioCheck.java" "$base/tests/android/NetsimCheck.java" "$base/tests/android/DemoClock.java" "$base/tests/android/UsbInstallCheck.java" "$base/tests/android/NodeCheck.java" "$base/tests/android/DiagnosticCheck.java" "$base/tests/android/PlaybackCheck.java" "$base/tests/android/WhisperCheck.java" "$base/tests/android/BackupCheck.java"
javac --release 8 -encoding UTF-8 -cp classes -d classes "$base/tests/android/WakeCheck.java" "$base/tests/android/InboxCheck.java" "$base/tests/android/AlertWireCheck.java"
java -cp classes cat.micaos.pocket.AlertWireCheck
java -cp classes cat.micaos.pocket.WakeCheck
java -cp classes cat.micaos.pocket.InboxCheck assets/test.ogg
jar cf test.jar -C test .
"$bt/aapt2" link -I "$platform" --manifest "$base/tests/android/AndroidManifest.xml" -A assets -o base.apk
"$bt/d8" --min-api 33 --lib "$platform" --classpath classes --output dex test.jar
(cd dex && zip -q ../base.apk classes*.dex)
"$bt/zipalign" -P 16 -f 4 base.apk aligned.apk
"$bt/apksigner" sign --ks "$base/private-mica/android-candidate.p12" --ks-pass "file:$base/private-mica/android-candidate.pass" --out test.apk aligned.apk
"${adb[@]}" install -r --no-incremental "$apk"
"${adb[@]}" install -r --no-incremental test.apk
report_crash() {
  local status=$? transcript
  # The instrumentation service can report a killed process with exit 0.
  # Check the final assertions and keep the OS reason before discarding the AVD.
  for transcript in result.log pocket.log; do
    if [[ -f $transcript ]] && grep -q 'Process crashed\.' "$transcript"; then
      "${adb[@]}" shell dumpsys activity exit-info cat.micaos.android | head -24 >&2 || true
      "${adb[@]}" logcat -d -b crash -t 64 AndroidRuntime:E '*:S' >&2 || true
      break
    fi
  done
  return "$status"
}
trap report_crash ERR
if [[ -n "${MICA_NETSIM:-}" ]]; then
  cd "$base"
  "$MICA_BLE_PYTHON" -u tests/ble/netsim.py
  exit 0
fi
if [[ -n "${MICA_TEST_POCKET:-}" ]]; then
  "${adb[@]}" shell am instrument -w -e pocket fixture cat.micaos.pocket.test/cat.micaos.pocket.Check | tee pocket.log
  grep -q 'MICA POCKET PASS' pocket.log
fi
if [[ ${MICA_TEST_CALENDAR:-0} = 1 ]]; then
  if [[ ${MICA_TEST_WRIST:-0} = 1 ]]; then
    "${adb[@]}" shell am instrument -w -e calendars fixture -e wrist display cat.micaos.pocket.test/cat.micaos.pocket.Check | tee result.log
    grep -q 'MICA WRIST PASS' result.log
  else
    "${adb[@]}" shell am instrument -w -e calendars fixture cat.micaos.pocket.test/cat.micaos.pocket.Check | tee result.log
  fi
  grep -q 'MICA CALENDAR PASS' result.log
else
  "${adb[@]}" shell am instrument -w cat.micaos.pocket.test/cat.micaos.pocket.Check | tee result.log
fi
grep -q 'MICA WORKSHOP PASS' result.log
grep -q 'MICA NODE QR PASS' result.log
if [[ -n "${MICA_WHISPER_TEST_MODEL:-}" ]]; then grep -q 'MICA WHISPER PASS' result.log; fi
grep -q 'MICA CHAT UI PASS' result.log
grep -q 'MICA DIAGNOSTIC PASS' result.log
grep -q 'MICA PLAYBACK PASS' result.log
grep -q 'MICA BACKUP PASS' result.log
grep -q 'MICA ANDROID PASS' result.log
