"""Package the built firmware as sparse, checksummed flash segments for Web Serial."""

import argparse
import re
import base64
import hashlib
import json
from pathlib import Path
import shutil
import struct


from halo_music import music_partition
import sign_ota
import flash
import os

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "firmware"
SITE = ROOT / "build" / "installer"


def require_release_image(image,version,der):
    """Do not sign a stale build under a new version or for another trust anchor."""
    if b"\0"+version.encode("ascii")+b"\0" not in image:
        raise ValueError("The firmware does not contain this version. Rebuild before signing.")
    if image.count(der)!=1 or sign_ota.update_url().encode("ascii")+b"\0" not in image:
        raise ValueError("Recompile with the expected OTA public key and MICA_UPDATE_URL.")


def require_portable_binary(data, name):
    """Keep local source and user paths out of shipped diagnostics."""
    for folder in (ROOT, Path.home()):
        if folder != folder.parent:
            native = str(folder).encode()
            if native + b"/" in data or native + b"\\" in data:
                raise ValueError(f"{name} contains a local build path. Rebuild with prefix maps.")
    if re.search(rb"(?:/Users/|/home/|[A-Za-z]:\\Users\\)[^/\\\x00\r\n]{1,80}[/\\]", data):
        raise ValueError(f"{name} contains a home directory. Rebuild with prefix maps.")


def partition_table(data):
    partitions = {}
    for pos in range(0, len(data), 32):
        entry = data[pos:pos + 32]
        if len(entry) < 32 or entry[:2] != b"\xaa\x50":
            break
        _, _, _, offset, size, label, _ = struct.unpack("<HBBII16sI", entry)
        partitions[label.rstrip(b"\0").decode("ascii")] = (offset, size)
    return partitions


