"""Network-isolated tests for provider adapters, mute, PTT and credentials."""
import asyncio
import base64
import contextlib
import json
import os
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import assistant
import bridge


class Response:
    def __init__(self,status,body=None):
        self.body=body
        self.status=status
    def read(self,limit):
        return json.dumps(self.body).encode()[:limit]


class Profile(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name)
        self.path=self.root/"profile.json"
    def profile(self,**params):
        self.path.write_text(json.dumps(params))
        return assistant.Pipeline(self.path)

    def test_voice_format(self):
        rich="<think>hidden</think>**Resposta**\n*Demà* · 3 * 5 * 2\n- [font](https://mica.invalid)"
        self.assertEqual(assistant.plain(rich),"Resposta\nDemà · 3 * 5 * 2\nfont")
        self.assertEqual(assistant.plain("Resposta<think>notes"),"Resposta")
        self.assertEqual(assistant.plain("a_b_c + 2**3 + 2**4"),"a_b_c + 2**3 + 2**4")

    def test_bad_config(self):
        for url in ("http://example.test/","https://user:pass@example.test/api","https://example.test/api?k=secret",
                    "https://example.test/route#token","file:///tmp/x"):
            with self.assertRaises(ValueError):self.profile(provider="compatible",url=url,model="x")
        with self.assertRaises(ValueError):self.profile(provider="local",url="https://example.test/api")
        with self.assertRaises(ValueError):self.profile(provider="local",secret="key")

    async def test_commands_only(self):
        with patch.dict(os.environ,{"MICA_CHAT_KEY":"test-only"}):
            engine=self.profile(provider="commands",tts="none")
            self.assertFalse(engine.key)
            with patch.object(engine,"post",side_effect=AssertionError("Model reached")):
                for lang in assistant.LANG:
                    self.assertGreater(len(await engine.ask("text",lang)),24)
                with self.assertRaises(ValueError): await engine.ask("text","en",voice=False)
        with self.assertRaises(ValueError):self.profile(provider="local",model="model:cloud")

    def test_export(self):
        endpoint=self.root/"device.json"
        bridge.initialize(self.root,"127.0.0.1")
        bridge.export_link(self.root,endpoint,8765)
        config=json.loads(endpoint.read_text())
        self.assertEqual(set(config),{"host","port","ca","token"})
        self.assertEqual(config["token"],(self.root/"watch-token").read_text())
        self.assertNotIn("PRIVATE KEY",endpoint.read_text())
        self.assertLess(len(endpoint.read_bytes()),4096)
        if os.name!="nt":self.assertEqual(endpoint.stat().st_mode & 0o777,0o600)
        with self.assertRaises(ValueError):bridge.export_link(self.root,endpoint,8765)

    async def test_profiles(self):
        with patch.dict(os.environ,{"MICA_CHAT_KEY":"test-only"}):
            for provider in ("openai","anthropic","openrouter","openclaw","compatible","local"):
                kw={"provider":provider,"model":"tester"}
                if provider=="compatible":kw["url"]="https://voice.invalid/v1/chat/completions"
                engine=self.profile(**kw)
                which="HTTPSConnection" if engine.url.startswith("https") else "HTTPConnection"
                with patch.object(assistant.http.client,which) as mock:
                    conn=mock.return_value
                    content=({"content":[{"type":"text","text":"Hola!"}]} if provider=="anthropic"
                        else {"choices":[{"message":{"content":"Hola!"}}]})
                    conn.getresponse.return_value=Response(200,content)
                    answer=await engine.ask("Bon dia","ca",[("A","B")]*8)
                    self.assertEqual(answer,"Hola!")
                    method,url,raw,headers=conn.request.call_args.args
                    request=json.loads(raw)
                    self.assertEqual(method,"POST")
                    self.assertLessEqual(len(request["messages"]),10)
                    self.assertEqual(request["messages"][-1]["content"],"Bon dia")
                    if provider=="anthropic":self.assertEqual(headers["x-api-key"],"test-only")
                    elif provider=="local":self.assertNotIn("Authorization",headers)
                    else:self.assertEqual(headers["Authorization"],"Bearer test-only")
                    conn.getresponse.return_value=Response(307)
                    with self.assertRaises(ValueError):await engine.ask("prova","ca")
                    self.assertEqual(conn.request.call_count,2)

    def test_gate(self):
        gate=assistant.SpeechGate(self.profile())
        silence=bytes(1920)
        speech=b"\x22\x16"*960
        for _ in range(90):self.assertIsNone(gate.feed(silence))
        for _ in range(12):self.assertIsNone(gate.feed(speech))
        for _ in range(20):self.assertIsNone(gate.feed(silence))
        self.assertEqual(gate.feed(silence),silence*7+speech*12+silence*21)
        gate.hold=True
        for _ in range(25):self.assertIsNone(gate.feed(silence))
        self.assertFalse(gate.finish())
        gate.feed(speech)
        for _ in range(25):self.assertIsNone(gate.feed(silence))
        self.assertFalse(gate.finish())
        self.assertFalse(gate.finish())
        for _ in range(549):self.assertIsNone(gate.feed(speech))
        self.assertEqual(len(gate.feed(speech)),48000*22)


