#!/usr/bin/env bash
# Only code and licenses go into Pocket. The optional multilingual weights
# live in private, non-backed-up storage on the phone.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:?Pass the absolute APK staging directory}"
ndk="${ANDROID_NDK_ROOT:-${ANDROID_HOME:-$HOME/Library/Android/sdk}/ndk/29.0.14206865}"
if [[ ! -f "$ndk/build/cmake/android.toolchain.cmake" ]]; then
  echo 'Install Android NDK 29.0.14206865 or set ANDROID_NDK_ROOT.' >&2
  exit 1
fi
base="$PWD/build/whisper"
mkdir -p "$base" "$out/assets"
archive="$base/v1.9.2.tar.gz"
if [[ ! -f "$archive" ]]; then
  curl -fsSL --retry 3 "https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.9.2.tar.gz" -o "$archive.part"
  mv "$archive.part" "$archive"
fi
echo "a6abd064fcca8b85e794d205abf328c522e9451db43a3eadc178b883b7d0e9cd  $archive" | shasum -a 256 -c -
src="$base/whisper.cpp-1.9.2"
[[ -d "$src" ]] || tar -C "$base" -xzf "$archive"
cp "$src/LICENSE" "$out/assets/whisper-license.txt"
export GIT_CEILING_DIRECTORIES="$base"
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1797379200}"
for abi in arm64-v8a armeabi-v7a x86_64 x86; do
  dir="$base/android-$abi"
  cmake -S "$PWD/companion/android/asr" -B "$dir" \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-33 -DANDROID_STL=c++_static \
    -DCMAKE_BUILD_TYPE=Release -DWHISPER_SOURCE="$src"
  cmake --build "$dir" --target mica_speech --parallel 5
  mkdir -p "$out/lib/$abi"
  cp "$dir/libmica_speech.so" "$out/lib/$abi/"
done
