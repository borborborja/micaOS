"""Offline distribution acceptance checks. Never modifies the candidate."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from unittest import TestCase

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from verify import member, verify


def check(folder, expected=None):
    key,files=verify(folder,expected)
    wanted={"Comenca-aqui.html","Installa-micaOS.html","Prova-micaOS.html",
            "Pont/Inicia-el-pont.command","Pont/mica-whisper","Pocket/Mica-Pocket-macOS.zip"}
    assert wanted<=files
    subprocess.run([sys.executable,"USB/flash.py","check"],cwd=folder,check=True)
    subprocess.run([sys.executable,"USB/verify.py","--key-sha256",key],cwd=folder,check=True)
    subprocess.run([sys.executable,"USB/sign_ota.py","--public","USB/images/ota-public.pem",
                    str(next(folder.glob("*.mica")).resolve())],cwd=folder,check=True)
    must_fail=TestCase().assertRaises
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
