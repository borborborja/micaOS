#!/usr/bin/env python3
"""Build a self-contained micaOS distribution from explicitly selected files."""
from __future__ import annotations

import argparse
import base64
import hashlib
from html import escape
from html.parser import HTMLParser
import json
import os
from pathlib import Path, PurePosixPath
import posixpath
import re
import shutil
import stat
import subprocess
import tarfile
import tempfile
import unicodedata
from urllib.parse import unquote, urlsplit
import zipfile
import zlib

from markdown_it import MarkdownIt

import browser
import demo
import diary
import flash
from atelier import APP_IDS, DESIGN_FILES, EXAMPLE_FILES, copy_catalogue, native_document, portal
from package_installer import controller, firmware_version, require_portable_binary
from update_site import check_site
from openclaw.dictation import MODELS
import sign_ota
from verify import digest, member, verify

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
SITE = BUILD / "installer"
TEMPLATES = ROOT / "installer" / "release"
PONT = ROOT / "tools" / "openclaw"
NATIVE = BUILD / "panel" / "native"
DOCS = {
    "guia": "Primer ús",
    "actualitzacions": "Actualitzacions i OTA",
    "connexions": "Connexions i Wi-Fi",
    "mica-web": "Mica Web",
    "openclaw": "Veu i OpenClaw",
    "pocket": "Mica Pocket",
    "notificacions": "Notificacions del mòbil",
    "pocket-copies-ota": "Còpies i actualitzacions",
    "diagnostic": "Diagnòstic de Pocket",
    "openclaw-node": "Node d’OpenClaw",
    "cataleg": "Catàleg",
    "calendari": "Calendari",
    "pomodoro-tasques": "Pomodoro i Tasques",
    "copies-audio": "Còpies d’àudio",
    "gestos": "Inici, dreceres i notificacions",
    "boto": "Botó BOOT",
    "taller": "Apps i mascotes",
    "mica2": "Dissenya amb MICA2",
    "mic2": "Binari i protocol",
    "casa": "Casa i càmeres",
    "funcions": "Funcions",
    "privacitat": "Privacitat",
    "release-checks": "Validació",
    "desenvolupament": "Compilació",
    "qemu": "Emulació Xtensa",
    "bluetooth": "Bluetooth virtual",
    "credits": "Crèdits",
}
PANEL_FILES = ("Inicia-el-pont.command", "Inicia-el-pont.cmd", "start.py", "panel.py", "web_app.py", "web_home.py", "web_calendar.py",
               "panel.html", "pocket_link.py", "realtime.py", "bridge.py", "assistant.py", "intents.py", "mica_book.py", "notes.py", "transcription.py", "dictation.py",
               "AppleModel.swift", "Unpack.swift", "requirements.lock", "requirements.txt")
CLI_FILES = ("flash.py", "verify.py", "qualify.py", "sign_ota.py", "halo_recordings.py",
             "requirements-flash.txt")
LICENSES = ("ical-js-MPL-2.0.txt", "ical.js-2.2.1.tgz", "Apache-2.0.txt", "Arduino-ESP32-LGPL-2.1.md", "FontAwesome.txt", "GoogleSansFlex-OFL.txt",
            "Whisper-MIT.txt", "opus.txt", "pyserial.txt")


