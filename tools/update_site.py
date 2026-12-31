#!/usr/bin/env python3
"""Check a signed single-file release and export only the public website."""
import argparse
import base64
import hashlib
import http.client
import json
from pathlib import Path
import re
import shutil
import tempfile
import time
from urllib.parse import urlsplit
import zipfile

import flash
from package_installer import ROOT, SITE, firmware_version, require_release_image
import sign_ota

# Deliberately omit build logs, raw flash segments, local profiles, dotfiles,
# private keys and the temporary test directory. The boot data is in the HTML.
PUBLIC = ("index.html","style.css","app.js","Mica-Web.html","Prova-micaOS.html","latest.mica",
          "music.bin","mica.png","voice.png","recording.png","today.png",
          "ota-public.pem","LICENSE","THIRD-PARTY.txt")


def public_key():
    der=base64.b64decode((ROOT/"tools/ota-release.spki").read_text().strip(),validate=True)
    if len(der)!=91 or not der.startswith(sign_ota.CURVE_PREFIX):
        raise ValueError("Invalid production SPKI")
    return sign_ota.openssl("ec","-pubin","-inform","DER","-pubout",data=der)


def verify_file(path,public,version):
    if not path.is_file() or path.is_symlink() or path.stat().st_size>0x480000+sign_ota.HEADER:
        raise ValueError("Missing or oversized signed image")
    blob=path.read_bytes()
    expected=sign_ota.revision(version)
    if sign_ota.verify(blob,public,expected)!=expected:
        raise ValueError("Unexpected OTA revision")
    app=blob[sign_ota.HEADER:]
    flash.check_image(app)
    der=sign_ota.openssl("ec","-pubin","-in",public,"-outform","DER")
    require_release_image(app,version,der)
    return blob


def check_site(folder, *, pinned=False, installer="index.html"):
    key=folder/"ota-public.pem"
    if pinned and key.read_bytes()!=public_key():
        raise ValueError("Signer differs from the release identity in tools/ota-release.spki")
    version=firmware_version()
    blob=verify_file(folder/"latest.mica",key,version)
    html=(folder/installer).read_text(encoding="utf-8")
    bundle=json.loads(re.search(r'id="payload">(\{.+?\})</script>',html)[1])
    manifest=bundle["site"]
    der=sign_ota.openssl("ec","-pubin","-in",key,"-outform","DER")
    if (manifest["version"]!=version or manifest["update"]["revision"]!=sign_ota.revision(version)
        or manifest["update"]["key"]!=hashlib.sha256(der).hexdigest()
        or manifest["model"]!=flash.BOARD or bundle["url"]!=sign_ota.update_url()
        or manifest["channel"] not in ("candidate","stable")
        or manifest["channel"]=="stable" and "-" in version
        or base64.b64decode(bundle["key"],validate=True)!=der
        or base64.b64decode(bundle["envelope"],validate=True)!=blob[:sign_ota.HEADER]):
        raise ValueError("Website and update channel disagree")
    if set(bundle["boot"])!={"bootloader.bin","partitions.bin","boot_app0.bin"} or len(manifest["parts"])!=5:
        raise ValueError("Unexpected web boot package")
    for item,(name,start,limit) in zip(manifest["parts"],flash.SEGMENTS):
        part=(blob[sign_ota.HEADER:] if name=="firmware.bin" else (folder/name).read_bytes() if name=="music.bin"
              else base64.b64decode(bundle["boot"][name],validate=True))
        if (item["path"]!=name or item["offset"]!=start or not 0<len(part)<=limit or
            item["size"]!=len(part) or hashlib.sha256(part).hexdigest()!=item["sha256"]):
            raise ValueError("Invalid packaged part "+name)
        if name=="partitions.bin":flash.check_table(part)
        if name=="bootloader.bin":flash.check_image(part)
    for name in PUBLIC:
        file=folder/name
        if not file.is_file() or file.is_symlink() or not file.stat().st_size:
            raise ValueError("Invalid static asset "+name)
    return blob


def stage(target,pinned=False):
    blob=check_site(SITE,pinned=pinned)
    if blob!=(ROOT/f"build/micaOS-{firmware_version()}.mica").read_bytes():
        raise ValueError("Hosted .mica differs from local delivery")
    if target.exists() and (target.is_symlink() or not target.is_dir() or any(target.iterdir())):
        raise ValueError("Choose an empty directory for the static website")
    target.mkdir(parents=True,exist_ok=True)
    for name in PUBLIC:shutil.copyfile(SITE/name,target/name)
    check_site(target,pinned=pinned)
    print("Verified",firmware_version(),len(blob),"bytes · SHA-256",hashlib.sha256(blob).hexdigest())


