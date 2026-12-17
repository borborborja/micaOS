#!/usr/bin/env python3
"""Build a public OTA trust anchor and sign device-specific update envelopes.

The private key is user-owned and never appears in generated code, archives,
logs or the device. Firmware-only builds may provide just MICA_OTA_PUBLIC_KEY.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import tempfile
from urllib.parse import urlsplit

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/"build"/"mica"
DEFAULT_KEY=ROOT/"private-mica"/"ota-signing.pem"
MAGIC=b"MICA-S3-175C"
DOMAIN=b"SIG2"
DEFAULT_UPDATE_URL="https://borborborja.github.io/HaloWatch/latest.mica"
HEADER=132
CURVE_PREFIX=bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703420004")


def openssl(*command,data=b""):
    result=subprocess.run([os.environ.get("OPENSSL","openssl"),*map(str,command)],input=data,
                          stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30)
    if result.returncode:
        raise ValueError("OpenSSL operation failed. Check P-256 key paths, permissions and format.")
    return result.stdout


def revision(version):
    match=re.fullmatch(r"(\d{1,2})\.(\d{1,2})\.(\d{1,2})(?:-rc([1-9]\d{0,2}))?",version)
    if not match or (match[4] and int(match[4])>=999):
        raise ValueError("Version must be major.minor.patch[-rcN], each part 0–99, N 1–998")
    major,minor,patch=map(int,match.groups()[:3])
    return ((major*100+minor)*100+patch)*1000+int(match[4] or 999)


def private_path(create=False):
    key=Path(os.environ.get("MICA_OTA_KEY",DEFAULT_KEY)).expanduser()
    if create and not key.exists() and "MICA_OTA_KEY" not in os.environ:
        key.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
        pem=openssl("ecparam","-name","prime256v1","-genkey","-noout")
        fd=os.open(key,os.O_WRONLY|os.O_EXCL|os.O_CREAT|getattr(os,"O_BINARY",0),0o600)
        with os.fdopen(fd,"wb") as file:
            file.write(pem)
            file.flush()
            os.fsync(file.fileno())
        print("Created private-mica/ota-signing.pem. Keep an encrypted backup outside this checkout.")
    if not key.is_file() or key.is_symlink() or (os.name!="nt" and stat.S_IMODE(key.stat().st_mode)&0o077):
        raise ValueError("A private OTA signing key readable only by the owner is required.")
    return key


def key_der(private):
    return openssl("ec","-in",private,"-pubout","-outform","DER")


def update_url():
    """Unauthenticated public file, never a URL supplied at run time."""
    raw=os.environ.get("MICA_UPDATE_URL",DEFAULT_UPDATE_URL)
    url=urlsplit(raw)
    if (len(raw)>220 or not re.fullmatch(r"https://[A-Za-z0-9.-]+(?::[0-9]{1,5})?/(?:[A-Za-z0-9._-]+/)*latest\.mica",raw)
            or not url.hostname or url.port==0 or ".." in url.path.split("/") or "." in url.path.split("/")
            or any(not part or part.startswith("-") or part.endswith("-") for part in url.hostname.split("."))):
        raise ValueError("MICA_UPDATE_URL must be a public HTTPS URL ending in /latest.mica, with no credentials, query or fragment.")
    return raw


def prepare(version):
    public=os.environ.get("MICA_OTA_PUBLIC_KEY")
    der=openssl("ec","-pubin","-in",public,"-pubout","-outform","DER") if public else key_der(private_path(True))
    if len(der)!=91 or not der.startswith(CURVE_PREFIX):
        raise ValueError("Use an uncompressed ECDSA prime256v1 (P-256) public key.")
    pem=openssl("ec","-pubin","-inform","DER","-pubout",data=der)
    inc=OUT/"include"
    inc.mkdir(parents=True,exist_ok=True)
    (OUT/"ota-public.pem").write_bytes(pem)
    body=("#pragma once\n#include <stdint.h>\nnamespace Mica::Trust {\n"
          f"inline constexpr uint32_t minimum={revision(version)};\n"
          f'inline constexpr char updateUrl[]="{update_url()}";\n'
          "inline constexpr uint8_t publicKey[]={"+",".join(map(str,der))+"};\n}\n")
    header=inc/"mica_trust.h"
    if not header.exists() or header.read_text()!=body:
        header.write_text(body)
    print("OTA public key SHA-256",hashlib.sha256(der).hexdigest())


def package(image,version,private=None):
    private=private or private_path()
    der=key_der(private)
    if len(der)!=91 or not der.startswith(CURVE_PREFIX) or image.count(der)!=1:
        raise ValueError("The firmware must contain exactly the expected OTA public key. Rebuild the firmware.")
    head=MAGIC+struct.pack("<I",len(image))+hashlib.sha256(image).digest()+DOMAIN+struct.pack("<I",revision(version))
    signature=openssl("dgst","-sha256","-sign",private,data=head)
    if not 8<=len(signature)<=72:
        raise ValueError("Invalid ECDSA signature length")
    return head+struct.pack("<I72s",len(signature),signature)+image


def verify(blob,public,minimum=0):
    if (len(blob)<=HEADER or len(blob)>HEADER+0x480000 or blob[:12]!=MAGIC or blob[48:52]!=DOMAIN or
            len(blob)-HEADER!=struct.unpack_from("<I",blob,12)[0] or
            blob[16:48]!=hashlib.sha256(blob[HEADER:]).digest()):
        raise ValueError("Incorrect file, size or digest")
    sequence,n=struct.unpack_from("<II",blob,52)
    if sequence<minimum or not 8<=n<=72 or any(blob[60+n:HEADER]):
        raise ValueError("Older version or noncanonical signature")
    with tempfile.TemporaryDirectory() as d:
        sig=Path(d)/"sig"
        sig.write_bytes(blob[60:60+n])
        openssl("dgst","-sha256","-verify",public,"-signature",sig,data=blob[:56])
    return sequence


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--public",type=Path,default=OUT/"ota-public.pem")
    parser.add_argument("--minimum",help="Minimum firmware version")
    parser.add_argument("file",type=Path)
    args=parser.parse_args()
    print("Verified ECDSA P-256 and SHA-256. Revision",verify(args.file.read_bytes(),args.public,
          revision(args.minimum) if args.minimum else 0))
