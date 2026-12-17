"""Assemble the same local-only watch manager for Pocket, the AP and simulator."""
import argparse
import json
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


def native_document():
    return read("native.html").replace("/*TALLER*/", workshop()+"\n"+task_dav()).replace("/*POCKET*/", read("native.js"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--portal", action="store_true")
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text((portal() if args.portal else native_document()) + "\n", encoding="utf-8")