def archive(folder,target,*,pinned=False):
    """Portable static web root, without a containing directory or local extras."""
    check_site(folder,pinned=pinned)
    if target.resolve().parent==folder.resolve():
        raise ValueError("Keep the download outside the static web root")
    with zipfile.ZipFile(target,"x",compression=zipfile.ZIP_DEFLATED) as out:
        for name in sorted(PUBLIC):
            entry=zipfile.ZipInfo(name)
            entry.external_attr=0o100644<<16
            entry.compress_type=zipfile.ZIP_DEFLATED
            out.writestr(entry,(folder/name).read_bytes())
    with zipfile.ZipFile(target) as check:
        if check.namelist()!=sorted(PUBLIC) or any(check.read(name)!=(folder/name).read_bytes() for name in PUBLIC):
            raise ValueError("Invalid public download")
    print("Website",target.name,hashlib.sha256(target.read_bytes()).hexdigest())


def approved(path, *, candidate=False):
    version=firmware_version()
    if candidate != ("-rc" in version):
        raise ValueError("The chosen release channel does not match the firmware version")
    with tempfile.TemporaryDirectory() as work:
        public=Path(work)/"public.pem"
        public.write_bytes(public_key())
        return verify_file(path,public,version)


def published(blob, connection=http.client.HTTPSConnection):
    """Match the two ESP-IDF requests, including on a cached or redirected host."""
    url=urlsplit(sign_ota.update_url())
    for probe in (True,False):
        client=connection(url.hostname,url.port or 443,timeout=25)
        try:
            headers={"Accept-Encoding":"identity","Cache-Control":"no-cache","Connection":"close"}
            if probe:headers["Range"]=f"bytes=0-{sign_ota.HEADER-1}"
            client.request("GET",url.path,headers=headers)
            response=client.getresponse()
            partial=probe and response.status==206
            expected=blob[:sign_ota.HEADER] if partial else blob
            content_range=f"bytes 0-{sign_ota.HEADER-1}/{len(blob)}" if partial else None
            if (not partial and response.status!=200 or response.getheader("Transfer-Encoding") is not None
                    or response.getheader("Content-Encoding","identity").lower()!="identity"
                    or response.getheader("Content-Range")!=content_range
                    or response.getheader("Content-Length")!=str(len(expected))):
                raise ValueError(f"Unexpected OTA response or headers (HTTP {response.status})")
            if response.read(len(expected))!=expected:
                raise ValueError("The live OTA URL does not serve the published artifact")
        finally:
            client.close()


def check_deployment(path,attempts=10,*,candidate=False):
    # Check the protected artifact first. Never send it to the server.
    blob=approved(path,candidate=candidate)
    for count in range(attempts):
        try:
            published(blob)
            print("HTTPS confirms the signed header and complete release",firmware_version())
            return
        except (ValueError,OSError,http.client.HTTPException):
            if count+1>=attempts:raise
            print("Waiting for the deployed file to propagate",flush=True)
            time.sleep(15)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    tasks=parser.add_subparsers(dest="action",required=True)
    p=tasks.add_parser("public",help="Export the pinned public PEM for a build without access to the private key")
    p.add_argument("path",type=Path)
    p=tasks.add_parser("stage",help="Copy and validate the static website")
    p.add_argument("path",type=Path)
    p.add_argument("--pinned",action="store_true")
    p.add_argument("--zip",type=Path,help="Also write a static web ZIP for another host")
    p=tasks.add_parser("stable",help="Check a downloaded release artifact before publishing")
    p.add_argument("path",type=Path)
    p=tasks.add_parser("live",help="Verify the HTTPS channel after the Pages deployment")
    p.add_argument("--channel",choices=("stable","candidate"),default="stable")
    p.add_argument("path",type=Path)
    args=parser.parse_args()
    if args.action=="public":
        args.path.parent.mkdir(parents=True,exist_ok=True)
        with args.path.open("xb") as file:file.write(public_key())
    elif args.action=="stage":
        stage(args.path,args.pinned)
        if args.zip:archive(args.path,args.zip,pinned=args.pinned)
    elif args.action=="live":check_deployment(args.path,candidate=args.channel=="candidate")
    elif args.action=="stable":
        approved(args.path)
        print(firmware_version())