def copy_file(source, dest):
    if not source.is_file() or source.is_symlink() or source.resolve() != source.absolute():
        raise ValueError(f"Missing file or symlink in release inputs · {source}")
    if dest.exists() or dest.is_symlink():
        raise ValueError(f"Duplicate release file · {dest}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, dest)
    dest.chmod(0o755 if source.stat().st_mode & 0o111 else 0o644)


def substitute(template, **fields):
    used = set()

    def change(match):
        name = match[1]
        used.add(name)
        return str(fields[name])

    result = re.sub(r"\{\{(\w+)\}\}", change, template)
    if used != set(fields):
        raise ValueError(f"Unmatched fields · {set(fields)-used}")
    return result


def page(folder, version, title, relative, body, *, sdk=False):
    installer = (ROOT / "installer/index.html").read_text()
    brand = re.search(r"<svg .*?</svg>", installer, re.DOTALL)[0]
    shell = "sdk-page.html" if sdk else "page.html"
    css = (TEMPLATES / "style.css").read_text()
    if sdk:
        css += (TEMPLATES / "sdk.css").read_text()
    html = substitute((TEMPLATES / shell).read_text(), version=version, title=escape(title),
                      css=css, brand=brand, content=body,
                      prefix="../" if "/" in relative else "")
    target = folder / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(html, encoding="utf-8")


def manuals(folder, info, commit, apk, with_model, archive, *, sdk=False):
    md = MarkdownIt("commonmark", {"html": False}).enable("table")
    images = set()
    chapters = {k: DOCS[k] for k in ("mica2", "mic2", "gestos", "boto", "credits")} if sdk else DOCS
    for doc, title in chapters.items():
        source = ROOT / ("tests/qemu/README.md" if doc == "qemu" else f"docs/{doc}.md")
        tokens = md.parse(source.read_text(encoding="utf-8"))
        headers = []
        anchors=set()
        for i, token in enumerate(tokens):
            if token.type=="heading_open":
                title_text=unicodedata.normalize("NFKD",tokens[i+1].content).encode("ascii","ignore").decode()
                slug=re.sub("[^a-z0-9]+","-",title_text.lower()).strip("-") or "seccio"
                anchor=slug
                suffix=1
                while anchor in anchors:
                    anchor=f"{slug}-{suffix}"
                    suffix+=1
                anchors.add(anchor)
                token.attrSet("id",anchor)
            if token.type == "table_open":
                headers = []
            elif token.type == "th_open":
                headers.append(tokens[i + 1].content)
            elif token.type == "tr_open":
                column = 0
            elif token.type == "td_open":
                if column and len(headers) > 2:
                    token.attrSet("data-label", headers[column])
                column += 1
        article = md.renderer.render(tokens, md.options, {})
        article = article.replace('href="../tests/qemu/README.md"', 'href="qemu.html"')
        article = article.replace('href="../../docs/', 'href="')
        # README and online guides use the published pages. The install kit
        # must retain the same navigation without an internet connection.
        site = 'href="https://borborborja.github.io/micaOS/'
        article = article.replace(site+'Prova-micaOS.html', 'href="../Prova-micaOS.html')
        if not sdk:
            article = article.replace(site+'Mica-Web.html"', 'href="../Installa-micaOS.html#gestiona"')
            article = article.replace(site+'#actualitza"', 'href="../Installa-micaOS.html#actualitza"')
            article = article.replace(site+'"', 'href="../Installa-micaOS.html"')
            article = article.replace(site+'latest.mica"', f'href="../micaOS-{info["version"]}.mica"')
        article = re.sub(r'href="([a-z0-9-]+)\.md(#[a-z0-9-]+)?"', r'href="\1.html\2"', article)
        article = article.replace("<table>", '<div class="tab"><table>').replace("</table>", "</table></div>")
        images.update(re.findall(r'(?:src|href)="(previews/[\w-]+\.png)"', article))
        links = []
        if sdk:
            # Keep contextual references to the full product as ordinary
            # text. Only manuals actually included in the kit are linked.
            for other in DOCS.keys() - chapters.keys():
                article = re.sub(r'<a href="' + other + r'\.html(#[^"]+)?">(.*?)</a>', r'\2', article)
        for slug, label in chapters.items():
            current = ' aria-current="page"' if slug == doc else ""
            links.append(f'<a href="{slug}.html"{current}>{label}</a>')
        body = ('<div class="manual"><aside aria-label="Manual de micaOS"><span class="eyebrow">Manual de micaOS</span>'
                + "".join(links) + '</aside><article>' + article + '</article></div>')
        page(folder, info["version"], title, f"docs/{doc}.html", body, sdk=sdk)
    source = (TEMPLATES / ("sdk.html" if sdk else "home.html")).read_text()
    images.update(re.findall(r'src="docs/(previews/[\w-]+\.png)"', source))
    for image in sorted(images):
        copy_file(ROOT / "docs" / image, folder / "docs" / image)
    if sdk:
        page(folder, info["version"], "Taller MICA2", "Comenca-aqui.html", source, sdk=True)
        return
    download = f'<a href="{archive.name}" download>Codi font <small>ZIP ↓</small></a>' if archive else ""
    home = substitute(source, version=info["version"], key=info["update"]["key"], source=download,
                      hash=info["parts"][3]["sha256"], commit=commit, apk=apk,
                      model="ja és a la carpeta Pont" if with_model else "es baixa des del pont")
    page(folder, info["version"], "Comença aquí", "Comenca-aqui.html", home)


class Links(HTMLParser):
    def __init__(self, base, html):
        super().__init__()
        self.base = base
        self.parent = html.parent.relative_to(base).as_posix()
        self.feed(html.read_text())

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if key not in {"href", "src"} or not value:
                continue
            url = urlsplit(value)
            if url.scheme in {"https", "http", "data", "mailto"}:
                continue
            if url.scheme or url.netloc:
                raise ValueError(f"Unexpected protocol · {value}")
            if url.path:
                name = posixpath.normpath(posixpath.join(self.parent, unquote(url.path)))
                member(self.base, name)


def check_simulator(simulator):
    if simulator != demo.render():
        raise ValueError("Rebuild the offline Mica Web client with the current sources and WASM.")


def check_workshop(folder, apk, mac):
    """Refuse to mix a new catalogue with any prebuilt copy of an earlier workshop."""
    for package, key in ((apk, "assets/Taller.html"), (mac, "Mica Pocket.app/Contents/Resources/Taller.html")):
        expected = (native_document(android=package == apk) + "\n").encode("utf-8")
        with zipfile.ZipFile(folder / "Pocket" / package) as archive:
            if package == apk:
                with tempfile.TemporaryDirectory() as work:
                    root = Path(work)
                    copy_catalogue(root / "catalogue")
                    assets = {"assets/" + p.relative_to(root).as_posix(): p.read_bytes()
                              for p in root.rglob("*") if p.is_file()}
                    actual = [p for p in archive.namelist() if p.startswith("assets/catalogue/")]
                    if sorted(actual) != sorted(assets) or any(archive.read(k) != v for k, v in assets.items()):
                        raise ValueError(f"Stale Pocket repository in {package}")
            for entry in archive.infolist():
                if not entry.is_dir():
                    require_portable_binary(archive.read(entry), package)
            if archive.namelist().count(key) != 1 or archive.read(key) != expected:
                raise ValueError(f"Stale Pocket workshop in {package}")
            calendar = key.replace("Taller.html","Calendari.html")
            if archive.namelist().count(calendar) != 1 or archive.read(calendar) != diary.document().encode("utf-8"):
                raise ValueError(f"Stale Pocket calendar in {package}")
    check_simulator((folder / "Prova-micaOS.html").read_text(encoding="utf-8"))
    image = (folder / "USB/images/firmware.bin").read_bytes()
    target = portal().encode("utf-8")
    # Compare text, independent of the deflate version and gzip OS byte.
    for match in re.finditer(rb"\x1f\x8b\x08", image):
        stream = zlib.decompressobj(31)
        try:
            raw = stream.decompress(image[match.start():], len(target) + 1)
        except zlib.error:
            continue
        if stream.eof and raw == target:
            return
    raise ValueError("Rebuild the firmware and installer with the current portal.")


def check_images():
    flash.segments(SITE, True)
    manifest = json.loads((SITE / "manifest.json").read_text())
    version = firmware_version()
    if version != manifest["version"] or manifest["channel"] not in ("candidate", "stable"):
        raise ValueError("Rebuild the installer with the current firmware version.")
    sequence = sign_ota.revision(version)
    public = SITE / "ota-public.pem"
    image = (SITE / "firmware.bin").read_bytes()
    require_portable_binary(image, "firmware.bin")
    if (BUILD / "firmware" / "HaloWatch.ino.bin").read_bytes() != image:
        raise ValueError("The Arduino output and installer firmware differ.")
    blob = (BUILD / f"micaOS-{version}.mica").read_bytes()
    if check_site(SITE) != blob:
        raise ValueError("The website and the local OTA package differ.")
    if sign_ota.verify(blob, public, sequence) != sequence or blob[sign_ota.HEADER:] != image:
        raise ValueError("The OTA package and USB installer differ.")
    if hashlib.sha256(sign_ota.key_der(sign_ota.private_path())).hexdigest() != manifest["update"]["key"]:
        raise ValueError("The signing key does not match the firmware.")
    installer = (BUILD / "Installa-micaOS.html").read_text()
    managed = browser.render()
    if controller(managed) not in installer or (SITE/"Mica-Web.html").read_text() != managed.replace(
            "<head>", '<head><meta name="mica-site" content="1">', 1):
        raise ValueError("Rebuild the installer with the current direct USB/Bluetooth controller.")
    payload = json.loads(re.search(r'id="payload">(\{.+?\})</script>', installer)[1])
    if (manifest != payload["manifest"] or set(payload["files"]) != {p["path"] for p in manifest["parts"]}
            or base64.b64decode(payload["envelope"], validate=True) != blob[:sign_ota.HEADER]
            or base64.b64decode(payload["key"], validate=True) != sign_ota.key_der(sign_ota.private_path())
            or payload["url"] != sign_ota.update_url()):
        raise ValueError("Standalone installer manifest mismatch.")
    for name, encoded in payload["files"].items():
        if base64.b64decode(encoded, validate=True) != (SITE / name).read_bytes():
            raise ValueError("Standalone USB segment mismatch.")
    return manifest


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args])


