"""Create a separate Arduino build tree without modifying the release sources."""
from pathlib import Path
import shutil

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "build/qemu/sim"
for name in ("HaloWatch", "libraries"):
    if (OUT / name).exists():
        shutil.rmtree(OUT / name)
    shutil.copytree(ROOT / name, OUT / name)
halo = OUT / "libraries/Halo/src"
for filename in ("audio", "power", "touch", "display"):
    (halo / f"halo_{filename}.cpp").unlink()
shutil.copyfile(HERE / "hardware.cpp", halo / "hardware.cpp")
sketch = OUT / "HaloWatch/HaloWatch.ino"
for test in ("scenario.h", "portal_client.h", "home_client.h"):
    shutil.copyfile(HERE / test, sketch.with_name(test))
shutil.copyfile(HERE / "panel_radio.cpp", sketch.parent / "src/panel_radio.cpp")
shutil.copyfile(HERE / "casa_radio.cpp", sketch.parent / "src/casa_radio.cpp")
text = sketch.read_text()
assert text.count("void setup() {") == text.count("  Mica::poll();") == 1
text = text.replace("void setup() {", '#include "scenario.h"\nvoid setup() {')
text = text.replace("  Mica::poll();", "  Mica::poll();\n  scenario();")
text = text.replace("static void update(float dt) {", "static void reminderCheck();\nstatic void update(float dt) {")
text = text.replace("  clocks_tick();", "  clocks_tick();\n  reminderCheck();")
sketch.write_text(text)
