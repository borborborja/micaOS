"""Assemble the same local-only watch manager for Pocket, the AP and simulator."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ATELIER = ROOT / "atelier"
APP_IDS = ("aigua", "casa", "daus", "respira", "punts", "llengua", "compta", "series", "repartim")
EXAMPLE_FILES = ("Xispa.micapet", "Troc.micapet", "Nuc.micapet", "receptes.json")


def read(name):
    return (ATELIER / name).read_text(encoding="utf-8").strip()


def workshop():
    catalog = []
    for app_id in APP_IDS:
        body = (ROOT / "apps" / f"{app_id}.micaapp").read_text(encoding="utf-8")
        assert body.startswith(f"MICA1|{app_id}|") and len(body.encode()) <= 2048
        catalog.append(body)
    script = read("main.js")
    for marker, value in {
        "LAYOUT": "<style>\n" + read("style.css") + "\n</style>\n" + read("layout.html"),
        "CATALOG": catalog,
        "EXAMPLES": json.loads((ROOT / "mascotes/receptes.json").read_text(encoding="utf-8")),
    }.items():
        script = script.replace("/*" + marker + "*/", json.dumps(value, ensure_ascii=False).replace("<", "\\u003c"))
    for name in ("wire", "apps", "casa", "pixels", "import", "creator", "paint", "coat"):
        script = script.replace(f"/*{name}*/", read(f"{name}.js"))
    assert "</script" not in script.lower()
    return script


def portal():
    page = (ROOT / "portal/index.html").read_text(encoding="utf-8")
    return page.replace("/*TALLER*/", workshop())


def native_document():
    return read("native.html").replace("/*TALLER*/", workshop()).replace("/*POCKET*/", read("native.js"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--portal", action="store_true")
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text((portal() if args.portal else native_document()) + "\n", encoding="utf-8")