def source_zip(path, commit):
    name = path.stem + "/"
    git("archive", "--format=zip", "--prefix=" + name, "-o", str(path), commit)
    with zipfile.ZipFile(path) as archive:
        if archive.testzip() is not None:
            raise ValueError("Archive CRC mismatch.")
        for item in archive.infolist():
            parts = PurePosixPath(item.filename).parts
            if (not item.filename.startswith(name) or ".." in parts or
                    set(parts) & {"build", "node_modules", ".git", "private-mica", ".micaos", "__pycache__", "xcuserdata"} or
                    item.filename.lower().endswith((".pass", ".pem", ".key", ".sqlite3", ".p12", ".jks", ".env")) or
                    stat.S_ISLNK(item.external_attr >> 16)):
                raise ValueError(f"Unexpected path in sources · {item.filename}")
            if re.search(rb"-----BEGIN (?:EC |RSA |OPENSSH )?PRIVATE KEY-----", archive.read(item)):
                raise ValueError(f"Unexpected secret in sources · {item.filename}")


def sums(folder, name, files):
    text = "".join(f"{digest(path)}  {path.relative_to(folder).as_posix()}\n" for path in sorted(files))
    data = text.encode("utf-8")
    (folder / name).write_bytes(data)
    signature = sign_ota.openssl("dgst", "-sha256", "-sign", sign_ota.private_path(), data=data)
    target = folder / (name + ".sig")
    target.write_bytes(signature)
    sign_ota.openssl("dgst", "-sha256", "-verify", SITE / "ota-public.pem", "-signature", target, data=data)


