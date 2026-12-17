"""Build the authenticated, self-contained Mica Web client. No CDN or dynamic code."""
import base64
import hashlib
import json
from pathlib import Path
if __package__:
    from . import diary
    from .atelier import ROOT, read, workshop, task_dav
else:
    import diary
    from atelier import ROOT, read, workshop, task_dav

SRC=ROOT/"browser"
BUILD=ROOT/"build"


def segment(source,first,last):
    start=source.index(first)
    return source[start:source.index(last,start)]


def shared():
    # Keep one Studio parser and protocol for AP, Pocket, simulator and Web Serial.
    main=read("main.js")
    casa=read("casa.js")
    apps=read("apps.js")
    wire=read("wire.js")
    return "\n".join((
        segment((ROOT/"installer/app.js").read_text(),"async function readKey(","function diagnostics(").replace("encoder.encode","enc.encode"),
        segment(main,"  const text=new TextDecoder","  let tab="),
        segment(casa,"const canChange","function credentials"),
        segment(read("import.js"),"function mpxInfo(","function named("),
        "const checkRecipe=(()=>{",
        segment(read("pixels.js"),"const species=","const offsets="),
        segment(read("creator.js"),"function validateRecipe(","async function createAI"),
        "return validateRecipe;})();",
        segment(casa,"function matchesHome","function setupCasa"),
        "const builtinApps="+json.dumps([(ROOT/f"apps/{name}.micaapp").read_text() for name in ("casa","pomodoro","tasques")])+";",
        segment(apps,"const accents","function tile("),
        "function studioClient(service,report){let removed=false,online=true,current=null;",
        segment(wire,"const reasons","function reflectsChange"),
        "return {request:requestStudio,cancel(){if(current)current.cancel=true}};}",
        (ROOT/"simulator/workshop.js").read_text().split("function workshopDemo")[0],
    ))


def interface(name):
    return (SRC / name).read_text(encoding="utf-8").strip()


def shell(doc, *, offline=False):
    """Build the same controls for both transports, with one active watch."""
    stage = interface("stage.html")
    overview = interface("overview.html")
    restore = '<button id="welcomeBack" class="primary full" data-tab="profile" hidden><svg><use href="#i-lock"/></svg>Obre el perfil desat</button>'
    if offline:
        stage = (stage.replace('id="view"', 'id="page" role="status"')
                      .replace('id="restart"', 'id="reset"')
                      .replace("Reinicia el rellotge virtual i conserva la configuració", "Reinicia la prova i descarta els canvis")
                      .replace('id="speak"', 'id="speak" data-go="0"')
                      .replace("Connecta la veu", "Prova la veu"))
        stage = stage.replace("data-go=", "data-route=")
        overview = overview.replace("data-go=", "data-route=")
    note_action = '<button id="noteAction" hidden class="primary"><svg><use href="#i-note"/></svg><span></span></button>'
    stage = stage.replace("<!--NOTE_ACTION-->", "" if offline else note_action)
    stage = stage.replace("<!--NOTE_STRIP-->", "" if offline else interface("notes.html"))
    agenda = '<button id="manageAgenda" data-tab="agenda" class="flat"><svg><use href="#i-date"/></svg>Calendari</button>'
    overview = overview.replace("<!--AGENDA-->", agenda)
    overview = overview.replace("<!--RESTORE-->", "" if offline else restore)
    styles = [interface("style.css"), diary.read("style.css"), interface("layers.css").split("#layerInspector{",1)[0]]
    if offline:
        styles.append((ROOT/"simulator/style.css").read_text())
    for name,value in (("CALENDAR",diary.read("layout.html")),("ICONS",interface("icons.html")),("STAGE",stage),
                       ("NAV",interface("nav.html")),("OVERVIEW",overview)):
        token = "<!--" + name + "-->"
        assert doc.count(token) == 1
        doc = doc.replace(token,value)
    return doc.replace("/*STYLE*/","\n".join(styles))


def render():
    ino=BUILD/"firmware/HaloWatch.ino.bin"
    image=hashlib.sha256(ino.read_bytes()).hexdigest() if ino.is_file() else ""
    client="\n".join((SRC/(f+".js")).read_text() for f in (
        "common","direct","portable","watch","voice","question","notes","paper","audio-import","agenda","home","profile","design-import","transfer","bluetooth","watch-files","wrist","start"))
    client=client.replace("/*MIC_WORKLET*/",json.dumps((SRC/"microphone.js").read_text()))
    controls=segment((ROOT/"simulator/app.js").read_text(),"  let finger=null;","  function personalize(")
    client=client.replace("/*WATCH_INPUT*/",controls.replace('document.addEventListener("keydown"', 'canvas.addEventListener("keydown"'))
    code="\n".join(('"use strict";',interface("stage.js"),diary.script(),workshop(visual=True),task_dav(),(ROOT/"simulator/runtime.js").read_text(),
                     "(async()=>{",shared(),f'const BOARD_HASH="{image}";',client,
                     '})().catch(err=>{const box=document.getElementById("issue");box.hidden=false;'
                     'box.textContent=err.message || "No s’ha pogut obrir el rellotge.";});'))
    assert "</script" not in code.lower()
    doc=shell(interface("index.html"))
    for mark,content in (
        (">WASM<",">"+base64.b64encode((BUILD/"simulator/web.wasm").read_bytes()).decode()+"<"),
        ("/*JS*/",code)
    ):
        assert doc.count(mark)==1
        doc=doc.replace(mark,content)
    return doc


def create():
    out=BUILD/"Mica-Web.html"
    out.write_text(render(),encoding="utf-8")
    print(f"{out.name} ({out.stat().st_size} bytes)")


if __name__=="__main__":
    create()
