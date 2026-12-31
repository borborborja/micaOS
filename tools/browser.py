"""Build the authenticated, self-contained Mica Web client. No CDN or dynamic code."""
import base64
import hashlib
import json
import subprocess
from pathlib import Path
if __package__:
    from . import diary
    from .atelier import ROOT, read, workshop, task_dav, desk
else:
    import diary
    from atelier import ROOT, read, workshop, task_dav, desk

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
        "const {mpxInfo,petSize}=MicaPet;",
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
    else:
        overview = overview.replace("<h1>La teva Mica<span>.</span></h1>", "<h2>Rellotge virtual</h2>")
        doc = doc.replace("<!--MANAGER-->", interface("manage.html"))
        styles.extend(("/*PK_STYLE*/", interface("manager.css")))
    for name,value in (("CALENDAR",diary.read("layout.html")),("ICONS",interface("icons.html")),("STAGE",stage),
                       ("NAV",interface("nav.html") if offline else "<!--PK_NAV-->"),("OVERVIEW",overview)):
        token = "<!--" + name + "-->"
        assert doc.count(token) == 1
        doc = doc.replace(token,value)
    return doc.replace("/*STYLE*/","\n".join(styles))


def render(*, image_bytes=None, wasm=None, public_pem=None):
    ino=BUILD/"firmware/HaloWatch.ino.bin"
    raw=image_bytes if image_bytes is not None else (ino.read_bytes() if ino.is_file() else b"")
    if wasm is None:
        wasm=(BUILD/"simulator/web.wasm").read_bytes()
    public_pem=public_pem or BUILD/"mica/ota-public.pem"
    image=hashlib.sha256(raw).hexdigest() if raw else ""
    keys={}
    for channel in ("release","pocket"):
        key=(ROOT/"tools"/("ota-"+channel+".spki")).read_text(encoding="ascii").strip()
        if channel=="release" and public_pem.exists():
            lines=public_pem.read_text(encoding="ascii").splitlines()
            key="".join(line for line in lines if not line.startswith("-"))
        der=base64.b64decode(key,validate=True)
        if len(der)==91 and der in raw:
            keys[channel]=key
    client="\n".join((SRC/(f+".js")).read_text() for f in (
        "common","direct","portable","watch","voice","question","notes","paper","audio-import","agenda","home","profile","design-import","transfer","bluetooth","cable","watch-files","wrist","portable-wire","watch-archive","watch-link","cable-notes","upgrade","manager","start"))
    client=client.replace("/*MIC_WORKLET*/",json.dumps((SRC/"microphone.js").read_text()))
    controls=segment((ROOT/"simulator/app.js").read_text(),"  let finger=null;","  function personalize(")
    client=client.replace("/*WATCH_INPUT*/",controls.replace('document.addEventListener("keydown"', 'canvas.addEventListener("keydown"'))
    code="\n".join(('"use strict";',"/*PK_SCRIPT*/",interface("stage.js"),diary.script(),workshop(visual=True,market=True),task_dav(),(ROOT/"simulator/runtime.js").read_text(),
                     "(async()=>{",shared(),f'const BOARD_HASH="{image}";',f'const UPDATE_KEYS={json.dumps(keys)};',client,
                     '})().catch(err=>{const box=document.getElementById("issue");box.hidden=false;'
                     'box.textContent=err.message || "No s’ha pogut obrir el rellotge.";});'))
    assert "</script" not in code.lower()
    doc=shell(interface("index.html"))
    for mark,content in (
        (">WASM<",">"+base64.b64encode(wasm).decode()+"<"),
        ("/*JS*/",code)
    ):
        assert doc.count(mark)==1
        doc=doc.replace(mark,content)
    return desk(doc, embedded=False)


def create():
    out=BUILD/"Mica-Web.html"
    out.write_text(render(),encoding="utf-8")
    print(f"{out.name} ({out.stat().st_size} bytes)")


def release_bundle():
    """Add the verified public update to a standalone copy of Mica Web."""
    import sign_ota
    from package_installer import firmware_version
    from update_site import approved
    version=firmware_version()
    package=BUILD/f"micaOS-{version}.mica"
    data=approved(package,candidate="-rc" in version)
    image=(BUILD/"firmware/HaloWatch.ino.bin").read_bytes()
    if data[sign_ota.HEADER:]!=image:
        raise ValueError("Mica Web and the signed firmware must have the same image")
    subprocess.run([str(ROOT/"tools/simulator.sh"),"--web-wasm"], cwd=ROOT, check=True)
    doc=render()
    assert doc.count("</head>")==1 and f'const BOARD_HASH="{hashlib.sha256(image).hexdigest()}"' in doc
    tag=(f'<script type="application/octet-stream" id="fwIncluded" data-name="{package.name}">'
         +base64.b64encode(data).decode("ascii")+'</script>')
    out=BUILD/f"Mica-Web-{version}.html"
    out.write_text(doc.replace("</head>",tag+"</head>"),encoding="utf-8")
    print(f"{out.name} ({out.stat().st_size} bytes) · {package.name}")


def pocket_bundle():
    """Optional standalone beta file. It cannot change the stable site,
    generate signatures, or package a different image from the one in Pocket."""
    import html
    import pocket_ota
    from package_installer import firmware_version
    version=firmware_version()
    image=(BUILD/"firmware/HaloWatch.ino.bin").read_bytes()
    header=pocket_ota.PROOF.read_bytes()
    pocket_ota.check(image, version, header)
    # Android refreshes pocket.wasm only. A cached web.wasm can still contain
    # the previous watch gestures even when the embedded OTA is up to date.
    subprocess.run([str(ROOT/"tools/simulator.sh"),"--web-wasm"], cwd=ROOT, check=True)
    revision=f"{version}.{pocket_ota.BETA}"
    package=BUILD/f"micaOS-{revision}.micabeta"
    out=BUILD/f"Mica-Web-{revision}.html"
    data=header+image
    tag=(f'<script type="application/octet-stream" id="fwIncluded" data-beta="{pocket_ota.BETA}" '
         f'data-name="{html.escape(package.name)}">'+base64.b64encode(data).decode("ascii")+'</script>')
    doc=render()
    assert doc.count("</head>")==1 and f'const BOARD_HASH="{hashlib.sha256(image).hexdigest()}"' in doc
    out.write_text(doc.replace("</head>",tag+"</head>"),encoding="utf-8")
    package.write_bytes(data)
    print(f"{out.name} ({out.stat().st_size} bytes) · {package.name}")


if __name__=="__main__":
    import argparse
    cli=argparse.ArgumentParser(description=__doc__)
    group=cli.add_mutually_exclusive_group()
    group.add_argument("--release",action="store_true",help="embed a verified public .mica in an offline download")
    group.add_argument("--pocket",action="store_true",help="bundle the already signed beta OTA in a separate web download")
    options=cli.parse_args()
    if options.pocket or options.release:
        if __package__:
            # The OTA utilities use sibling imports when run as scripts.
            import sys
            sys.path.insert(0, str(ROOT/"tools"))
        (pocket_bundle if options.pocket else release_bundle)()
    else:
        create()
