"""Opt-in signature for the beta firmware carried in Mica Pocket.

The release key and .mica format are unchanged. Only explicitly opted-in
test watches accept this separate board/domain via Pocket or Mica Web.
"""
import base64
import hashlib
import os
from pathlib import Path
import stat
import struct
import sys
import tempfile

import sign_ota as ota

PUBLIC = Path(__file__).with_name("ota-pocket.spki")
PRIVATE = ota.ROOT / "private-mica" / "pocket-ota.pem"
PROOF = ota.OUT / "pocket.header"
MAGIC = b"MPKT-S3-175C"
BETA = 18


def public_key():
    key = base64.b64decode(PUBLIC.read_text().strip(), validate=True)
    if len(key) != 91 or not key.startswith(ota.CURVE_PREFIX):
        raise ValueError("Invalid Pocket P-256 public key")
    if key == base64.b64decode(PUBLIC.with_name("ota-release.spki").read_text().strip()):
        raise ValueError("The beta channel must be independent of release signing")
    return key


def initialize():
    if PUBLIC.exists() or PRIVATE.exists():
        raise ValueError("Refusing to overwrite an existing channel")
    PRIVATE.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    pem = ota.openssl("ecparam", "-name", "prime256v1", "-genkey", "-noout")
    with os.fdopen(os.open(PRIVATE, os.O_WRONLY | os.O_EXCL | os.O_CREAT, 0o600), "wb") as file:
        file.write(pem)
    with PUBLIC.open("x", encoding="ascii") as f:
        print(base64.b64encode(ota.key_der(PRIVATE)).decode("ascii"), file=f)


def configure():
    public = public_key()
    dest = ota.OUT / "include" / "pocket_beta.h"
    data = ("#pragma once\n#include <stdint.h>\nnamespace Mica::PocketBeta {\n"
            f"inline constexpr uint32_t version={BETA};\n"
            "inline constexpr uint8_t publicKey[]={" + ",".join(map(str, public)) + "};\n}\n")
    if not dest.exists() or dest.read_text() != data:
        dest.write_text(data)


def prefix(image, version):
    # The signed domain binds the OTA board, payload, beta serial and
    # official base revision. It cannot be used as a release .mica.
    if image.count(public_key()) != 1 or MAGIC not in image or "-rc" not in version:
        raise ValueError("Expected the matching opt-in RC firmware")
    return (MAGIC + struct.pack("<I", len(image)) + hashlib.sha256(image).digest() +
            struct.pack("<II", BETA, ota.revision(version)))


def check(image, version, header):
    if len(header) != ota.HEADER or header[:56] != prefix(image, version):
        raise ValueError("Stale Pocket proof. Sign the current candidate before packaging.")
    n, = struct.unpack_from("<I", header, 56)
    if not 8 <= n <= 72 or any(header[60 + n:]):
        raise ValueError("Invalid Pocket signature size")
    with tempfile.TemporaryDirectory() as work:
        key, sig = (Path(work) / name for name in ("public.pem", "signature.der"))
        key.write_bytes(ota.openssl("ec", "-pubin", "-inform", "DER", "-pubout", data=public_key()))
        sig.write_bytes(header[60:60+n])
        ota.openssl("dgst", "-sha256", "-verify", key, "-signature", sig, data=header[:56])


def sign():
    # Deliberately separate command. Building an APK, simulator or QEMU
    # fixture must never read the beta signing key.
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    import flash
    import package_installer
    if not PRIVATE.is_file() or PRIVATE.is_symlink() or stat.S_IMODE(PRIVATE.stat().st_mode) & 0o077:
        raise ValueError("An owner-only private Pocket signing key is required")
    if ota.key_der(PRIVATE) != public_key():
        raise ValueError("Wrong beta signing identity")
    version = package_installer.firmware_version()
    image = (ota.ROOT / "build/firmware/HaloWatch.ino.bin").read_bytes()
    flash.check_image(image)
    release = base64.b64decode(PUBLIC.with_name("ota-release.spki").read_text().strip())
    package_installer.require_release_image(image, version, release)
    package_installer.require_portable_binary(image, "firmware")
    if len(image) > 0x480000 or b"MicaFR02" not in image:
        raise ValueError("Unexpected watch image")
    head = prefix(image, version)
    key = serialization.load_pem_private_key(PRIVATE.read_bytes(), password=None)
    signature = key.sign(head, ec.ECDSA(hashes.SHA256(), deterministic_signing=True))
    header = head + struct.pack("<I72s", len(signature), signature)
    check(image, version, header)
    PROOF.write_bytes(header)
    print("Pocket beta", BETA, "verified", hashlib.sha256(image).hexdigest())


if __name__ == "__main__":
    commands = {"init": initialize, "configure": configure, "sign": sign}
    if len(sys.argv) != 2 or sys.argv[1] not in commands:
        raise SystemExit("Usage: pocket_ota.py init | configure | sign")
    commands[sys.argv[1]]()
