"""Build the offline USB assets. The APK can bundle the matching offline update."""
import argparse
import base64
import hashlib
import os
from pathlib import Path
import shutil

import flash
import package_installer
import sign_ota

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = ROOT / "build" / "firmware"


def build(assets, with_firmware):
    notices = assets / "licenses"
    notices.mkdir()
    shutil.copyfile(ROOT / "LICENSE", notices / "micaOS.txt")
    shutil.copyfile(ROOT / "docs" / "credits.md", notices / "credits.md")
    for name in ("ical-js-MPL-2.0.txt", "Apache-2.0.txt", "Arduino-ESP32-LGPL-2.1.md",
                 "FontAwesome.txt", "GoogleSansFlex-OFL.txt", "opus.txt", "Java-WebSocket-MIT.txt", "SLF4J-MIT.txt",
                 "dr_mp3-MIT-0.txt", "libsodium-ISC.txt", "cJSON-MIT.txt"):
        shutil.copyfile(ROOT / "licenses" / name, notices / name)
    (notices / "ZXing.txt").write_text("ZXing Core 3.6.0 · Copyright ZXing authors · Apache License 2.0\n", encoding="utf-8")
    key = base64.b64decode((ROOT / "tools/ota-release.spki").read_text().strip(), validate=True)
    (assets / "mica-release.der").write_bytes(key)
    if not with_firmware:
        return
    version = package_installer.firmware_version()
    image = (FIRMWARE / "HaloWatch.ino.bin").read_bytes()
    flash.check_image(image)
    package_installer.require_release_image(image, version, key)
    package_installer.require_portable_binary(image, "firmware")
    if len(image) > 0x480000:
        raise ValueError("Firmware exceeds the OTA slot")
    if b"MicaFR02" not in image or image[32:36] != bytes.fromhex("3254cdab"):
        raise ValueError("Rebuild the watch firmware with support for USB formatting")
    boot = (FIRMWARE / "HaloWatch.ino.bootloader.bin").read_bytes()
    flash.check_image(boot)
    table = (FIRMWARE / "HaloWatch.ino.partitions.bin").read_bytes()
    flash.check_table(table)
    for data, name, digest in (
        (boot, "bootloader", "a672bb2ca37b0e5fe66fd6481e3e26a9bc14f462f773affbe74a9702ed9cbe57"),
        (table, "partitions", "cdbd686e8a8049f6bd9b0d59eb427f4c01cd1db466bfdb089dd136380a53ca0e"),
    ):
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected {name} for the Waveshare 1.75C")
        (assets / (name + ".bin")).write_bytes(data)
    (assets / "pocket.bin").write_bytes(image)
    if b"MPKT-S3-175C" in image or os.environ.get("MICA_POCKET_CHANNEL") == "1":
        raise ValueError("Pocket 1 requires the public .mica release, not a legacy .micabeta")
    import update_site
    release=ROOT / "build" / f"micaOS-{version}.mica"
    blob=update_site.approved(release)
    if blob[sign_ota.HEADER:] != image:
        raise ValueError("USB and OTA firmware must match the signed release byte for byte")
    (assets / "pocket.header").write_bytes(blob[:sign_ota.HEADER])
    (assets / "pocket.properties").write_text(
        f"version={version}\nrevision={sign_ota.revision(version)}\nsha256={hashlib.sha256(image).hexdigest()}\nformat=MicaFR02\n",
        encoding="ascii",
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("assets", type=Path)
    parser.add_argument("--with-firmware", action="store_true")
    args = parser.parse_args()
    build(args.assets, args.with_firmware)
