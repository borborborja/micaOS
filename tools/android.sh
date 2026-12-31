#!/usr/bin/env bash
# No Gradle plugins or third-party SDKs. Set ANDROID_HOME and a JDK 17+.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
bt="$sdk/build-tools/${ANDROID_BUILD_TOOLS:-35.0.0}"
platform="$sdk/platforms/android-35/android.jar"
http="$sdk/platforms/android-35/optional/org.apache.http.legacy.jar"
if [[ -z "${JAVA_HOME:-}" && -d /opt/homebrew/opt/openjdk@17 ]]; then export JAVA_HOME=/opt/homebrew/opt/openjdk@17; fi
if [[ -n "${JAVA_HOME:-}" ]]; then export PATH="$JAVA_HOME/bin:$PATH"; fi
src="$PWD/companion/android"
out="$PWD/build/android"
private="$PWD/private-mica"
mkdir -p "$out"
cd "$out"
temp=$(mktemp -d "$out/tmp.XXXXXX")
trap 'rm -rf "$temp"' EXIT
cd "$temp"
mkdir classes dex assets
extra=$(python3 "$src/../../tools/android_libs.py")
IFS=: read -r -a jars <<< "$extra"
mkdir -p META-INF/services
printf '%s\n' org.slf4j.nop.NOPServiceProvider >META-INF/services/org.slf4j.spi.SLF4JServiceProvider
if [[ $# != 0 && ( $# != 1 || "$1" != --with-firmware ) ]]; then
  echo 'Usage: tools/android.sh [--with-firmware]' >&2; exit 2
fi
python3 "$src/../../tools/pocket_usb.py" "$temp/assets" "$@"
python3 "$src/../../tools/diary.py" "$temp/assets/Calendari.html"
"$src/../../tools/android_speech.sh" "$temp"
"$src/../../tools/simulator.sh" --pocket
python3 "$src/../../tools/atelier.py" --android --preview "$src/../../build/simulator/pocket.wasm" "$temp/assets/Taller.html"
"$bt/aapt2" compile --dir "$src/res" -o res.zip
"$bt/aapt2" link -I "$platform" --manifest "$src/AndroidManifest.xml" -A "$temp/assets" -o base.apk res.zip
javac -encoding UTF-8 --release 8 -classpath "$platform:$http:$extra" -d classes "$src"/src/cat/micaos/pocket/*.java
jar cf app.jar -C classes .
"$bt/d8" --min-api 33 --lib "$platform" --lib "$http" --output dex app.jar "${jars[@]}"
(export TZ=UTC && touch -t 200001010000 META-INF/services/* && zip -Xq base.apk META-INF/services/*)
(export TZ=UTC && touch -t 200001010000 lib/*/*.so && zip -Xq base.apk lib/*/*.so)
# Keep timestamps from changing the signed APK when reproducing the build.
(cd dex && export TZ=UTC && touch -t 200001010000 classes*.dex && zip -Xq ../base.apk classes*.dex)
"$bt/zipalign" -P 16 -f 4 base.apk aligned.apk
if [[ -n "${MICA_KEYSTORE:-}" ]]; then
  key=("$MICA_KEYSTORE" --ks-key-alias "${MICA_ALIAS:?}" --ks-pass env:MICA_STORE_PASS --key-pass env:MICA_KEY_PASS)
  apk="$out/Mica.apk"
else
  file="$private/android-candidate.p12"
  pass="$private/android-candidate.pass"
  if [[ ! -e "$file" && ! -e "$pass" ]]; then
    (
      umask 077
      mkdir -p "$private"
      set -C
      openssl rand -hex 32 > "$pass"
      keytool -genkeypair -keystore "$file" -storepass:file "$pass" -alias candidate -keyalg RSA \
        -keysize 3072 -validity 3650 -dname "CN=micaOS local candidate" -noprompt
    )
    echo "Keep an encrypted backup of private-mica for future Android and OTA updates."
  fi
  [[ -f "$pass" && -f "$file" ]] || { echo "Recover the missing Android key or password file from backup." >&2; exit 1; }
  key=("$file" --ks-pass "file:$pass" --ks-key-alias candidate)
  apk="$out/Mica-candidate.apk"
fi
"$bt/apksigner" sign --ks "${key[@]}" --out "$apk" aligned.apk
"$bt/apksigner" verify --verbose --print-certs "$apk"
echo "$apk"
