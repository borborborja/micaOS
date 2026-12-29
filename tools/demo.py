"""Build the standalone, network-free Mica Web workshop and peripheral fixtures."""
import base64
import json

if __package__:
    from .atelier import ROOT, read, workshop, portal
    from .browser import shell, interface, segment, diary
else:
    from atelier import ROOT, read, workshop, portal
    from browser import shell, interface, segment, diary

BUILD = ROOT / "build"


def render():
    src = ROOT / "simulator"
    page = shell((src/"index.html").read_text(), offline=True)
    exporter="\n".join(("function setupDemoProfile(g,el,program,onRestore,homePending){",
        segment(read("main.js"),"  const text=new TextDecoder","  let tab="),
        "const builtinApps="+json.dumps([(ROOT/f"apps/{name}.micaapp").read_text() for name in ("casa","pomodoro","tasques")])+";",
        interface("portable.js"),(src/"export.js").read_text(),"}"))
    js = diary.script()+interface("stage.js")+"\n"+workshop(visual=True)+"\n"+exporter+"\n"+"\n".join((src / f).read_text() for f in ("runtime.js","workshop.js","panel.js","pocket.js","app.js"))
    js=js.replace("CHIME_DATA",base64.b64encode((src/"chime.ogg").read_bytes()).decode())
    assert "</script" not in js.lower()
    # Use the shipped portal document, intercept only its transport and disable
    # the hardware-specific file inputs. Form serialization stays identical.
    panel=portal().replace(" autofocus","")
    markup,marker,scripts=panel.partition("<script>")
    for key in ('type="file"','name="password"'):
        markup=markup.replace(key, key+' disabled')
    panel=markup+marker+scripts
    panel=panel.replace('name="ssid"','name="ssid" placeholder="Xarxa fictícia"')
    panel=panel.replace(' type="password" autocomplete="new-password"',' type="text" placeholder="Desactivada a la mostra" autocomplete="off"')
    panel=panel.replace("Mantén aquesta xarxa connectada encara que el mòbil indiqui que no té internet.","El PIN només serveix per a la simulació.")
    panel=panel.replace('Wi-Fi i punt d’accés</h2>','Wi-Fi i punt d’accés</h2><p>Prova-ho amb un nom inventat. No introdueixis dades privades.</p>')
    panel=panel.replace("Assistent de veu</h2>","Assistent de veu</h2><p>La importació de claus està desactivada a la mostra.</p>")
    panel=panel.replace("Notes de veu</h2>","Notes de veu</h2><p>La descàrrega és un arpegi de 0,6 s amb dues marques de mostra.</p>")
    panel=panel.replace("Transfereix</button>","Simula l’actualització</button>")
    start=panel.index("  const file=$('package').files")
    end=panel.index("  show('Transferint el firmware",start)
    panel=panel[:start]+"  const file='example',expected='ca71f302b48e06d1';\n"+panel[end:]
    panel=panel.replace("await fetch(path,","await parent.panelSample(path,")
    assert "await fetch(" not in panel and "parent.panelSample(" in panel
    page=page.replace(">PANEL<",">"+base64.b64encode(panel.encode()).decode()+"<")
    wasm = base64.b64encode((BUILD / "simulator/mica.wasm").read_bytes()).decode()
    return page.replace("/*JS*/", js).replace(">PROGRAM<", ">" + wasm + "<")


if __name__ == "__main__":
    out = BUILD / "Prova-micaOS.html"
    out.write_text(render(), encoding="utf-8")
    print(f"{out} ({out.stat().st_size} bytes)")
