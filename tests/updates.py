#!/usr/bin/env python3
"""Public bundle invariants and GitHub release gates. Never contact an account."""
import base64
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile
from unittest.mock import Mock, patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import browser
import package_installer
import pocket_ota
import publish_update
import sign_ota
import update_site


class PocketWeb(unittest.TestCase):
    def test_build_ignores_stale_watch(self):
        with tempfile.TemporaryDirectory() as work, patch("builtins.print"):
            out=Path(work)
            stable=out/"Mica-Web.html"
            stable.write_bytes(b"stable")
            wasm=out/"simulator/web.wasm"
            wasm.parent.mkdir()
            wasm.write_bytes(b"old watch")
            proof=out/"pocket.header"
            proof.write_bytes(b"test header")
            firmware=out/"firmware/HaloWatch.ino.bin"
            firmware.parent.mkdir()
            firmware.write_bytes(b"test image")
            version=package_installer.firmware_version()
            revision=f"{version}.{pocket_ota.BETA}"
            web=out/f"Mica-Web-{revision}.html"
            ota=out/f"micaOS-{revision}.micabeta"

            def compile_web(command,*,cwd,check):
                verify.assert_called_once_with(firmware.read_bytes(),version,proof.read_bytes())
                self.assertEqual(command,[str(ROOT/"tools/simulator.sh"),"--web-wasm"])
                self.assertEqual(cwd,ROOT)
                self.assertTrue(check)
                wasm.write_bytes(b"new watch")

            with patch.object(browser,"BUILD",out), patch.object(pocket_ota,"PROOF",proof), \
                    patch.object(pocket_ota,"check") as verify:
                with patch.object(browser.subprocess,"run",side_effect=OSError("build failed")):
                    with self.assertRaises(OSError):
                        browser.pocket_bundle()
                self.assertFalse(web.exists() or ota.exists())
                verify.reset_mock()
                with patch.object(browser.subprocess,"run",side_effect=compile_web):
                    browser.pocket_bundle()
            page=web.read_bytes()
            self.assertIn(b">"+base64.b64encode(b"new watch")+b"<",page)
            self.assertNotIn(b">"+base64.b64encode(b"old watch")+b"<",page)
            self.assertEqual(ota.read_bytes(),proof.read_bytes()+firmware.read_bytes())
            self.assertEqual(stable.read_bytes(),b"stable")