def files_in(folder):
    return sorted(p for p in folder.rglob("*") if p.is_file())


def check_calendar_source():
    archive = ROOT / "licenses/ical.js-2.2.1.tgz"
    expected = "36482280d62cc50f0adddb0587612cff32b96df18eb9e2071ec9929c2e7b3107"
    if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
        raise ValueError("Unexpected ICAL.js archive")
    with tarfile.open(archive, "r:gz") as package:
        for name, target in (("dist/ical.es5.min.cjs", "calendar/vendor/ical.es5.min.cjs"),
                             ("LICENSE", "licenses/ical-js-MPL-2.0.txt")):
            with package.extractfile("package/" + name) as source:
                if source.read() != (ROOT / target).read_bytes():
                    raise ValueError(f"ICAL.js does not match the distributed sources · {name}")


def creator_files(folder):
    check_calendar_source()
    for name in DESIGN_FILES:
        path = Path("designs") / name
        copy_file(ROOT / path, folder / path)
    for name in ("mica.js", "mica.cjs", "buttons.js", "mica.schema.json", "schema.cjs"):
        path = Path("sdk") / name
        copy_file(ROOT / path, folder / path)


def stage_sdk(folder, info):
    creator_files(folder)
    copy_file(ROOT / "LICENSE", folder / "LICENSE")
    for filename in LICENSES:
        copy_file(ROOT / "licenses" / filename, folder / "licenses" / filename)
    simulator = (BUILD / "Prova-micaOS.html").read_text(encoding="utf-8")
    link = 'href="./Installa-micaOS.html">Instal·la per USB'
    manage = '<a class="connectWatch" href="./Installa-micaOS.html#gestiona"><b>Gestiona la Mica</b></a>'
    update = '<p><a class="connectWatch" href="./Installa-micaOS.html#actualitza" target="_blank" rel="noopener">Actualitza per Wi-Fi o baixa el .mica ↗</a></p>'
    check_simulator(simulator)
    if any(simulator.count(item) != 1 for item in (link,manage,update)):
        raise ValueError("Missing simulator link to the installer, its controller or OTA.")
    simulator = simulator.replace(update, "")
    simulator = simulator.replace(manage, 'El paquet complet inclou <b>Gestiona la Mica</b>')
    simulator = simulator.replace(link, 'href="./Comenca-aqui.html">Taller MICA2')
    (folder / "Prova-micaOS.html").write_text(simulator, encoding="utf-8")
    manuals(folder, info, None, None, False, None, sdk=True)
    for file in folder.rglob("*.html"):
        Links(folder, file)
    subprocess.run(["node", "sdk/schema.cjs", "--check"], cwd=folder, check=True)
    examples = ["designs/" + n for n in DESIGN_FILES]
    subprocess.run(["node", "sdk/mica.cjs", "check", *examples], cwd=folder, check=True)


