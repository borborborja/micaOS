#!/usr/bin/env python3
"""Mirror a verified stable Pages artifact on GitHub Releases. Run by the publish job."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from package_installer import firmware_version
import sign_ota
from update_site import approved


def gh(*args):
    return subprocess.check_output(["gh",*args],text=True,timeout=140).strip()


def publish(path,env,run=gh):
    if (env.get("GITHUB_ACTIONS")!="true" or env.get("GITHUB_EVENT_NAME")!="workflow_dispatch"
            or env.get("GITHUB_REF")!="refs/heads/main" or env.get("PUBLISH_STABLE")!="true"):
        raise ValueError("A manual stable deployment from main is required.")
    repo,commit=env["GITHUB_REPOSITORY"],env["GITHUB_SHA"]
    if (not re.fullmatch(r"[a-zA-Z0-9._-]+/[a-zA-Z0-9._-]+",repo) or not re.fullmatch("[0-9a-f]{40}",commit)
            or path.name!="latest.mica"):
        raise ValueError("Unexpected repository, commit or artifact")
    expected=approved(path)
    version=firmware_version()
    tag="micaOS-v"+version
    if run("api","repos/"+repo+"/commits/main","--jq",".sha")!=commit:
        raise ValueError("main has moved. Release the current revision.")
    # Serialised deployments, immutable tags. A retry of the deploy job
    # accepts only the same file. Never replace a different release.
    previous=json.loads(run("release","list","--repo",repo,"--limit","1000",
                            "--json","tagName,isDraft,isPrerelease"))
    exists=False
    for item in previous:
        name=item["tagName"]
        if not name.startswith("micaOS-v"):continue
        if name==tag:
            if item["isDraft"] or item["isPrerelease"]:
                raise ValueError("The tag is already reserved")
            exists=True
        if not item["isDraft"] and not item["isPrerelease"] and sign_ota.revision(name[len("micaOS-v"):])>sign_ota.revision(version):
            raise ValueError("A newer stable build already exists.")
    if not exists:
        run("release","create",tag,str(path),"--repo",repo,"--target",commit,"--latest",
            "--title","micaOS "+version,"--notes",
            "Waveshare ESP32-S3 Touch AMOLED 1.75C · USB i OTA · SHA-256 del fitxer "+
            hashlib.sha256(expected).hexdigest())
    with tempfile.TemporaryDirectory() as work:
        run("release","download",tag,"--repo",repo,"--pattern","latest.mica","--dir",work)
        if (Path(work)/"latest.mica").read_bytes()!=expected:
            raise ValueError("GitHub Release content differs from Pages. Stopping before deployment.")


if __name__=="__main__":
    publish(Path(sys.argv[1]),os.environ)
