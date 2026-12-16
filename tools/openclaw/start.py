#!/usr/bin/env python3
"""Bootstrap Mica's local control panel without touching the system Python."""
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import sys
import venv


def main():
    if sys.version_info[:3]<(3,9,2):
        raise SystemExit("Cal Python 3.9.2 o més recent.")
    root=Path(__file__).resolve().parent
    dependencies=root/"requirements.lock"
    base=Path.home()/".micaos"
    base.mkdir(exist_ok=True,mode=0o700)
    env=base/("python-%s.%s"%sys.version_info[:2])
    executable=env/("Scripts/python.exe" if os.name=="nt" else "bin/python")
    stamp=env/"requirements.sha256"
    digest=sha256(dependencies.read_bytes()).hexdigest()
    if not executable.is_file():
        print("Preparant l’entorn privat de micaOS…",flush=True)
        venv.EnvBuilder(with_pip=True).create(env)
    if not stamp.exists() or stamp.read_text()!=digest:
        print("Baixant i verificant les dependències del pont…",flush=True)
        subprocess.run([str(executable),"-I","-m","pip","--disable-pip-version-check","--isolated","install",
                        "--require-hashes","--only-binary=:all:","-r",str(dependencies)],check=True)
        stamp.write_text(digest)
    os.execv(str(executable),[str(executable),"-B",str(root/"panel.py"),*sys.argv[1:]])


if __name__=="__main__":
    main()