def stage(folder, manifest, commit, whisper, source):
    version = manifest["version"]
    apk = "Mica.apk" if manifest["channel"] == "stable" else "Mica-candidate.apk"
    for filename in ("Installa-micaOS.html", "Prova-micaOS.html", f"micaOS-{version}.mica"):
        copy_file(BUILD / filename, folder / filename)
    for name, _, _ in flash.SEGMENTS:
        copy_file(SITE / name, folder / "USB/images" / name)
    for name in ("manifest.json", "ota-public.pem"):
        copy_file(SITE / name, folder / "USB/images" / name)
    for name in CLI_FILES:
        copy_file(ROOT / "tools" / name, folder / "USB" / name)
    client=BUILD/"Mica-Web.html"
    markup=client.read_text(encoding="utf-8")
    if markup != browser.render() or 'const BOARD_HASH="'+digest(SITE/"firmware.bin")+'";' not in markup:
        raise ValueError("Rebuild Mica Web against the current firmware, workshop and WASM.")
    copy_file(client,folder/"Pont"/client.name)
    mac_web=NATIVE.parent/"Mica Web.app"
    helpers=mac_web/"Contents/Helpers"
    for helper in ("Mica-Pont-arm64","mica-unpack","mica-apple","mica-whisper"):
        if digest(helpers/helper)!=digest(NATIVE/helper):
            raise ValueError("Rebuild the Mica Web app with the current helper binaries.")
    if digest(mac_web/"Contents/Resources/Installa-micaOS.html")!=digest(BUILD/"Installa-micaOS.html"):
        raise ValueError("Mismatched Mica Web installer.")
    launcher=mac_web/"Contents/MacOS/MicaWeb"
    require_portable_binary(launcher.read_bytes(),"MicaWeb")
    if (NATIVE.parent/"client.sha256").read_text().strip()!=digest(client):
        raise ValueError("Rebuild the embedded browser with tools/pack_bridge.sh.")
    for src in files_in(mac_web):
        copy_file(src,folder/mac_web.name/src.relative_to(mac_web))
    for name in ("Obre-Mica-Web.command","Obre-Mica-Web.cmd"):
        copy_file(TEMPLATES/name, folder/name)
    for name in PANEL_FILES:
        copy_file(PONT / name, folder / "Pont" / name)
    for name in ("Mica-Pont-arm64", "mica-apple", "mica-unpack", "mica-whisper", "THIRD-PARTY.txt"):
        if name != "THIRD-PARTY.txt":
            require_portable_binary((NATIVE / name).read_bytes(), name)
        copy_file(NATIVE / name, folder / "Pont" / name)
    if whisper:
        checksum=digest(whisper)
        filename=next((filename for _,filename,_,sha in MODELS.values() if checksum==sha),None)
        if not filename:
            raise ValueError("Use a multilingual Whisper GGML file verified by the panel.")
        copy_file(whisper, folder / "Pont" / filename)
    copy_file(BUILD / "android" / apk, folder / "Pocket" / apk)
    mac = "Mica-Pocket-macOS.zip"
    copy_file(BUILD / "apple" / mac, folder / "Pocket" / mac)
    for app_id in APP_IDS:
        path = Path("apps") / f"{app_id}.micaapp"
        copy_file(ROOT / path, folder / path)
    creator_files(folder)
    for name in EXAMPLE_FILES:
        path = Path("mascotes") / name
        copy_file(ROOT / path, folder / path)
    check_workshop(folder, apk, mac)
    copy_file(ROOT / "LICENSE", folder / "LICENSE")
    copy_file(SITE / "THIRD-PARTY.txt", folder / "USB/THIRD-PARTY.txt")
    copy_file(TEMPLATES / "Obre-micaOS.command", folder / "Obre-micaOS.command")
    for filename in LICENSES:
        copy_file(ROOT / "licenses" / filename, folder / "licenses" / filename)
    if source:
        copy_file(source, folder / source.name)
    manuals(folder, manifest, commit, apk, bool(whisper), source)
    sums(folder, "SHA256SUMS", files_in(folder))
    for file in [folder / "Comenca-aqui.html", *(folder / "docs").glob("*.html")]:
        Links(folder, file)
    fingerprint, checked = verify(folder, manifest["update"]["key"])
    print(f"Verified the signature and {len(checked)} files. OTA public key SHA-256 {fingerprint}")


