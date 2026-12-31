#!/usr/bin/env python3
"""Stage the project homepage, watch manager and installer for GitHub Pages.

The original installer ZIP is also a self-hosting API. Keep its file layout
and all of the release's signed data intact. Work in a new public directory.
"""
import argparse
import base64
import hashlib
from html import escape
import json
from pathlib import Path
import re
import shutil
from urllib.parse import urljoin

import browser
import sign_ota
from package_installer import ROOT, firmware_version
from update_site import PUBLIC, check_site

SITE = ROOT / "website"
PAGES = {"ca": "index.html", "es": "es.html", "en": "en.html"}


def stamp(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()[:16]


def landing(out):
    template = (SITE / "home.html").read_text(encoding="utf-8")
    translations = json.loads((SITE / "home.json").read_text(encoding="utf-8"))
    fields = set(re.findall(r"{{(\w+)}}", template))
    if translations.keys() != PAGES.keys():
        raise ValueError("Incomplete site languages")
    for filename in ("home.js", "home.css", "mica.svg"):
        shutil.copyfile(SITE / filename, out / filename)
    for lang, page in PAGES.items():
        name = "mica.png" if lang == "ca" else f"start-{lang}.png"
        params = dict(translations[lang], lang=lang, home=page, face=name,
                      version=firmware_version(), style=stamp(out / "home.css"),
                      script=stamp(out / "home.js"), query="" if lang == "ca" else "?lang=" + lang,
                      base=urljoin(sign_ota.update_url(), "./"),
                      readme="README.md" if lang == "en" else f"README.{lang}.md")
        if params.keys() != fields:
            raise ValueError(f"{lang} web translation mismatch: {fields ^ params.keys()}")
        html = re.sub(r"{{(\w+)}}", lambda m: escape(params[m[1]]), template)
        html = html.replace(f'<a lang="{lang}"', f'<a lang="{lang}" aria-current="page"')
        (out / page).write_text(html, encoding="utf-8")
        gallery = ROOT / "docs" / "showcase"
        shutil.copyfile(gallery / f"mica-{lang}.webp", out / f"cover-{lang}.webp")
        for picture in ("chat-thread", "recording", "agent-gala", "analog"):
            asset = f"{picture}-{lang}.png"
            shutil.copyfile(gallery / asset, out / asset)
        if lang != "ca":
            shutil.copyfile(gallery / name, out / name)


def labels(*groups):
    phrases = {}
    for group in ("common", *groups):
        source = json.loads((SITE / (group + ".json")).read_text(encoding="utf-8"))
        for key, translations in source.items():
            if (not key or key in phrases or not isinstance(translations, list) or len(translations) != 2
                    or not all(isinstance(s, str) and s.strip() for s in translations)):
                raise ValueError(f"Bad translation in {group}: {key}")
            slots = sorted(re.findall(r"\{\d+\}", key))
            if any(sorted(re.findall(r"\{\d+\}", value)) != slots for value in translations):
                raise ValueError(f"Lost template value in {group}: {key}")
            phrases[key] = translations
    script = (SITE / "language.js").read_text(encoding="utf-8").strip()
    return script.replace("/*LABELS*/{}", json.dumps(phrases, ensure_ascii=False).replace("<", "\\u003c"))


def manager(source, blob):
    # Reuse the exact simulator and firmware of the release. A Pages refresh
    # never compiles firmware, signs anything or uses a local build directory.
    old = (source / "Mica-Web.html").read_text(encoding="utf-8")
    image = blob[sign_ota.HEADER:]
    expected = hashlib.sha256(image).hexdigest()
    marker = f'const BOARD_HASH="{expected}"'
    program = re.findall(r'id="program">([A-Za-z0-9+/=]+)</script>', old)
    if old.count(marker) != 1 or len(program) != 1:
        raise ValueError("Unexpected Mica Web build or firmware")
    wasm = base64.b64decode(program[0], validate=True)
    if not wasm.startswith(b"\x00asm\x01\x00\x00\x00"):
        raise ValueError("Missing simulator")
    html = browser.render(image_bytes=image, wasm=wasm, public_pem=source / "ota-public.pem")
    if html.count(marker) != 1 or html.count("<head>") != 1 or html.count("/*WEBSITE_LABELS*/null") != 1:
        raise ValueError("Web client does not match the release")
    html = html.replace("/*WEBSITE_LABELS*/null", labels("manager", "panels"), 1)
    html = html.replace('href="data:,"', 'href="mica.svg"', 1)
    return html.replace("<head>", '<head><meta name="mica-site" content="2">', 1)


def localize(page, name):
    trailer = (SITE / (name + ".js")).read_text(encoding="utf-8")
    script = "(() => {\nconst site = " + labels(name) + ";\n" + trailer + "\n})();"
    if "</script" in script.lower() or page.count("</body>") != 1:
        raise ValueError(f"Unexpected {name} page")
    return page.replace("</body>", "<script>" + script + "</script>\n</body>")


def stage(source, out, pinned):
    blob = check_site(source, pinned=pinned)
    if out.exists() and (out.is_symlink() or not out.is_dir() or any(out.iterdir())):
        raise ValueError("Choose an empty directory for the website")
    out.mkdir(parents=True, exist_ok=True)
    for name in PUBLIC:
        if name not in ("index.html", "Mica-Web.html", "Prova-micaOS.html"):
            shutil.copyfile(source / name, out / name)
    # The installer keeps its own document so visiting a project description
    # cannot start an OTA probe, load esptool or request device access.
    installer = (source / "index.html").read_text(encoding="utf-8")
    installer = installer.replace('href="./style.css"', f'href="./style.css?v={stamp(out / "style.css")}"')
    installer = installer.replace('src="./app.js"', f'src="./app.js?v={stamp(out / "app.js")}"')
    installer = installer.replace('class="brand" href="#install-panel"', 'class="brand" href="index.html"')
    installer = installer.replace('content="light"', 'content="dark"', 1).replace('href="data:,"', 'href="mica.svg"', 1)
    theme = (SITE / "install.css").read_text(encoding="utf-8")
    installer = installer.replace("</head>", "<style>" + theme + "</style>\n</head>", 1)
    (out / "install.html").write_text(localize(installer, "install"), encoding="utf-8")
    demo = (source / "Prova-micaOS.html").read_text(encoding="utf-8")
    demo = demo.replace('href="./index.html', 'href="./install.html')
    (out / "Prova-micaOS.html").write_text(localize(demo, "demo"), encoding="utf-8")
    (out / "Mica-Web.html").write_text(manager(source, blob), encoding="utf-8")
    landing(out)
    if check_site(out, pinned=pinned, installer="install.html") != blob:
        raise ValueError("Site generation changed the signed update")
    print("Website ready", firmware_version(), "·", len(list(out.iterdir())), "public files")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("source", type=Path)
    cli.add_argument("out", type=Path)
    cli.add_argument("--pinned", action="store_true")
    args = cli.parse_args()
    stage(args.source, args.out, args.pinned)
