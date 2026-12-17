#!/usr/bin/env python3
"""Mirror verified Pages artifacts on GitHub Releases. Run by the publish job."""
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from urllib.parse import urljoin
import zipfile

from package_installer import firmware_version
import sign_ota
from update_site import PUBLIC, approved, check_site


def gh(*args):
    return subprocess.check_output(["gh",*args],text=True,timeout=180).strip()


def assets(path,expected):
    """Match both downloads to the verified OTA before publishing any file."""
    website=path.with_name("micaOS-web.zip")
    installer=path.with_name("Installa-micaOS.html")
    with zipfile.ZipFile(website) as packed,tempfile.TemporaryDirectory() as work:
        if packed.namelist()!=sorted(PUBLIC) or sum(i.file_size for i in packed.infolist())>64*1024*1024:
            raise ValueError("Unexpected static web archive")
        for name in PUBLIC:
            (Path(work)/name).write_bytes(packed.read(name))
        if check_site(Path(work),pinned=True)!=expected:
            raise ValueError("Archived website and signed application differ")
        online=json.loads(re.search(r'id="payload">(\{.+?\})</script>',packed.read("index.html").decode())[1])
        offline=json.loads(re.search(r'id="payload">(\{.+?\})</script>',installer.read_text(encoding="utf-8"))[1])
        if (offline["manifest"]!=online["site"] or any(offline[k]!=online[k] for k in ("key","url","envelope"))
                or base64.b64decode(offline["envelope"],validate=True)+base64.b64decode(
                    offline["files"]["firmware.bin"],validate=True)!=expected):
            raise ValueError("Standalone installer and published website differ")
        for part in offline["manifest"]["parts"]:
            data=base64.b64decode(offline["files"][part["path"]],validate=True)
            if hashlib.sha256(data).hexdigest()!=part["sha256"]:
                raise ValueError("Unexpected standalone installer segment")
    return {path:expected,website:website.read_bytes(),installer:installer.read_bytes()}


def release_notes(candidate,files,repo):
    site=urljoin(sign_ota.update_url(),"./")
    status=("**Candidata de prova pendent de validar a la placa física.**" if candidate
            else "**Versió estable.**")
    return "\n\n".join([
        status+" Per a la Waveshare ESP32-S3 Touch AMOLED 1.75C de 32 MiB.",
        f"[Instal·la per USB]({site}) · [Actualitza per Wi-Fi]({site}#actualitza) · "
        f"[Prova la Mica]({site}Prova-micaOS.html) · [Guia](https://github.com/{repo}/blob/main/docs/actualitzacions.md)",
        "Fes una còpia abans de començar. Obre el web amb Chrome o Edge per a ordinador. "
        "Per instal·lar sense internet, desa i obre `Installa-micaOS.html`. "
        "Per actualitzar des del panell Wi-Fi del rellotge, tria `latest.mica`. "
        "El ZIP conté el lloc web per a allotjament propi.",
        "### SHA-256\n\n"+"\n".join(f"- `{p.name}` · `{hashlib.sha256(data).hexdigest()}`" for p,data in files.items())
    ])


def publish(path,env,run=gh):
    stable=env.get("PUBLISH_STABLE","false")
    preview=env.get("PUBLISH_CANDIDATE","false")
    if (env.get("GITHUB_ACTIONS")!="true" or env.get("GITHUB_EVENT_NAME")!="workflow_dispatch"
            or env.get("GITHUB_REF")!="refs/heads/main" or (stable,preview) not in
            (("true","false"),("false","true"))):
        raise ValueError("Choose exactly one release channel in a manual deployment from main.")
    candidate=preview=="true"
    repo,commit=env["GITHUB_REPOSITORY"],env["GITHUB_SHA"]
    if (not re.fullmatch(r"[a-zA-Z0-9._-]+/[a-zA-Z0-9._-]+",repo) or not re.fullmatch("[0-9a-f]{40}",commit)
            or path.name!="latest.mica"):
        raise ValueError("Unexpected repository, commit or artifact")
    expected=approved(path,candidate=candidate)
    files=assets(path,expected)
    version=firmware_version()
    tag="micaOS-v"+version
    if run("api","repos/"+repo+"/commits/main","--jq",".sha")!=commit:
        raise ValueError("main has moved. Release the current revision.")
    # Serialised deployments, immutable tags. A retry of the deploy job
    # accepts only the same files at the same commit.
    previous=json.loads(run("release","list","--repo",repo,"--limit","1000",
                            "--json","tagName,isDraft,isPrerelease"))
    exists=False
    for item in previous:
        name=item["tagName"]
        if not name.startswith("micaOS-v"):continue
        if name==tag:
            if item["isDraft"] or item["isPrerelease"]!=candidate:
                raise ValueError("The tag is already reserved")
            exists=True
        if item["isDraft"]:continue
        if candidate and not item["isPrerelease"]:
            raise ValueError("Candidates cannot replace the public stable channel.")
        if name!=tag and sign_ota.revision(name[len("micaOS-v"):])>=sign_ota.revision(version):
            raise ValueError("The public channel already has this or a newer revision.")
    if not exists:
        flags=["--prerelease","--latest=false"] if candidate else ["--latest"]
        run("release","create",tag,*map(str,files),"--repo",repo,"--target",commit,*flags,
            "--title","micaOS "+version,"--notes",release_notes(candidate,files,repo))
    if run("api","repos/"+repo+"/commits/"+tag,"--jq",".sha")!=commit:
        raise ValueError("Release tag does not match the tested revision")
    with tempfile.TemporaryDirectory() as work:
        patterns=[arg for p in files for arg in ("--pattern",p.name)]
        run("release","download",tag,"--repo",repo,*patterns,"--dir",work)
        for p,data in files.items():
            if (Path(work)/p.name).read_bytes()!=data:
                raise ValueError("GitHub Release content differs from Pages for "+p.name)


if __name__=="__main__":
    publish(Path(sys.argv[1]),os.environ)
