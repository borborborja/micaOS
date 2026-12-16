#!/usr/bin/env bash
# Build the pinned, standalone dictation engine. No Homebrew runtime or
# user-specific CPU feature selection in the distributable Apple Silicon CLI.
set -euo pipefail
cd "$(dirname "$0")/.."
base="$PWD/build/whisper"
out="$PWD/build/panel/native"
mkdir -p "$base" "$out"
cd "$base"
version=1.9.2
tarball="v$version.tar.gz"
if [[ ! -f $tarball ]]; then
  curl -fsSL --retry 3 "https://github.com/ggml-org/whisper.cpp/archive/refs/tags/$tarball" -o "$tarball.part"
  mv "$tarball.part" "$tarball"
fi
echo "a6abd064fcca8b85e794d205abf328c522e9451db43a3eadc178b883b7d0e9cd  $tarball" | shasum -a 256 -c -
src="whisper.cpp-$version"
[[ -d $src ]] || tar -xzf "$tarball"
# Preserve diagnostics without embedding the builder's absolute paths.
map="\"-ffile-prefix-map=$base=/whisper\""
cmake -S "$src" -B release -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_C_FLAGS="$map" -DCMAKE_CXX_FLAGS="$map" -DCMAKE_OBJC_FLAGS="$map" -DCMAKE_OBJCXX_FLAGS="$map" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DBUILD_SHARED_LIBS=OFF -DGGML_METAL=ON \
  -DGGML_METAL_EMBED_LIBRARY=ON -DGGML_NATIVE=OFF -DGGML_OPENMP=OFF -DGGML_BACKEND_DL=OFF \
  -DWHISPER_CURL=OFF -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_SERVER=OFF
cmake --build release --target whisper-cli --parallel 5
# Sign the complete Mach-O before the atomic rename. A running client may
# still be using the previous version while the installer is rebuilt.
stage="$(mktemp -d "$out/.whisper.XXXXXX")"
trap 'rm -f "$stage/mica-whisper"; rmdir "$stage"' EXIT
cp release/bin/whisper-cli "$stage/mica-whisper"
strip -x "$stage/mica-whisper"
if otool -L "$stage/mica-whisper" | tail -n +2 | grep -vE '^[[:space:]]+(/System/Library|/usr/lib)/'; then
  echo 'Unexpected non-system runtime dependency' >&2
  exit 1
fi
codesign --force --options runtime --sign "${MICA_MAC_SIGN_ID:--}" "$stage/mica-whisper"
codesign --verify --strict "$stage/mica-whisper"
"$stage/mica-whisper" --help > /dev/null 2>&1
mv -f "$stage/mica-whisper" "$out/mica-whisper"