class Site(unittest.TestCase):
    def test_single_file(self):
        with tempfile.TemporaryDirectory() as work:
            folder=Path(work)/"static"
            update_site.stage(folder)
            self.assertEqual(set(f.name for f in folder.iterdir()),set(update_site.PUBLIC))
            self.assertFalse((folder/"firmware.bin").exists())
            demo=(folder/"Prova-micaOS.html").read_text(encoding="utf-8")
            self.assertIn('href="./Mica-Web.html"',demo)
            self.assertIn('href="./index.html#actualitza"',demo)
            self.assertNotIn('href="./Installa-micaOS.html',demo)
            name=f"micaOS-{package_installer.firmware_version()}.mica"
            blob=(folder/"latest.mica").read_bytes()
            self.assertEqual(blob,(ROOT/"build"/name).read_bytes())
            self.assertEqual(blob[132:],(ROOT/"build/firmware/HaloWatch.ino.bin").read_bytes())
            self.assertEqual(blob[16:48],hashlib.sha256(blob[132:]).digest())
            with self.assertRaises(ValueError):update_site.stage(folder)
            with self.assertRaises(ValueError),patch.dict(os.environ,{"MICA_UPDATE_URL":"https://example.invalid/x/latest.mica"}):
                update_site.check_site(folder)
            (folder/"latest.mica").write_bytes(blob[:-1]+bytes([blob[-1]^1]))
            with self.assertRaises(ValueError):update_site.check_site(folder)
            (folder/"latest.mica").write_bytes(blob)
            html=folder/"index.html"
            html.write_text(html.read_text().replace('"key":"','"key":"XX',1))
            with self.assertRaises(ValueError):update_site.check_site(folder)

    def test_wrong_version_or_signer_before_signing(self):
        image=(ROOT/"build/installer/firmware.bin").read_bytes()
        public=ROOT/"build/installer/ota-public.pem"
        der=sign_ota.openssl("ec","-pubin","-in",public,"-outform","DER")
        version=package_installer.firmware_version()
        package_installer.require_release_image(image,version,der)
        with self.assertRaises(ValueError):package_installer.require_release_image(image,"9.9.9-rc778" if version!="9.9.9-rc778" else "9.9.9",der)
        with self.assertRaises(ValueError):package_installer.require_release_image(image,version,der[::-1])

    def test_static_zip_whitelist(self):
        with tempfile.TemporaryDirectory() as work,patch("builtins.print"):
            folder=Path(work)/"site"
            update_site.stage(folder)
            (folder/"extra.txt").write_text("private fixture")
            first=Path(work)/"site.zip"
            second=Path(work)/"copy.zip"
            update_site.archive(folder,first)
            update_site.archive(folder,second)
            self.assertEqual(first.read_bytes(),second.read_bytes())
            with zipfile.ZipFile(first) as packed:
                self.assertEqual(packed.namelist(),sorted(update_site.PUBLIC))
                self.assertEqual(packed.read("latest.mica"),(folder/"latest.mica").read_bytes())
            with self.assertRaises(FileExistsError):update_site.archive(folder,first)
            with self.assertRaises(ValueError):update_site.archive(folder,folder/"site.zip")

    def test_release_downloads(self):
        with tempfile.TemporaryDirectory() as work,patch("builtins.print"):
            folder=Path(work)/"site"
            update_site.stage(folder)
            zipfile_path=folder/"micaOS-web.zip"
            update_site.archive(folder,Path(work)/zipfile_path.name)
            (Path(work)/zipfile_path.name).rename(zipfile_path)
            html=folder/"Installa-micaOS.html"
            html.write_bytes((ROOT/"build"/html.name).read_bytes())
            path=folder/"latest.mica"
            with patch.object(update_site,"public_key",return_value=(folder/"ota-public.pem").read_bytes()):
                actual=publish_update.assets(path,path.read_bytes())
                self.assertEqual(set(actual),{path,zipfile_path,html})
                with self.assertRaises(ValueError):publish_update.assets(path,b"stale")
                html.write_text(html.read_text().replace('"key":"','"key":"XX',1))
                with self.assertRaises(ValueError):publish_update.assets(path,path.read_bytes())

    def test_urls(self):
        for url in ("http://example.org/latest.mica","https://user:pass@server/latest.mica",
                    "https://host:99999/latest.mica","https://host:0/latest.mica","https://h/x/../latest.mica",
                    "https://host/latest.mica#fragment","https://host/latest.mica?token=key",
                    "https://host/\"\n/latest.mica","https://host/other.bin"):
            with self.subTest(url=url),patch.dict(os.environ,{"MICA_UPDATE_URL":url}),self.assertRaises(ValueError):
                sign_ota.update_url()
        for url in ("https://org.github.io/micaOS/latest.mica","https://ota.example.org:8443/latest.mica"):
            with patch.dict(os.environ,{"MICA_UPDATE_URL":url}):
                self.assertEqual(sign_ota.update_url(),url)

    def test_stable_gate(self):
        path=ROOT/"build/installer/latest.mica"
        with patch.object(update_site,"firmware_version",lambda:"1.0.0-rc3"):
            with self.assertRaises(ValueError):update_site.approved(path)
        with patch.object(update_site,"firmware_version",lambda:"1.0.0"):
            with self.assertRaises(ValueError):update_site.approved(path,candidate=True)
        version=package_installer.firmware_version()
        with patch.object(update_site,"public_key",return_value=(path.parent/"ota-public.pem").read_bytes()):
            self.assertEqual(update_site.approved(path,candidate="-rc" in version),path.read_bytes())
        # Another signer's key must never be treated as the release key.
        with patch.object(update_site,"public_key",lambda:b"not the release key"):
            with self.assertRaises(ValueError):update_site.check_site(path.parent,pinned=True)


class Live(unittest.TestCase):
    def setUp(self):
        self.payload=b"envelope".ljust(132,b"_")+b"contents"
        self.events=[]
        self.host="https://updates.example.org:8443/mica/latest.mica"
    def probe(self,partial=True,**changes):
        def receive(host,port,timeout):
            self.assertEqual((host,port),("updates.example.org",8443))
            self.assertGreater(timeout,0)
            client=Mock()
            def request(method,path,headers):
                self.events.append(headers.get("Range"))
                self.assertEqual((method,path),("GET","/mica/latest.mica"))
                self.assertEqual(headers["Accept-Encoding"],"identity")
                self.assertTrue(set(headers)<={"Range","Accept-Encoding","Cache-Control","Connection"})
                short=partial and "Range" in headers
                body=self.payload[:132] if short else self.payload
                head={"Content-Length":str(len(body))}
                if short:head["Content-Range"]=f"bytes 0-131/{len(self.payload)}"
                out=client.getresponse.return_value
                out.status=206 if short else 200
                if len(self.events)==changes.get("step",1):
                    head.update(changes.get("headers",{}))
                    out.status=changes.get("status",out.status)
                    body=changes.get("body",body)
                out.getheader.side_effect=head.get
                out.read.return_value=body
            client.request.side_effect=request
            return client
        with patch.dict(os.environ,{"MICA_UPDATE_URL":self.host}):
            update_site.published(self.payload,receive)

    def test_watch_readback(self):
        for partial in (True,False):
            self.events.clear()
            self.probe(partial)
            self.assertEqual(self.events,["bytes=0-131",None])

    def test_unsafe_delivery(self):
        for change in (dict(status=302),dict(status=404),dict(headers={"Content-Range":"bytes 1-131/140"}),
                       dict(headers={"Content-Encoding":"gzip"}),dict(step=2,headers={"Transfer-Encoding":"chunked"}),
                       dict(step=2,headers={"Content-Length":"0"}),dict(step=2,status=206),
                       dict(body=b"?"*132),dict(step=2,body=self.payload[:-1]+b"?")):
            self.events.clear()
            with self.subTest(case=change),self.assertRaises(ValueError):self.probe(**change)

    def test_stop_before_contact_and_retry_cached_page(self):
        with patch.object(update_site,"published") as fetch,patch.object(update_site,"firmware_version",lambda:"1.0.0-rc3"):
            with self.assertRaises(ValueError):update_site.check_deployment(Path("unused"))
            fetch.assert_not_called()
        with patch.object(update_site,"approved",return_value=self.payload),patch.object(update_site,"published",side_effect=[ValueError(),None]) as fetch,patch.object(update_site.time,"sleep") as pause:
            with patch("builtins.print"):update_site.check_deployment(Path("test"),attempts=2)
            self.assertEqual(fetch.call_count,2)
            pause.assert_called_once()


