#!/usr/bin/env bash
# Pin the test simulator's compiler. The board and installer never need this SDK.
set -euo pipefail
cd "$(dirname "$0")/.."
case "$(uname -s)/$(uname -m)" in
  Darwin/arm64) arch=arm64-macos; sha=257b6c4cf1fa06006418c59e7c53a5ccf7d7020a8f18698ddef5550c17db3109 ;;
  Darwin/x86_64) arch=x86_64-macos; sha=6499bc021cfe4d9130505ea54e3fa2334c994db8839051fb400eefbbe55f3b52 ;;
  Linux/x86_64) arch=x86_64-linux; sha=92848e3c1e3ba924d88489232ab916af7e7ff143ae9dd5f0e437ee0ba4e88d72 ;;
  Linux/aarch64) arch=arm64-linux; sha=9f80f1cf1a9fcbcd205a9ac1f0a73b3e979b1f21a91838969429a4fd6401c76d ;;
  *) echo "Use a macOS or Linux machine for the simulator build"; exit 1 ;;
esac
sdk="wasi-sdk-35.0-$arch"
folder="$PWD/build/simulator"
mkdir -p "$folder"
if [[ ! -x "$folder/$sdk/bin/clang++" ]]; then
  url="https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-35/$sdk.tar.gz"
  curl -fsSL --retry 3 "$url" -o "$folder/$sdk.tar.gz"
  echo "$sha  $folder/$sdk.tar.gz" | shasum -a 256 -c -
  tar -xzf "$folder/$sdk.tar.gz" -C "$folder"
fi
"$folder/$sdk/bin/clang++" --version | head -1

"$folder/$sdk/bin/clang++" -std=c++17 -O3 -DNDEBUG -flto -mexec-model=reactor -fno-exceptions \
 -Wl,--strip-all -Wl,-z,stack-size=524288 -Wl,--initial-memory=16777216 \
 -Wno-unknown-pragmas -Itests/host -Ilibraries/Halo/src -IHaloWatch \
 simulator/main.cpp libraries/Halo/src/halo_{draw,ui,list,nav,roll}.cpp HaloWatch/src/halo_assets.cpp -o "$folder/mica.wasm"


python3 - <<'PY'
from pathlib import Path
import base64

src = Path("simulator")
page = (src / "index.html").read_text()
js = "\n".join((src / f).read_text() for f in ("runtime.js","app.js"))
assert "</script" not in js.lower()
out = Path("build/Prova-micaOS.html")
out.write_text(page.replace("/*JS*/",js).replace("/*STYLE*/",(src / "style.css").read_text())
                   .replace(">PROGRAM<",">" + base64.b64encode(Path("build/simulator/mica.wasm").read_bytes()).decode() + "<"))
print(f"{out} ({out.stat().st_size} bytes)")
PY
