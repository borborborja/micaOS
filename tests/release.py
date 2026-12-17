"""Offline distribution acceptance checks. Never modifies the candidate."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zlib
from unittest import TestCase

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from verify import member, verify
from package_installer import require_portable_binary


def check(folder, expected=None):
    key,files=verify(folder,expected)
    wanted={"Comenca-aqui.html","Installa-micaOS.html","Prova-micaOS.html",
            "Pont/Inicia-el-pont.command","Pont/mica-whisper","Pocket/Mica-Pocket-macOS.zip"}
    wanted.update({"Obre-Mica-Web.command","Obre-Mica-Web.cmd","docs/mica-web.html",
                   "Pont/Mica-Web.html","Pont/web_app.py","Pont/web_home.py","Mica Web.app/Contents/MacOS/MicaWeb"})
    wanted.update({"docs/actualitzacions.html","docs/previews/ota-new.png","docs/previews/ota-review.png",
                   "docs/previews/ota-download.png","docs/previews/web-actualitza.png","docs/previews/ota-invalid.png"})
    wanted.update({"docs/copies-audio.html","docs/previews/copies-approve.png",
                   "docs/previews/copies.png","docs/previews/copies-disable.png"})
    wanted.update({"docs/connexions.html","docs/previews/wifi-status.png","docs/previews/web-wireless-ble.png"})
    wanted.update({"docs/pomodoro-tasques.html","apps/pomodoro.micaapp","apps/tasques.micaapp",
                   "docs/previews/tasques-widget.png","docs/previews/pomodoro-widget.png","docs/previews/web-tasks-caldav.png"})
    wanted.update({"docs/calendari.html", "Pont/web_calendar.py", "docs/previews/calendar-browser.png",
                   "licenses/ical-js-MPL-2.0.txt", "licenses/ical.js-2.2.1.tgz"})
    wanted.update({"docs/taller.html","docs/casa.html","docs/previews/camera-demo.png","mascotes/receptes.json","mascotes/Xispa.micapet","mascotes/Troc.micapet","mascotes/Nuc.micapet"})
    client=folder/"Mica Web.app"/"Contents"
    wanted.update({"docs/previews/mica-web.png","docs/previews/mica-bluetooth.png",
                   "Mica Web.app/Contents/Info.plist","Mica Web.app/Contents/Resources/AppIcon.icns",
                   "Mica Web.app/Contents/Resources/Installa-micaOS.html",
                   "Mica Web.app/Contents/Resources/Installer-THIRD-PARTY.txt"})
    for name in ("Mica-Pont-arm64","mica-unpack","mica-apple","mica-whisper"):
        wanted.add("Mica Web.app/Contents/Helpers/"+name)
        assert (client/"Helpers"/name).read_bytes()==(folder/"Pont"/name).read_bytes()
    assert (client/"Resources/Installa-micaOS.html").read_bytes()==(folder/"Installa-micaOS.html").read_bytes()
    designs={"designs/faces/"+n+".micaface" for n in ("meridia","marea","refugi","radar")}
    designs.update({"designs/apps/pot.micaapp","designs/apps/ritme.micaapp","designs/apps/llanterna.micaapp"})
    wanted.update(designs)
    wanted.update({"docs/mica2.html","docs/mic2.html","docs/boto.html","docs/gestos.html","docs/previews/dreceres.png","docs/previews/panells.png",
                   "docs/previews/inici.png","docs/previews/brisa-anells.png",
                   "docs/previews/esferes-mica2.png","docs/previews/apps-mica2.png","docs/previews/llanterna.png",
                   "sdk/mica.cjs","sdk/mica.js","sdk/buttons.js","sdk/mica.schema.json","sdk/schema.cjs"})
    assert wanted<=files,wanted-files
    subprocess.run(["node","sdk/schema.cjs","--check"],cwd=folder,check=True)
    subprocess.run(["node","sdk/mica.cjs","check",*sorted(designs)],cwd=folder,check=True)
    assert 'href="Prova-micaOS.html#crea"' in (folder/"Comenca-aqui.html").read_text()
    for link in ("docs/actualitzacions.html","docs/copies-audio.html", "Prova-micaOS.html#pomodoro", "Prova-micaOS.html#tasques", "docs/pomodoro-tasques.html",
                 "Prova-micaOS.html#calendari", "Prova-micaOS.html#wifi", "Installa-micaOS.html#gestiona", "docs/connexions.html"):
        assert f'href="{link}"' in (folder/"Comenca-aqui.html").read_text()
    for doc in ("connexions", "copies-audio"):
        assert 'href="../Installa-micaOS.html#gestiona"' in (folder/f"docs/{doc}.html").read_text()
    assert 'id="micaManager"' in (folder/"Installa-micaOS.html").read_text()
    # The table parser must not eat the right-hand side of a logical OR.
    guide=(folder/"docs/mica2.html").read_text(encoding="utf-8")
    assert "<code>hour24 &gt;= 20 || hour24 &lt; 7</code>" in guide
    assert "(!live || second % 2 == 0)</code>" in guide
    names={"aigua","punts","daus","respira","compta","llengua","repartim","series","casa","pomodoro","tasques"}
    assert {f for f in files if f.startswith("apps/")}=={"apps/"+name+".micaapp" for name in names}
    for name in names:
        data=(folder/"apps"/(name+".micaapp")).read_bytes()
        assert len(data)<=2048 and data.decode("utf-8").startswith("MICA1|"+name+"|")
    for name,crc in (("Troc",0x972bc072),("Xispa",0x31594954),("Nuc",0x8452632e)):
        data=(folder/"mascotes"/(name+".micapet")).read_bytes()
        assert data[:5]==b"MPX1I" and len(data)==51326 and zlib.crc32(data)==crc
    subprocess.run([sys.executable,"USB/flash.py","check"],cwd=folder,check=True)
    subprocess.run([sys.executable,"USB/verify.py","--key-sha256",key],cwd=folder,check=True)
    subprocess.run([sys.executable,"USB/sign_ota.py","--public","USB/images/ota-public.pem",
                    str(next(folder.glob("*.mica")).resolve())],cwd=folder,check=True)
    must_fail=TestCase().assertRaises
    for test in (b"/Users/person/code/foo.c",b"/home/person/code/foo.c",rb"C:\Users\person\foo.c"):
        with must_fail(ValueError):
            require_portable_binary(b"\x00" + test + b"\x00","test")
    require_portable_binary(b"/opus/src/opus_decoder.c\x00/arduino-esp32/hal.c","test")
    with must_fail(ValueError):
        verify(folder,"0"*64)
    for traversal in ["", "/", "../openclaw", "USB/../LICENSE", "USB/./verify.py", "C:\\firmware.bin"]:
        with must_fail(ValueError):
            member(folder,traversal)
    with tempfile.TemporaryDirectory() as d:
        shadow=Path(d)
        # A partial clone is sufficient. The first hash must be checked
        # before any other file is trusted. The input folder stays untouched.
        first=(folder/"SHA256SUMS").read_text().splitlines()[0].split("  ",1)[1]
        for name in (first,"SHA256SUMS","SHA256SUMS.sig","USB/images/ota-public.pem"):
            dest=shadow/name
            dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(folder/name,dest)
        (shadow/first).write_bytes(b"tamper")
        with TestCase().assertRaisesRegex(ValueError,"empremta"):
            verify(shadow,key)
        (shadow/first).unlink()
        (shadow/first).symlink_to((folder/first).resolve())
        with TestCase().assertRaisesRegex(ValueError,"Enlla"):
            verify(shadow,key)
        with (shadow/"SHA256SUMS").open("a") as out:
            out.write("0"*64+"  different\n")
        with TestCase().assertRaisesRegex(ValueError,"signatura"):
            verify(shadow,key)
    print("Release manifest, public key, signed image, USB table, traversal and tampering tests OK")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("folder",type=Path)
    parser.add_argument("--key-sha256")
    args=parser.parse_args()
    check(args.folder.resolve(),args.key_sha256)