def package(version, channel):
    args = (BUILD / "flash_args").read_text().splitlines()
    if not {"--flash-size", "32MB"}.issubset(args[0].split()):
        raise ValueError("Build the firmware for a 32 MB board")
    expected_flash_args = [
        ["0x0", "HaloWatch.ino.bootloader.bin"], ["0x8000", "HaloWatch.ino.partitions.bin"],
        ["0xe000", "boot_app0.bin"], ["0x10000", "HaloWatch.ino.bin"],
    ]
    if [line.split() for line in args[1:]] != expected_flash_args:
        raise ValueError("Unexpected firmware offsets or file names in flash_args")

    music_offset, music_size = music_partition(ROOT / "HaloWatch")
    partitions = partition_table((BUILD / "HaloWatch.ino.partitions.bin").read_bytes())
    if partitions.get("ffat") != (music_offset, music_size) or partitions.get("recordings") != (0x1010000, 0xFE0000):
        raise ValueError("The compiled table does not match the HaloWatch music and recording layout")
    if partitions.get("app0") != (0x10000, 0x480000) or partitions.get("nvs") != (0x9000, 0x5000):
        raise ValueError("The compiled table does not match the HaloWatch application and settings layout")

    files = [
        ("bootloader.bin", BUILD / "HaloWatch.ino.bootloader.bin", 0x0, 0x8000),
        ("partitions.bin", BUILD / "HaloWatch.ino.partitions.bin", 0x8000, 0x1000),
        ("boot_app0.bin", BUILD / "boot_app0.bin", 0xE000, 0x2000),
        ("firmware.bin", BUILD / "HaloWatch.ino.bin", *partitions["app0"]),
        ("music.bin", ROOT / "build" / "music" / "HaloWatch.bin", music_offset, music_size),
    ]
    parts = []
    for name, source, offset, capacity in files:
        data = source.read_bytes()
        require_portable_binary(data, name)
        if not 0 < len(data) <= capacity:
            raise ValueError(f"{source.name} does not fit its flash region")
        parts.append({"path": name, "offset": offset, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})

    if (partitions.get("app1") != (0x490000, 0x480000) or partitions.get("otadata") != (0xE000, 0x2000)
            or partitions.get("coredump") != (0x1FF0000, 0x10000)):
        raise ValueError("Invalid OTA layout")
    if version != firmware_version() or not re.fullmatch(r"[a-zA-Z0-9._-]{1,42}",version):
        raise ValueError("Package version must match firmware")
    if channel == "stable" and ("-" in version or not os.environ.get("MICA_OTA_KEY")):
        raise ValueError("Stable requires a final version and an explicit production OTA signing identity.")
    SITE.mkdir(parents=True, exist_ok=True)
    (SITE / "openclaw.html").unlink(missing_ok=True)
    for name, source, _, _ in files:
        shutil.copyfile(source, SITE / name)
    for name in ("index.html", "style.css"):
        shutil.copyfile(ROOT / "installer" / name, SITE / name)
    for name in ("mica", "voice", "recording", "today"):
        shutil.copyfile(ROOT / "docs" / "previews" / f"{name}.png", SITE / f"{name}.png")
    (SITE / "face.png").unlink(missing_ok=True)
    shutil.copyfile(ROOT / "LICENSE", SITE / "LICENSE")
    third = []
    for pkg in ("esptool-js", "hash-wasm", "pako", "atob-lite"):
        licenses = next((ROOT / "installer" / "node_modules" / pkg).glob("LICENSE*"))
        third.append(f"{pkg}\n\n" + licenses.read_text(encoding="utf-8"))
    (SITE / "THIRD-PARTY.txt").write_text("\n\n".join(third),encoding="utf-8")
    public=sign_ota.OUT/"ota-public.pem"
    shutil.copyfile(public,SITE/"ota-public.pem")
    manifest = {"name":"micaOS","model":"ESP32-S3-Touch-AMOLED-1.75C", "version": version,
                "channel": channel, "parts": parts,
                "update":{"revision":sign_ota.revision(version),"algorithm":"ECDSA-P256-SHA256",
                          "key":hashlib.sha256(sign_ota.key_der(sign_ota.private_path())).hexdigest()}}
    (SITE / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n",encoding="utf-8")
    # Same binary for the Web Serial installer, esptool and the staging slot.
    image = (SITE / "firmware.bin").read_bytes()
    if image[0] != 0xE9 or struct.unpack_from("<H",image,12)[0] != 9:
        raise ValueError("Not an ESP32-S3 application")
    flash.segments(SITE, True)
    require_release_image(image,version,sign_ota.key_der(sign_ota.private_path()))
    blob=sign_ota.package(image,version)
    sign_ota.verify(blob,public,sign_ota.revision(version))
    (ROOT / "build" / f"micaOS-{version}.mica").write_bytes(blob)
    (SITE / "latest.mica").write_bytes(blob)
    embed(manifest, blob)


def firmware_version():
    config = (ROOT / "HaloWatch" / "src" / "model.h").read_text()
    return re.search(r'char version\[\] = "([^"]+)"', config)[1]


def controller(document):
    """Reuse the actual Mica Web controller in the standalone file."""
    style = re.search(r"<style>.*?</style>", document, re.DOTALL)[0]
    body = document.split("<body>", 1)[1].rsplit("</body>", 1)[0]
    return ('<template id="micaManager">' + style +
            '<span id="embeddedControl" hidden></span>' + body + '</template>')


def embed(manifest, blob):
    """Emit a single network-independent installer that runs from file://."""
    def encode(name):
        return base64.b64encode((SITE / name).read_bytes()).decode("ascii")

    # The protected HTML is the root of trust. Never import a key, scripts,
    # flash addresses or a partition table from a downloaded update. A static
    # host needs just one replaceable file, latest.mica, for the application.
    key = sign_ota.key_der(sign_ota.private_path())
    seed = {"key": base64.b64encode(key).decode("ascii"),
            "envelope": base64.b64encode(blob[:sign_ota.HEADER]).decode("ascii"),
            "url": sign_ota.update_url()}
    images = {part["path"]: encode(part["path"]) for part in manifest["parts"]}
    data = dict(seed, manifest=manifest, files=images)
    web = dict(seed, site=manifest, boot={k:images[k] for k in ("bootloader.bin","partitions.bin","boot_app0.bin")})
    html = (SITE / "index.html").read_text(encoding="utf-8")
    marker = 'id="payload">{}</script>'
    if html.count(marker) != 1:
        raise ValueError("Missing or repeated installer payload.")
    hosted = html.replace(marker, 'id="payload">' + json.dumps(web, separators=(",",":")) + "</script>")
    (SITE/"index.html").write_text(hosted,encoding="utf-8")
    # A standalone download need not have the demo next to it.
    html = html.replace('<a href="Prova-micaOS.html">Prova la Mica ↗</a>', '')
    html = html.replace("connect-src 'self'", "connect-src 'none'")
    html = html.replace('<link rel="stylesheet" href="./style.css">',
                        "<style>" + (SITE / "style.css").read_text(encoding="utf-8") + "</style>")
    html = re.sub(r'src="\./(\w+\.png)"', lambda m: 'src="data:image/png;base64,' + encode(m[1]) + '"', html)
    html = html.replace('id="payload">{}</script>', 'id="payload">' + json.dumps(data, separators=(",",":")) + "</script>")
    js = (SITE / "app.js").read_text(encoding="utf-8")
    if "</script" in js.lower():
        raise ValueError("Unsafe JavaScript for inline use")
    # A hosted install needs no second copy in its landing page. The offline
    # HTML contains both views but runs exactly one of their scripts at a time.
    import browser
    managed = browser.render()
    (SITE / "Mica-Web.html").write_text(managed.replace("<head>", '<head><meta name="mica-site" content="1">', 1), encoding="utf-8")
    # Keep the offline demo's local links in the standalone package. The
    # hosted demo returns to the small, signed online installer or manager.
    demo = (ROOT / "build" / "Prova-micaOS.html").read_text(encoding="utf-8")
    demo = demo.replace("./Installa-micaOS.html#gestiona", "./Mica-Web.html")
    demo = demo.replace("./Installa-micaOS.html", "./index.html")
    (SITE / "Prova-micaOS.html").write_text(demo, encoding="utf-8")
    bootstrap = (ROOT / "installer/embedded.js").read_text(encoding="utf-8")
    assert bootstrap.count("/*FLASH*/") == 1
    html = html.replace('<script type="module" src="./app.js"></script>',
                        controller(managed) + "<script>" + bootstrap.replace("/*FLASH*/", js) + "</script>")
    if 'src="./' in html or 'href="./' in html or "id=\"payload\">{}" in html:
        raise ValueError("Installer is missing embedded assets")
    notices = "\n".join((SITE / name).read_text(encoding="utf-8") for name in ("LICENSE", "THIRD-PARTY.txt"))
    html = html.replace("</body>", "<!--\n" + notices.replace("--","–") + "\n-->\n</body>")
    target = ROOT / "build" / "Installa-micaOS.html"
    target.write_text(html,encoding="utf-8")
    print(f"{target.name} ({target.stat().st_size:,} bytes) · {manifest['version']}")
    print(f"OTA · {manifest['parts'][3]['sha256']}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", nargs="?", default=firmware_version())
    parser.add_argument("--version", action="version", version=firmware_version())
    parser.add_argument("--channel", choices=("candidate", "stable"), default="candidate")
    options = parser.parse_args()
    package(options.version, options.channel)