def bundle(folder, path, *, web_only=False, sdk=False):
    with zipfile.ZipFile(path, "x", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for entry in files_in(folder):
            compression = zipfile.ZIP_STORED if entry.suffix == ".zip" or entry.name.startswith("ggml-") else zipfile.ZIP_DEFLATED
            archive.write(entry, entry.relative_to(folder.parent), compress_type=compression)
    with zipfile.ZipFile(path) as archive:
        if archive.testzip() is not None:
            raise ValueError("Distribution CRC mismatch.")
        helpers = ("Mica-Pont-arm64", "mica-whisper", "mica-unpack", "mica-apple")
        programs = ["Contents/MacOS/MicaWeb", *("Contents/Helpers/" + name for name in helpers)]
        if sdk:
            programs = ["sdk/mica.cjs"]
        elif not web_only:
            programs = ["Obre-micaOS.command", "Obre-Mica-Web.command", "Pont/Inicia-el-pont.command",
                        *("Pont/" + name for name in helpers), *("Mica Web.app/" + name for name in programs)]
        for name in programs:
            if not (archive.getinfo(f"{folder.name}/{name}").external_attr >> 16) & 0o111:
                raise ValueError(f"Missing executable mode · {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", action="store_true", help="Build just the offline MICA2 creator kit")
    parser.add_argument("--model", type=Path, default=BUILD / "voice-test" / MODELS["turbo"][1])
    parser.add_argument("--without-model", action="store_true", help="Download the dictation model in the panel later")
    parser.add_argument("--output", type=Path, default=BUILD)
    parser.add_argument("--preview", action="store_true", help="Local staging only, working tree may be dirty, no ZIP")
    opts = parser.parse_args()
    if opts.sdk and opts.without_model:
        parser.error("--sdk already omits the model and all native applications")
    info = {"version": firmware_version()} if opts.sdk else check_images()
    identity = None if opts.preview else git("rev-parse", "HEAD").decode("ascii").strip()
    if not opts.preview and git("status", "--porcelain"):
        parser.error("Commit the tested sources before packaging, or run --preview for a local test.")
    version = "micaOS-" + info["version"] + ("-light" if opts.without_model else "")
    if opts.sdk:
        version = "Mica-SDK-" + info["version"]
    if opts.preview:
        version += "-preview"
    target = opts.output.resolve()
    target.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target, prefix=".mica-") as base:
        tmp = Path(base)
        folder = tmp / version
        source = None
        if opts.sdk:
            stage_sdk(folder, info)
            if not opts.preview:
                dist = tmp / (version + ".zip")
                bundle(folder, dist, sdk=True)
                sums(tmp, version + ".sha256", [dist])
        else:
            if not opts.preview:
                source = tmp / f"{version}-source.zip"
                source_zip(source, identity)
            stage(folder, info, identity if source else "prova local", None if opts.without_model else opts.model, source)
        if source:
            dist = tmp / (version + ".zip")
            bundle(folder, dist)
            sums(tmp, version + ".sha256", [dist, source])
            if not opts.without_model:
                web = "Mica-Web-" + info["version"] + "-macOS-arm64"
                application = tmp / (web + ".zip")
                bundle(folder / "Mica Web.app", application, web_only=True)
                sums(tmp, web + ".sha256", [application])
        if not opts.preview and (git("status", "--porcelain") or git("rev-parse", "HEAD").decode().strip() != identity):
            raise ValueError("Sources changed during release.")
        for file in tmp.iterdir():
            if os.path.lexists(target / file.name):
                raise FileExistsError(f"Use --output with a new directory. Already present · {file.name}")
        for file in tmp.iterdir():
            file.rename(target / file.name)
            print(target / file.name)


if __name__ == "__main__":
    main()
