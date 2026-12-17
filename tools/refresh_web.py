#!/usr/bin/env python3
"""Refresh the static installer from an existing, signed micaOS release."""
import argparse
import hashlib
from pathlib import Path
from urllib.request import urlopen
import zipfile

from sign_ota import update_url
from update_site import PUBLIC, approved, check_site, published


def unpack(archive, target, update):
    with zipfile.ZipFile(archive) as source:
        if source.namelist() != sorted(PUBLIC) or sum(
            entry.file_size for entry in source.infolist()
        ) > 64 * 1024 * 1024:
            raise ValueError("Unexpected release website archive")
        target.mkdir(parents=True, exist_ok=True)
        for name in PUBLIC:
            (target / name).write_bytes(source.read(name))
    if check_site(target, pinned=True) != update.read_bytes():
        raise ValueError("The archived installer and separate OTA package differ")


def refresh(target, candidate):
    update = approved(target / "latest.mica", candidate=candidate)
    path = target / "index.html"
    source = path.read_text(encoding="utf-8")
    fingerprint = hashlib.sha256((target / "app.js").read_bytes()).hexdigest()[:16]
    old = 'src="./app.js"'
    if source.count(old) != 1:
        raise ValueError("The signed release archive has an unexpected HTML template")
    path.write_text(source.replace(old, f'src="./app.js?v={fingerprint}"'), encoding="utf-8")
    if check_site(target, pinned=True) != update:
        raise ValueError("The installer refresh changed the OTA package")
    print("Signed OTA unchanged. Web client", fingerprint)


def live(target, candidate):
    published(approved(target / "latest.mica", candidate=candidate))
    base = update_url().rsplit("/", 1)[0] + "/"
    application = (target / "app.js").read_bytes()
    fingerprint = hashlib.sha256(application).hexdigest()[:16]
    for suffix, expected in (("", (target / "index.html").read_bytes()),
                             (f"app.js?v={fingerprint}", application)):
        with urlopen(base + suffix, timeout=30) as response:
            if response.url != base + suffix or response.read(len(expected) + 1) != expected:
                raise ValueError(f"GitHub Pages is serving a different {suffix or 'index'}")
    print("Pages serves the refreshed web client and original signed firmware")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    parser.add_argument("--archive", type=Path)
    parser.add_argument("--firmware", type=Path)
    parser.add_argument("--live", action="store_true")
    parser.add_argument("--candidate", action="store_true")
    arguments = parser.parse_args()
    if arguments.archive and arguments.firmware:
        unpack(arguments.archive, arguments.site, arguments.firmware)
    elif arguments.live:
        live(arguments.site, arguments.candidate)
    else:
        refresh(arguments.site, arguments.candidate)


if __name__ == "__main__":
    main()
