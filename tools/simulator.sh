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

node tools/lamp.cjs "$folder"
compile() {
  name=$1
  shift
  "$folder/$sdk/bin/clang++" "$@" -std=c++17 -O3 -DNDEBUG -flto -mexec-model=reactor -fno-exceptions \
 -Wl,--strip-all -Wl,-z,stack-size=524288 -Wl,--initial-memory=16777216 \
 -Wno-unknown-pragmas -I"$folder" -Isimulator -Itests/host -Ilibraries/Halo/src -IHaloWatch \
 simulator/main.cpp libraries/Halo/src/halo_{draw,ui,list,nav,roll}.cpp HaloWatch/src/halo_assets.cpp HaloWatch/src/studio.cpp -o "$folder/$name.wasm"
}
compile mica
compile web -DMICA_WEB


python3 - <<'PY'
from pathlib import Path
from tools.atelier import workshop,portal
import base64

src = Path("simulator")
page = (src / "index.html").read_text()
js = workshop(visual=True)+"\n"+"\n".join((src / f).read_text() for f in ("runtime.js","workshop.js","panel.js","pocket.js","app.js"))
js=js.replace("CHIME_DATA",base64.b64encode((src/"chime.ogg").read_bytes()).decode())
assert "</script" not in js.lower()
# Use the shipped portal document, intercept only its transport and disable
# the hardware-specific file inputs. Form serialization stays identical.
panel=portal().replace(" autofocus","")
for key in ('type="file"','name="password"'):
    panel=panel.replace(key, key+' disabled')
panel=panel.replace('name="ssid"','name="ssid" placeholder="Xarxa fictícia"')
panel=panel.replace('type="password"','type="text" placeholder="Desactivada a la mostra"')
panel=panel.replace("Mantén aquesta xarxa connectada encara que no tingui internet.","El PIN només serveix per a la simulació.")
panel=panel.replace('Xarxa de casa</h2>','Xarxa de casa</h2><p>Prova-ho amb un nom inventat. No introdueixis dades privades.</p>')
panel=panel.replace("Assistent de veu</h2>","Assistent de veu</h2><p>La importació de claus està desactivada a la mostra.</p>")
panel=panel.replace("Notes de veu</h2>","Notes de veu</h2><p>La descàrrega és un arpegi de 0,6 s amb dues marques de mostra.</p>")
panel=panel.replace("Transfereix</button>","Simula l’actualització</button>")
start=panel.index("  const file=$('package').files")
end=panel.index("  show('Transferint el firmware",start)
panel=panel[:start]+"  const file='example',expected='ca71f302b48e06d1';\n"+panel[end:]
panel=panel.replace("await fetch(path,","await parent.panelSample(path,")
assert "await fetch(" not in panel and "parent.panelSample(" in panel
page=page.replace(">PANEL<",">"+base64.b64encode(panel.encode()).decode()+"<")
out = Path("build/Prova-micaOS.html")
out.write_text(page.replace("/*JS*/",js).replace("/*STYLE*/",(src / "style.css").read_text())
                   .replace(">PROGRAM<",">" + base64.b64encode(Path("build/simulator/mica.wasm").read_bytes()).decode() + "<"))
print(f"{out} ({out.stat().st_size} bytes)")
PY
python3 -m tools.browser
