"""Assemble the same local-only watch manager for Pocket, the AP and simulator."""
import argparse
import base64
from hashlib import sha256
import json
import re
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ATELIER = ROOT / "atelier"
APP_IDS = ("aigua", "casa", "daus", "respira", "punts", "llengua", "compta", "series", "repartim", "pomodoro", "tasques")
DESIGN_FILES = ("faces/marea.micaface", "faces/meridia.micaface", "faces/radar.micaface",
                "faces/refugi.micaface", "apps/pot.micaapp", "apps/ritme.micaapp", "apps/llanterna.micaapp")
EXAMPLE_FILES = ("Xispa.micapet", "Troc.micapet", "Nuc.micapet", "receptes.json")


def read(name):
    return (ATELIER / name).read_text(encoding="utf-8").strip()


def workshop(*, visual=False):
    catalog = []
    for app_id in APP_IDS:
        body = (ROOT / "apps" / f"{app_id}.micaapp").read_text(encoding="utf-8")
        assert body.startswith(f"MICA1|{app_id}|") and len(body.encode()) <= 2048
        catalog.append(body)
    examples = [(ROOT / "designs" / name).read_text(encoding="utf-8") for name in DESIGN_FILES]
    script = read("main.js").replace("/*design*/",read("design.js"))
    extra = ROOT / "browser"
    styles = read("style.css") + "\n" + read("arrange.css")
    if visual:
        styles += "\n" + (extra / "layers.css").read_text(encoding="utf-8")
    script = script.replace("/*VISUAL*/", (extra / "layers.js").read_text(encoding="utf-8") if visual else "")
    for marker, value in {
        "LAYOUT": "<style>\n" + styles + "\n</style>\n" + read("layout.html"),
        "CATALOG": catalog,
        "DESIGNS": examples,
        "EXAMPLES": json.loads((ROOT / "mascotes/receptes.json").read_text(encoding="utf-8")),
    }.items():
        script = script.replace("/*" + marker + "*/", json.dumps(value, ensure_ascii=False).replace("<", "\\u003c"))
    for name in ("wire", "apps", "arrange", "casa", "tasks", "pixels", "import", "creator", "paint", "coat"):
        script = script.replace(f"/*{name}*/", read(f"{name}.js"))
    shared = [(ROOT / "sdk" / item).read_text(encoding="utf-8") for item in ("buttons.js","mica.js")]
    networks = read("wifi.js").replace("/*WIFI_STYLE*/", json.dumps(read("wifi.css"), ensure_ascii=False))
    copies = read("backup.js").replace("/*COPIES_UI*/", json.dumps(read("backup.html"), ensure_ascii=False))
    script = "\n".join(shared + [networks,copies,read("taskwire.js"),script])
    assert "</script" not in script.lower()
    return script


def task_dav():
    # Keep one URL policy, discovery flow and multistatus parser for events
    # and tasks. A panel never needs the DAV client or third-party parser.
    common = (ROOT / "calendar/sources.js").read_text(encoding="utf-8")
    return read("taskdav.js").replace("/*DAV_COMMON*/", common[:common.index("async function fetchEvents(")])


def portal():
    page = (ROOT / "portal/index.html").read_text(encoding="utf-8")
    return page.replace("/*TALLER*/", workshop())


def native_document(*, android=False, preview=None):
    if preview and not android:
        raise ValueError("The Android workshop preview requires --android")
    ui = workshop(visual=bool(preview))
    template = read("native.html")
    native = read("native.js")
    if preview:
        # The only WebAssembly program is a fixed local renderer packaged
        # in the signed APK. Packages remain data parsed by Scene::Program.
        data = base64.b64encode(preview.read_bytes()).decode("ascii")
        runtime = (ROOT / "simulator" / "runtime.js").read_text(encoding="utf-8")
        ui += "\n" + runtime
        native = native.replace('/*POCKET_PREVIEW*/""', json.dumps(data))
        template = template.replace("script-src 'unsafe-inline'", "script-src 'unsafe-inline' 'wasm-unsafe-eval'")
    if android:
        shop = read("catalogue.js").replace('/*STORE_CSS*/""', json.dumps(read("catalogue.css")))
        assert "</script" not in shop.lower()
        ui = ui.replace("/*POCKET_CATALOGUE*/", shop)
    return template.replace("/*TALLER*/", ui+"\n"+task_dav()).replace("/*POCKET*/", native)


def copy_catalogue(destination):
    """Package only the public resources named in this exact index."""
    folder = ROOT / "catalogue"
    index = (folder / "index.micarepo").read_bytes()
    lines = index.decode("utf-8").splitlines()
    if not 2 <= len(lines) <= 65 or len(index) > 20480 or lines[0] != "MICA-REPO|1|micaOS":
        raise ValueError("Invalid built-in catalogue")
    assets = destination / "data"
    assets.mkdir(parents=True, exist_ok=True)
    for row in lines[1:]:
        kind, _, _, size, crc, binary, _, _, _, _, preview = row.split("|")
        for digest, ext in [(binary, ".bin"), (preview, ".png")]:
            if ext == ".png" and digest == "-":
                continue
            if not re.fullmatch("[0-9a-f]{64}", digest):
                raise ValueError("Invalid digest")
            name = digest + ext
            origin = folder / "data" / name
            limit = 98304 if ext == ".png" else 51326 if kind == "pet" else 12288
            if origin.is_symlink() or not 0 < origin.stat().st_size <= limit:
                raise ValueError("Invalid resource " + name)
            data = origin.read_bytes()
            if sha256(data).hexdigest() != digest or (ext == ".bin" and
                    (len(data) != int(size) or f"{zlib.crc32(data):08x}" != crc)):
                raise ValueError("Catalogue changed, rebuild with tools/catalogue.cjs")
            (assets / name).write_bytes(data)
    (destination / "index.micarepo").write_bytes(index)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--portal", action="store_true")
    parser.add_argument("--android", action="store_true")
    parser.add_argument("--preview", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    if args.android:
        copy_catalogue(args.out.parent / "catalogue")
    args.out.write_text((portal() if args.portal else native_document(android=args.android, preview=args.preview)) + "\n", encoding="utf-8")