class GitHub(unittest.TestCase):
    def setUp(self):
        self.sha="a"*40
        self.env={"GITHUB_ACTIONS":"true","GITHUB_EVENT_NAME":"workflow_dispatch","PUBLISH_STABLE":"true",
                  "GITHUB_REF":"refs/heads/main","GITHUB_SHA":self.sha,"GITHUB_REPOSITORY":"unit/watch"}
        self.tags=[]
        self.version="1.2.3"
        self.remote=b"unit-test"
        self.calls=[]
    def run_gh(self,*args):
        self.calls.append(args[:2])
        if args[0]=="api":return self.sha
        if args[:2]==("release","list"):return json.dumps(self.tags)
        if args[:2]==("release","create"):
            self.assertEqual(args[2],"micaOS-v"+self.version)
            self.assertEqual(args[args.index("--target")+1],self.sha)
            if "-rc" in self.version:
                self.assertIn("--prerelease",args)
                self.assertIn("--latest=false",args)
                self.assertNotIn("--latest",args)
            else:
                self.assertIn("--latest",args)
                self.assertNotIn("--prerelease",args)
        elif args[:2]==("release","download"):
            (Path(args[args.index("--dir")+1])/"latest.mica").write_bytes(self.remote)
        else:self.fail("Unexpected CLI operation")

    def simulate(self,**change):
        with patch.object(publish_update,"firmware_version",lambda:self.version), \
             patch.object(publish_update,"approved",lambda path,*,candidate:b"unit-test"), \
             patch.object(publish_update,"assets",lambda path,data:{path:data}):
            publish_update.publish(Path("latest.mica"),dict(self.env,**change),self.run_gh)
    def test_protected(self):
        for change in ({"GITHUB_REF":"refs/heads/staging"},{"GITHUB_EVENT_NAME":"push"},
                       {"GITHUB_ACTIONS":"false"},{"PUBLISH_STABLE":"false"},{"PUBLISH_CANDIDATE":"true"}):
            with self.assertRaises(ValueError):self.simulate(**change)
        self.assertEqual(self.calls,[])
        with self.assertRaises(ValueError):self.simulate(GITHUB_SHA="b"*40)
        self.assertNotIn(("release","create"),self.calls)
    def test_publish_once(self):
        self.simulate()
        self.assertIn(("release","create"),self.calls)
        self.tags=[dict(tagName="micaOS-v1.2.3",isDraft=False,isPrerelease=False)]
        self.simulate()
        self.remote=b"wrong artifact"
        with self.assertRaises(ValueError):self.simulate()
        self.assertEqual(self.calls.count(("release","create")),1)
    def test_public_candidate_before_first_stable(self):
        self.version="1.2.3-rc5"
        request=dict(PUBLISH_STABLE="false",PUBLISH_CANDIDATE="true")
        self.tags=[dict(tagName="micaOS-v1.2.3-rc4",isDraft=False,isPrerelease=True)]
        self.simulate(**request)
        self.tags.append(dict(tagName="micaOS-v1.2.3-rc5",isDraft=False,isPrerelease=True))
        self.simulate(**request)
        self.assertEqual(self.calls.count(("release","create")),1)
        for previous,rc in (("1.2.2",False),("1.2.3-rc6",True),("1.2.3-rc5",False)):
            self.tags=[dict(tagName="micaOS-v"+previous,isDraft=False,isPrerelease=rc)]
            with self.assertRaises(ValueError):self.simulate(**request)
        self.assertEqual(self.calls.count(("release","create")),1)

    def test_prevent_reversal(self):
        self.tags=[dict(tagName="micaOS-v1.2.4",isDraft=False,isPrerelease=False)]
        with self.assertRaises(ValueError):self.simulate()
        self.assertNotIn(("release","create"),self.calls)


if __name__=="__main__":unittest.main()
