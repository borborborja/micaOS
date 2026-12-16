"""The Pocket link is off by default, TLS only, personal, bounded and revocable."""
import asyncio
import contextlib
import datetime as dt
import json
from pathlib import Path
import ssl
import tempfile
import time
import unittest
from unittest.mock import patch

import bridge
import pocket_link as link
from panel import Panel


class Pocket(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name)
        bridge.initialize(self.root,"127.0.0.1")
        self.prefs={"host":"127.0.0.1","port":"8765","engine":"agent","session":"agent:main:mica"}
        self.invite=self.issue()
        self.calls=[]
        self.first=asyncio.Event()
        self.aborted=asyncio.Event()
        async def answer(data):
            self.calls.append(data)
            if data["text"]=="wait":
                self.first.set()
                try:
                    await asyncio.sleep(10)
                finally:
                    self.aborted.set()
            return "Resposta de prova."
        async def dictate(pcm,lang):
            self.calls.append((len(pcm),lang))
            return "Quina hora és?"
        self.lock=asyncio.Lock()
        channel=link.Channel(self.root,bridge.write_secret,self.lock,answer,dictate,"agent","agent:main:mica")

        async def handler(reader,writer):
            try:
                self.assertEqual(await reader.readexactly(3),b"POS")
                await channel.handle(reader,writer)
            finally:
                writer.close()
                with contextlib.suppress(OSError):
                    await writer.wait_closed()
        tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(self.root/"server.pem",self.root/"server-key.pem")
        self.ca=ssl.create_default_context(cafile=str(self.root/"ca.pem"))
        self.server=await asyncio.start_server(handler,"127.0.0.1",0,ssl=tls)
        self.port=self.server.sockets[0].getsockname()[1]
        self.item={"id":"8"*32,"lang":"ca","history":[],"voice":True,"text":"Hola"}

    async def asyncTearDown(self):
        self.server.close()
        await self.server.wait_closed()

    def issue(self):
        return link.issue(self.root,self.prefs,bridge.write_secret)["invite"]

    async def post(self,path,token,body=None,extra=b"",content=b"application/json",early=False):
        reader,writer=await asyncio.open_connection("127.0.0.1",self.port,ssl=self.ca)
        if not isinstance(body,bytes):
            body=json.dumps(body or {}).encode()
        message=(b"POST "+path+b" HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer "+token.encode()+
                 b"\r\nContent-Type: "+content+b"\r\n"+extra+b"Content-Length: "+str(len(body)).encode()+b"\r\n\r\n"+body)
        try:
            for n in range(0,len(message),157):
                writer.write(message[n:n+157])
                await writer.drain()
            if early:
                await asyncio.wait_for(self.first.wait(),2)
                return
            raw=await asyncio.wait_for(reader.read(),3)
            head,body=raw.split(b"\r\n\r\n",1)
            self.assertIn(b"cache-control: no-store",head.lower())
            return int(head.split()[1]),json.loads(body)
        finally:
            writer.close()
            with contextlib.suppress(OSError):await writer.wait_closed()

    async def activate(self):
        status,body=await self.post(link.ACTIVATE,self.invite)
        self.assertEqual(status,200)
        return body["token"]

    def test_renewal(self):
        now=dt.datetime.now(dt.timezone.utc)
        anchor=bridge.watch_link(self.root,8765)
        leaf=bridge.x509.load_pem_x509_certificate((self.root/"server.pem").read_bytes())
        self.assertLessEqual(leaf.not_valid_after_utc-leaf.not_valid_before_utc,dt.timedelta(days=90))
        self.assertFalse(bridge.renew_if_due(self.root,now+dt.timedelta(days=20)))
        self.assertTrue(bridge.renew_if_due(self.root,now+dt.timedelta(days=62)))
        self.assertEqual(bridge.watch_link(self.root,8765),anchor)
        cert=bridge.x509.load_pem_x509_certificate((self.root/"server.pem").read_bytes())
        self.assertNotEqual(cert.serial_number,leaf.serial_number)
        ca=bridge.x509.load_pem_x509_certificate((self.root/"ca.pem").read_bytes())
        cert.verify_directly_issued_by(ca)
        self.assertEqual((self.root/"ca-key.pem").stat().st_mode & 0o077,0)

    def test_legacy_requires_opt_in(self):
        old=bridge.watch_link(self.root,8765)
        with self.assertRaises(ValueError):bridge.upgrade_authority(self.root)
        (self.root/"ca-key.pem").unlink()
        self.assertFalse(bridge.renew_if_due(self.root))
        self.assertEqual(old,bridge.watch_link(self.root,8765))
        bridge.upgrade_authority(self.root)
        new=bridge.watch_link(self.root,8765)
        self.assertEqual(old["token"],new["token"])
        self.assertNotEqual(old["ca"],new["ca"])
        self.assertEqual((self.root/"ca.pem").read_text(),old["ca"])
        self.assertEqual(link.status(self.root),"off")

    async def test_issue(self):
        p=Panel(self.root/"panel",self.root/"usb")
        self.addCleanup(p.stop)
        p.running=True
        p.generation="generation"
        p.saved=self.prefs
        p.pocket=self.root
        for fields,tag in [({},"generation"),({"confirm":True},"other")]:
            with self.assertRaises(ValueError):p.apply("/invite-pocket",fields,tag)
        self.invite=p.apply("/invite-pocket",{"confirm":True},"generation")["invite"]
        self.assertEqual(p.status()["pocket"],"invited")
        with patch.object(link.time,"time",return_value=time.time()+601):
            self.assertEqual(p.status()["pocket"],"off")
            with self.assertRaises(link.Refused):
                link.redeem(self.root,self.invite.encode(),bridge.write_secret)
        token=await self.activate()
        for value in (self.invite,token):
            self.assertNotIn(value,json.dumps(p.status()))
            for name in (link.INVITE,link.DEVICE):
                self.assertNotIn(value,(self.root/name).read_text())
        self.assertEqual(p.status()["pocket"],"active")
        self.assertEqual(await self.post(link.ACTIVATE,self.invite),(401,{}))
        self.assertEqual(await self.post(link.ASK,self.invite,self.item),(401,{}))
        watch=(self.root/"watch-token").read_text()
        self.assertEqual(await self.post(link.ASK,watch,self.item),(401,{}))
        self.assertEqual(await self.post(link.ASK,token,self.item),(200,{"answer":"Resposta de prova."}))
        self.assertEqual(await self.post(link.ASK,token,self.item),(409,{}))
        self.assertEqual(len(self.calls),1)
        self.issue()
        self.assertEqual(await self.post(link.ASK,token,self.item),(401,{}))
        p.apply("/revoke-pocket",{"confirm":True},"generation")
        self.assertEqual(p.status()["pocket"],"off")
        self.assertEqual((self.root/"watch-token").read_text(),watch)

    async def test_validation(self):
        token=await self.activate()
        self.assertEqual(await self.post(b"/rpc",token),(404,{}))
        self.assertEqual(await self.post(link.ASK,token,self.item,b"Origin: http://localhost\r\n"),(400,{}))
        self.assertEqual(await self.post(link.ASK,token,self.item,content=b"text/plain"),(415,{}))
        for fields in ({"text":"  "},{"history":["not a turn"]},{"lang":"zz"},{"id":"x"},{"voice":5},
                       {"text":"b"*68001},{"session":"agent:other:secret"},{"role":"system"}):
            self.assertEqual(await self.post(link.ASK,token,{**self.item,**fields}),(400,{}))
        for bad in (b'{',b'[1,2]',b"\xff",b"["*5000):
            self.assertEqual(await self.post(link.ASK,token,bad),(400,{}))
        self.assertEqual(self.calls,[])
        headers=b"X-Mica-Language: ca\r\n"
        ctype=b"application/octet-stream"
        self.assertEqual(await self.post(link.DICTATE,token,b"a"*4101,headers,ctype),(400,{}))
        self.assertEqual(await self.post(link.DICTATE,token,b"a"*32000,headers,ctype),(200,{"text":"Quina hora és?"}))
        self.assertEqual(self.calls,[(32000,"ca")])

    async def test_revoke_live(self):
        token=await self.activate()
        ask=asyncio.create_task(self.post(link.ASK,token,dict(self.item,text="wait")))
        await asyncio.wait_for(self.first.wait(),2)
        self.assertEqual(await self.post(link.ASK,token,dict(self.item,id="1"*32)),(409,{}))
        link.revoke(self.root)
        await asyncio.wait_for(self.aborted.wait(),2)
        self.assertEqual(await ask,(401,{}))
        self.assertFalse(self.lock.locked())

    async def test_disconnect(self):
        token=await self.activate()
        await self.post(link.ASK,token,dict(self.item,text="wait"),early=True)
        await asyncio.wait_for(self.aborted.wait(),2)
        self.assertEqual(len(self.calls),1)


if __name__=="__main__":
    unittest.main()
