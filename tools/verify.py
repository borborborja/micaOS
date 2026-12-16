#!/usr/bin/env python3
"""Verify a micaOS distribution using only Python and the OpenSSL command-line tool."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys


def digest(path: Path) -> str:
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 512), b""):
            sha.update(chunk)
    return sha.hexdigest()


def member(base: Path, name: str) -> Path:
    fields = PurePosixPath(name)
    if (not name or name != str(fields) or fields.is_absolute() or ".." in fields.parts
            or "\\" in name or ":" in name or any(ord(c) < 32 for c in name)):
        raise ValueError(f"Nom de fitxer invàlid · {name!r}")
    path = base
    for part in fields.parts:
        path = path / part
        if path.is_symlink():
            raise ValueError(f"Enllaç inesperat · {name}")
    if not path.is_file() or path.resolve().relative_to(base).as_posix() != name:
        raise ValueError(f"Fitxer absent o ruta invàlida · {name}")
    return path


def verify(base: Path, expected: str | None = None) -> tuple[str, set[str]]:
    base = base.resolve(strict=True)
    public = member(base, "USB/images/ota-public.pem")
    checks = member(base, "SHA256SUMS")
    signature = member(base, "SHA256SUMS.sig")
    der = subprocess.run(["openssl", "pkey", "-pubin", "-in", str(public), "-pubout", "-outform", "DER"],
                         stdin=subprocess.DEVNULL, capture_output=True, timeout=15, check=True).stdout
    fingerprint = hashlib.sha256(der).hexdigest()
    if expected and fingerprint != expected.lower():
        raise ValueError("L’empremta de la clau no coincideix amb l’esperada.")
    if checks.stat().st_size > 512 * 1024:
        raise ValueError("Manifest massa gran.")
    manifest = checks.read_bytes()
    check = subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(public), "-signature", str(signature)],
                           input=manifest, capture_output=True, timeout=15)
    if check.returncode:
        raise ValueError("La signatura del manifest no és vàlida.")
    seen = set()
    for line in manifest.decode("utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
        if not match or match[2] in seen:
            raise ValueError("El manifest conté una entrada mal formada o duplicada.")
        seen.add(match[2])
        if digest(member(base, match[2])) != match[1]:
            raise ValueError(f"No coincideix l’empremta · {match[2]}")
    if not {"Comenca-aqui.html", "USB/verify.py", "Installa-micaOS.html",
            "Prova-micaOS.html", "USB/images/manifest.json", "USB/images/firmware.bin",
            "USB/images/ota-public.pem", "Pont/panel.py"}.issubset(seen):
        raise ValueError("Falten components essencials al manifest.")
    return fingerprint, seen


def main():
    parser = argparse.ArgumentParser(description="Comprova la signatura i els fitxers del paquet micaOS.")
    parser.add_argument("--key-sha256", metavar="EMPREMTA", help="SHA-256 de la clau pública DER d’un canal independent")
    parser.add_argument("--folder", type=Path, default=Path(__file__).resolve().parents[1])
    options = parser.parse_args()
    try:
        fingerprint, checked = verify(options.folder, options.key_sha256)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"No s’ha pogut validar el paquet · {error}", file=sys.stderr)
        return 1
    print(f"Signatura correcta. {len(checked)} fitxers del manifest verificats.")
    print("Clau pública OTA · SHA-256", fingerprint)
    if not options.key_sha256:
        print("Compara l’empremta de la clau amb la que hagis rebut per un canal de confiança.")
    print("Els fitxers afegits després de la distribució no formen part d’aquesta comprovació.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
