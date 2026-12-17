"""Build the same offline calendar views, sources and parser for Pocket and Web."""
import base64
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "calendar"


def read(name):
    return (SRC / name).read_text(encoding="utf-8").strip()


def script():
    worker = "\n".join(read(f) for f in ("vendor/ical.es5.min.cjs", "core.js", "parse.js"))
    data = base64.b64encode(worker.encode()).decode()
    code = "\n".join(read(f+".js") for f in ("core", "sources", "view", "app"))
    assert code.count("/*CALENDAR_WORKER*/") == 1
    code = code.replace("/*CALENDAR_WORKER*/", json.dumps(data))
    return 'const MicaCalendar=(()=>{\n"use strict";\n'+code+"\n})();\n"


def document():
    code = script() + read("native.js")
    assert "</script" not in code.lower()
    return (read("pocket.html").replace("/*SCRIPT*/", code)
            .replace("/*STYLE*/",read("style.css")).replace("<!--CALENDAR-->",read("layout.html")))


if __name__=="__main__":
    path = Path(sys.argv[1]) if len(sys.argv)>1 else ROOT / "build" / "Calendari.html"
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(document(),encoding="utf-8")
    print(f"{path.name} ({path.stat().st_size} bytes)")
