"""Rebuild Pocket's offline editor with only the inputs available to Xcode."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
srcroot = root / "companion/apple"
project = srcroot / "MicaPocket.xcodeproj/project.pbxproj"
objects = json.loads(subprocess.check_output(["plutil", "-convert", "json", "-o", "-", project]))["objects"]
phase, = (item for item in objects.values()
          if item["isa"] == "PBXShellScriptBuildPhase" and item.get("name") == "Build offline workshop")
assets = ["Taller.html", "Calendari.html"]
assert phase["outputPaths"] == ["$(TARGET_BUILD_DIR)/$(UNLOCALIZED_RESOURCES_FOLDER_PATH)/"+name for name in assets]

with tempfile.TemporaryDirectory(prefix="Mica Pocket ") as workspace:
    sandbox = Path(workspace)
    paths = []
    for name in phase["inputPaths"]:
        source = Path(name.replace("$(SRCROOT)", str(srcroot))).resolve()
        target = sandbox / source.relative_to(root)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        paths.append(target)
    for index,name in enumerate(assets):
        result = sandbox / "Mica Pocket.app" / name
        subprocess.run([sys.executable, "-B", paths[index], result], cwd=sandbox, check=True)
        assert result.read_bytes() == (root / "build/apple" / name).read_bytes()
    print(f"Pocket · Xcode's {len(paths)} declared inputs reproduce the complete offline editor")
