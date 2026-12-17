"""No account, network, OS microphone or user config is involved in these checks."""
import base64
import contextlib
import io
from types import SimpleNamespace
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch

from web_app import Browser, Call, Camera, Conflict, Vault, installed_gateway
from web_home import Controls, Home, HomeError, ensure_status


def envelope(c):
    return "MWEB1."+"K"*22+"."+"J"*16+"."+c*64


def credentials(**updates):
    return {"url":"https://ha.example.test","token":"this.is-only-a-test.token-not-for-use",**updates}


class Workspace(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root=Path(folder.name)

    def test_compare_and_swap(self):
        a,b=Vault(self.root),Vault(self.root)
        self.assertEqual(a.handle({"op":"status"}),{"revision":""})
        save={"op":"save","revision":""}
        for invalid in ("plain text","{}",envelope("!"),envelope("A")+"\n"):
            with self.assertRaises(ValueError):a.handle(dict(save,content=invalid))
        self.assertFalse(a.path.exists())
        ready=threading.Barrier(2)
        def write(vault,c):
            ready.wait(timeout=5)
            try:return vault.handle(dict(save,content=envelope(c)))["revision"]
            except Conflict:return ""
        with ThreadPoolExecutor(max_workers=2) as pool:
            writes=list(pool.map(write,[a,b],"AB"))
        self.assertEqual(writes.count(""),1)
        self.assertEqual(a.path.stat().st_mode&0o077,0)
        live=a.handle({"op":"read"})
        self.assertEqual(live["revision"],max(writes))
        self.assertIn(live["content"],[envelope("A"),envelope("B")])
        with self.assertRaises(Conflict):b.handle(dict(save,content=envelope("C")))
        erase={"op":"delete","revision":live["revision"]}
        with self.assertRaises(ValueError):a.handle(erase)
        self.assertEqual(b.handle(dict(erase,confirm=True))["revision"],"")
        with self.assertRaises(Conflict):a.handle(dict(erase,confirm=True))
        self.assertFalse(a.path.exists())

    def test_malformed_and_linked_file_is_preserved(self):
        v=Vault(self.root)
        v.path.write_text("invalid")
        with self.assertRaises(ValueError):v.handle({"op":"save","revision":"","content":envelope("x")})
        self.assertEqual(v.path.read_text(),"invalid")
        other=self.root/"other"
        v.path.rename(other)
        v.path.symlink_to(other)
        with self.assertRaises(ValueError):v.handle({"op":"read"})
        self.assertEqual(other.read_text(),"invalid")

    def test_recover_preserves_damaged_file_without_serving_it(self):
        v=Vault(self.root)
        for data in (b"",b"MWEB1.partial",bytes((239,255))):
            v.path.write_bytes(data)
            status=v.handle({"op":"status"})
            self.assertTrue(status["damaged"] and status["revision"])
            self.assertNotIn("content",status)
            request=dict(revision=status["revision"],content=envelope("x"))
            for op in ("read","save","restore","delete"):
                with self.assertRaises(ValueError):v.handle(dict(request,op=op))
            request.update(op="restore",confirm=True)
            with self.assertRaises(Conflict):v.handle(dict(request,revision=""))
            self.assertEqual(v.path.read_bytes(),data)
            saved=v.handle(request)
            backup=self.root/("rellotge-malmes-"+status["revision"]+".bak")
            self.assertEqual(backup.read_bytes(),data)
            self.assertEqual(backup.stat().st_mode&0o077,0)
            self.assertEqual(v.handle({"op":"read"})["revision"],saved["revision"])
            with self.assertRaises(Conflict):v.handle(request)

    def test_gateway_key_never_in_client_result(self):
        cfg=self.root/"openclaw.json"
        token="only-for-the-test"
        cfg.write_text(json.dumps({"gateway":{"port":19333,"auth":{"token":token}}}))
        self.assertEqual(installed_gateway(cfg),("ws://127.0.0.1:19333",token))
        ui=Browser(self.root)
        for endpoint in ("ws://remote.invalid","wss://id@remote.invalid","wss://remote.invalid/token",
                         "wss://remote.invalid/?secret=demo","wss://remote.invalid#abc"):
            cfg.write_text(json.dumps({"gateway":{"mode":"remote","remote":{"url":endpoint,"token":token}}}))
            self.assertIsNone(installed_gateway(cfg))
        with patch("web_app.installed_gateway",return_value=("wss://remote.invalid",token)):
            self.assertEqual(ui.handle(None,None,"/web/detect",{},""),{"url":"wss://remote.invalid"})

    def test_duplicate_channels_stop_race_and_replay(self):
        ui=Browser(self.root)
        def end(key):ui.handle(None,None,"/web/end",{"id":key*32},"")
        end("f")
        with self.assertRaises(ValueError):
            with ui.use("f"*32,Camera()):pass
        with ui.use("a"*32,Camera()) as cam:
            with self.assertRaises(ValueError):
                with ui.use("b"*32,Camera()):pass
            end("a")
            self.assertTrue(cam.is_set())
            with ui.use("b"*32,Camera()) as new:
                self.assertFalse(new.is_set())
                ui.stop()
                self.assertTrue(new.is_set())
        with self.assertRaises(ValueError):
            with ui.use("a"*32,Camera()):pass

    def test_local_draft_private_cancel_and_late_upload(self):
        ui=Browser(self.root)
        app=SimpleNamespace(lock=threading.Lock(),model="available",whisper=self.root/"mock")
        ident="1"*32
        with patch("transcription.Import.receive") as receive:
            self.assertEqual(ui.transcribe(app,io.BytesIO(),44,ident,"ca"),{"id":ident})
            with self.assertRaises(ValueError):ui.transcribe(app,io.BytesIO(),44,"2"*32,"ca")
            with self.assertRaises(ValueError):ui.handle(app,None,"/web/transcript",{"id":"2"*32},"")
            ui.draft.update("done",text="Esborrany local")
            self.assertEqual(ui.handle(app,None,"/web/transcript",{"id":ident},"")["text"],"Esborrany local")
            ui.handle(app,None,"/web/forget-note",{"id":ident},"")
            self.assertIsNone(ui.draft)
            with self.assertRaises(ValueError):ui.handle(app,None,"/web/transcript",{"id":ident},"")
            ui.handle(app,None,"/web/forget-note",{"id":"3"*32},"")
            with self.assertRaises(ValueError):ui.transcribe(app,io.BytesIO(),44,"3"*32,"ca")
            with self.assertRaises(ValueError):ui.transcribe(app,io.BytesIO(),90000000,"4"*32,"ca")
            self.assertEqual(receive.call_count,1)
        self.assertFalse((self.root/"notebook").exists())

    def test_summary_needs_approval_current_profile_and_an_agent_connection(self):
        ui=Browser(self.root)
        def check(profile):
            if profile!="p":raise ValueError("profile")
        app=SimpleNamespace(lock=threading.Lock(),running=True,pocket=self.root,check_generation=check,
              saved=dict(engine="talk",url="wss://example.invalid",session="agent:main:lab"))
        raw=dict(id="6"*32,confirm=True,lang="ca",text="Fragments revisats")
        def summarize(body,profile="p"):return ui.handle(app,None,"/web/summary",body,profile)
        with self.assertRaises(ValueError):summarize(dict(raw,id="5"*32))
        app.saved["engine"]="agent"
        for bad in (dict(raw,lang="xx"),dict(raw,confirm=1),dict(raw,text=""),dict(raw,text="x"*48001)):
            with self.assertRaises(ValueError):summarize(bad)
        with self.assertRaises(ValueError):summarize(dict(raw,id="4"*32),"old")
        (self.root/"device-token").write_text("local-test")
        @contextlib.asynccontextmanager
        async def open_gateway(url):
            self.assertEqual(url,app.saved["url"])
            yield object()
        class Gateway:
            def __init__(self,*args,**kw):self.agent=kw["agent"]
            async def open(self):pass
            async def stop(self):pass
        async def receive(gateway,session,question,directions,writer):
            self.assertTrue(gateway.agent)
            self.assertEqual(session,"agent:main:lab")
            self.assertEqual(json.loads(question),{"transcript":raw["text"]})
            self.assertIn("Catalan",directions)
            self.assertIsNone(writer)
            return "Resposta de prova"
        with patch("bridge.open_gateway",open_gateway),patch("bridge.Gateway",Gateway),patch("bridge.ask_agent",receive):
            self.assertEqual(summarize(raw),{"summary":"Resposta de prova"})
            with self.assertRaises(ValueError):summarize(raw)
        self.assertEqual(ui.sessions,{})

    def test_keyboard_turn_is_explicit_private_and_not_a_transcript(self):
        ui=Browser(self.root)
        def check(profile):
            if profile!="p":raise ValueError("profile")
        app=SimpleNamespace(lock=threading.Lock(),running=True,pocket=self.root,check_generation=check,
              saved=dict(engine="talk",url="wss://example.invalid",session="agent:main:lab"))
        raw=dict(id="6"*32,confirm=True,lang="ca",text="Què farem demà?")
        def submit(data,profile="p"):return ui.handle(app,None,"/web/question",data,profile)
        with self.assertRaises(ValueError):submit(dict(raw,id="1"*32))
        app.saved["engine"]="agent"
        for bad in (dict(raw,lang="xx"),dict(raw,confirm=1),dict(raw,text=" "),dict(raw,text="x"*2001),
                    dict(raw,text="a\x00b"),dict(raw,text={"notes":"private"})):
            with self.assertRaises(ValueError):submit(bad)
        with self.assertRaises(ValueError):submit(dict(raw,id="2"*32),"old")
        with self.assertRaises(ValueError):submit(dict(raw,id="3"*32))
        (self.root/"device-token").write_text("local-test")
        @contextlib.asynccontextmanager
        async def open_gateway(url):
            self.assertEqual(url,app.saved["url"])
            yield object()
        class Gateway:
            def __init__(self,*args,**kw):self.agent=kw["agent"]
            async def open(self):pass
            async def stop(self):pass
        seen=[]
        async def receive(gateway,session,question,directions,writer):
            self.assertTrue(gateway.agent)
            self.assertEqual(session,"agent:main:lab")
            self.assertEqual(question,raw["text"])
            self.assertIn("Catalan",directions)
            self.assertNotIn("transcript",directions)
            self.assertIsNone(writer)
            seen.append(question)
            return "**Text** de prova"
        with patch("bridge.open_gateway",open_gateway),patch("bridge.Gateway",Gateway),patch("bridge.ask_agent",receive):
            with ui.use("4"*32,Call("p",{"token":"test"},"ca",False)):
                with self.assertRaises(ValueError):submit(dict(raw,id="5"*32))
            self.assertEqual(submit(raw),{"answer":"Text de prova"})
            with self.assertRaises(ValueError):submit(raw)
        self.assertEqual(seen,[raw["text"]])
        self.assertEqual(ui.sessions,{})

    def test_voice_packet_sequence(self):
        link={"token":"ephemeral"}
        call=Call("test",link,"ca",False)
        self.assertTrue(call.login.endswith(b"\nca\ntext"))
        mic={"kind":"M","seq":0,"data":base64.b64encode(b"\x01\x00"*1920).decode()}
        for bad in (dict(mic,seq=1),dict(mic,seq=False),dict(mic,kind="L"),dict(mic,data="YQ=="),
                    dict(mic,data=base64.b64encode(bytes(11522)).decode())):
            with self.assertRaises(ValueError):call.push("test",bad)
        with self.assertRaises(ValueError):call.push("other",mic)
        self.assertEqual(call.push("test",mic),{"seq":1})
        with self.assertRaises(ValueError):call.push("test",mic)
        self.assertEqual(call.push("test",{"seq":1,"kind":"F"}),{"seq":2})
        for item in (dict(mic,seq=2),{"seq":2,"kind":"F"}):
            with self.assertRaises(ValueError):call.push("test",item)
        self.assertTrue(call.finish)
        call.stop.set()
        with self.assertRaises(ValueError):call.push("test",{"seq":2,"kind":"J","data":"MTIzNDU2Nzgr"})


class HomePolicy(unittest.TestCase):
    def test_credential_destination(self):
        for url in ("http://example.test","http://127.0.0.1","http://8.8.8.8","https://169.254.169.254",
                    "https://alice@ha.example.test","https://ha.example.test/?a","https://ha.example.test:65536",
                    "https://ha.example.test/api","https://ha.example.test#fragment","https://x..x"):
            with self.assertRaises(HomeError):Home(credentials(url=url,allowHttp=True))
        with self.assertRaises(HomeError):Home(credentials(url="http://10.0.1.2:8123"))
        self.assertFalse(Home(credentials(url="http://10.0.1.2:8123",allowHttp=True)).tls)
        for code in (301,302,307,308):
            with self.assertRaises(HomeError) as err:ensure_status(code)
            self.assertEqual(err.exception.code,9)
        for token in ("short","header\r\nX-Secret: true","a."+"x"*800+".b"):
            with self.assertRaises(HomeError):Home(credentials(token=token))

    def test_discovery_only_returns_labels(self):
        home=Home(credentials())
        dataset=[{"entity_id":"camera.test","state":"off","attributes":{"access_token":"sensitive","friendly_name":"Jardí"}},
                 {"entity_id":"person.someone"},{"entity_id":"light.test"},
                 {"entity_id":"sensor.bad/../id"},{"entity_id":"lock.door"}]
        with patch.object(home,"read",return_value=dataset):
            self.assertEqual(home.discover(),[{"id":"camera.test","name":"Jardí"},{"id":"light.test","name":"light.test"}])

    def test_control_is_explicit_bound_to_target_and_one_use(self):
        ui=Controls()
        auth=credentials()
        home=Home(auth)
        reading={"power":0}
        self.assertEqual(ui.grant(home,"camera.test",reading),"")
        self.assertEqual(ui.grant(home,"sensor.test",reading),"")
        self.assertEqual(ui.grant(home,"input_boolean.test",{"power":-1}),"")
        def command():
            return dict(op="change",auth=auth,confirm=True,on=True,entity="light.test",ticket=ui.grant(home,"light.test",reading))
        with patch.object(Home,"change",return_value={"power":1}) as change:
            for bad in (dict(command(),entity="light.other"),dict(command(),entity="switch.test"),dict(command(),on=False),
                        dict(command(),auth=credentials(url="https://other.invalid")),dict(command(),confirm=False)):
                with self.assertRaises(HomeError):ui.handle(bad)
            with patch("web_home.time.monotonic",return_value=1):expired=command()
            with patch("web_home.time.monotonic",return_value=60):
                with self.assertRaises(HomeError):ui.handle(expired)
            change.assert_not_called()
            good=command()
            self.assertEqual(ui.handle(good)["power"],1)
            with self.assertRaises(HomeError):ui.handle(good)
            change.assert_called_once_with("light.test",0)
        with patch.object(home,"value",return_value={"power":1}),patch.object(home,"request") as post:
            with self.assertRaises(HomeError) as err:home.change("light.test",0)
            self.assertEqual(err.exception.code,14)
            post.assert_not_called()