class Writer:
    def __init__(self):self.queue=asyncio.Queue()
    def write(self,data):self.queue.put_nowait((data[:1],data[3:]))
    async def drain(self):pass
    async def read(self,kind):
        packet,payload=await asyncio.wait_for(self.queue.get(),3)
        assert kind==packet,(kind,packet)
        return payload


def push(reader,kind,body=b""):
    reader.feed_data(kind+len(body).to_bytes(2,"big")+body)


class Call(unittest.IsolatedAsyncioTestCase):
    def test_subtitles(self):
        message="Avui tens reunió a les deu i després pots anar a recollir el llibre a la biblioteca."
        pages=list(bridge.subtitle_pages(message,480000))
        self.assertGreater(len(pages),1)
        self.assertEqual(pages[0][0],0)
        self.assertEqual(b" ".join(page for _,page in pages).decode(),message)
        self.assertTrue(all(0<=time<480000 and len(page)<=144 for time,page in pages))
        self.assertEqual(list(bridge.subtitle_pages("",1000)),[])
        long=list(bridge.subtitle_pages("🍊"*80,32000))
        self.assertEqual(b"".join(page for _,page in long).decode(),"🍊"*80)
        self.assertTrue(all(0<len(page)<=144 for _,page in long))

    async def test_gateway_push_and_barge_in(self):
        writer=Writer()
        reader=asyncio.StreamReader()
        methods=[]
        async def rpc(method,params):
            methods.append((method,params))
            return {}
        api=SimpleNamespace(rpc=rpc,methods=["talk.session.cancelOutput"])
        playback=bridge.Playback(api,writer,"s1")
        playback.turn_id="t1"
        playback.add(b"V",bytes(1920))
        job=asyncio.create_task(bridge.watch_audio(reader,api,"s1",playback))
        push(reader,b"P")
        push(reader,b"M",b"\x07\x03"*960)
        push(reader,b"F")
        push(reader,b"I")
        await writer.read(b"X")
        push(reader,b"C")
        await asyncio.wait_for(job,3)
        self.assertEqual([m[0] for m in methods],["talk.session.appendAudio"]*2+["talk.session.cancelOutput"])
        self.assertEqual(base64.b64decode(methods[1][1]["audioBase64"]),bytes(57600))
        self.assertEqual(methods[-1][1],{"sessionId":"s1","turnId":"t1","reason":"barge-in"})
        self.assertTrue(playback.queue.empty())

    async def test_interrupt_chat_and_next_turn(self):
        writer=Writer()
        reader=asyncio.StreamReader()
        speaking=asyncio.Event()
        async def transcribe(data,lang,live):return "Hola!"
        state=[]
        async def ask(text,lang,history):
            state.append(text)
            if len(state)==1:
                speaking.set()
                await asyncio.sleep(30)
            return "Bon dia!"
        async def speak(text,lang):return b"\x18\x04"*300
        pipeline=SimpleNamespace(transcribe=transcribe,ask=ask,speak=speak,threshold=340,silence=750)
        job=asyncio.create_task(bridge.converse(pipeline,reader,writer,"ca"))
        await writer.read(b"R")
        push(reader,b"P")
        for i in range(2):
            for _ in range(10):push(reader,b"M",b"\x11\x12"*960)
            push(reader,b"F")
            await writer.read(b"W")
            self.assertEqual(await writer.read(b"U"),b"Hola!")
            if i==0:
                await asyncio.wait_for(speaking.wait(),1)
                push(reader,b"I");await writer.read(b"X")
        self.assertEqual(await writer.read(b"A"),b"Bon dia!")
        self.assertEqual(len(await writer.read(b"V")),600)
        await writer.read(b"D")
        push(reader,b"C")
        await asyncio.wait_for(job,3)


if __name__=="__main__":unittest.main()
