"""Build the authenticated, self-contained Mica Web client. No CDN or dynamic code."""
import base64
import hashlib
import json
from pathlib import Path
from tools.atelier import ROOT, read, workshop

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
        segment(main,"  const text=new TextDecoder","  let tab="),
        segment(casa,"const canChange","function credentials"),
        segment(read("import.js"),"function mpxInfo(","function named("),
        "const checkRecipe=(()=>{",
        segment(read("pixels.js"),"const species=","const offsets="),
        segment(read("creator.js"),"function validateRecipe(","async function createAI"),
        "return validateRecipe;})();",
        segment(casa,"function matchesHome","function setupCasa"),
        "const builtinApps=["+json.dumps((ROOT/"apps/casa.micaapp").read_text())+"];",
        segment(apps,"const accents","function tile("),
        "function studioClient(service,report){let removed=false,online=true,current=null;",
        segment(wire,"const reasons","function reflectsChange"),
        "return {request:requestStudio,cancel(){if(current)current.cancel=true}};}",
        (ROOT/"simulator/workshop.js").read_text().split("function workshopDemo")[0],
    ))


def create():
    ino=BUILD/"firmware/HaloWatch.ino.bin"
    image=hashlib.sha256(ino.read_bytes()).hexdigest() if ino.is_file() else ""
    client="\n".join((SRC/(f+".js")).read_text() for f in (
        "common","watch","voice","home","profile","transfer","bluetooth","wrist","start"))
    client=client.replace("/*MIC_WORKLET*/",json.dumps((SRC/"microphone.js").read_text()))
    controls=segment((ROOT/"simulator/app.js").read_text(),"  let finger=null;","  function personalize(")
    client=client.replace("/*WATCH_INPUT*/",controls.replace('document.addEventListener("keydown"', 'canvas.addEventListener("keydown"'))
    code="\n".join(('"use strict";',workshop(visual=True),(ROOT/"simulator/runtime.js").read_text(),
                     "(async()=>{",shared(),f'const BOARD_HASH="{image}";',client,
                     '})().catch(err=>{const box=document.getElementById("issue");box.hidden=false;'
                     'box.textContent=err.message || "No s’ha pogut obrir el rellotge.";});'))
    assert "</script" not in code.lower()
    doc=(SRC/"index.html").read_text()
    for mark,content in (
        ("/*STYLE*/",(SRC/"style.css").read_text()),
        (">WASM<",">"+base64.b64encode((BUILD/"simulator/web.wasm").read_bytes()).decode()+"<"),
        ("/*JS*/",code)
    ):
        assert doc.count(mark)==1
        doc=doc.replace(mark,content)
    out=BUILD/"Mica-Web.html"
    out.write_text(doc,encoding="utf-8")
    print(f"{out.name} ({out.stat().st_size} bytes)")


if __name__=="__main__":
    create()
