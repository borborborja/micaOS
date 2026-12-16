"""Collect notices from the exact Python runtime used to make the native bridge."""
from importlib.metadata import distribution
from pathlib import Path
import sys
import sysconfig

print("Mica Pont · macOS arm64 runtime and packaging notices")
py=Path(sysconfig.get_path("stdlib"))/"LICENSE.txt"
if not py.exists():
    raise FileNotFoundError(py)
print("\nPython",sys.version)
print(py.read_text())
for name in ("pyinstaller","cryptography","cffi","pycparser","pyserial","websockets","h11","certifi"):
    pkg=distribution(name)
    files=[f for f in pkg.files if ("LICENSE" in f.name.upper() or f.name.upper().startswith("COPYING"))]
    if name=="pyserial" and not files:
        print("pyserial "+pkg.version)
        print((Path(__file__).resolve().parents[1]/"licenses"/"pyserial.txt").read_text())
        continue
    if not files:
        raise ValueError(f"No installed license for {name}")
    print("\n"+name+" "+pkg.version)
    for path in files:
        print(path.name)
        print(pkg.locate_file(path).read_text(encoding="utf-8"))
