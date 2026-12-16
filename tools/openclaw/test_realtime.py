"""Realtime Talk uses only the official gateway relay, with no paid provider."""
import asyncio
import base64
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import bridge
import realtime
from panel import Panel


class Realtime(unittest.IsolatedAsyncioTestCase):
    def test_settings(self):
        values=dict(provider="voice-1",talk_model="prov/model",talk_voice="mar",brain="none",
                    silence_ms="1350",vad_threshold="0.35")
        self.assertEqual(realtime.overrides(values),{
            "provider":"voice-1","model":"prov/model","voice":"mar","brain":"none",
            "silenceDurationMs":1350,"vadThreshold":.35})
        self.assertEqual(len(realtime.trailing_silence(SimpleNamespace(**values))),1550*48)
        self.assertEqual(realtime.overrides({}),{"brain":"agent-consult"})
        for key,value in (("silence_ms","100"),("silence_ms","2500"),("brain","direct-tools"),
                ("vad_threshold","nan"),("vad_threshold","1e10"),("provider","a\n"),
                ("talk_voice","--foo"),("talk_model","a"*129)):
            with self.assertRaises(ValueError):
                realtime.overrides({key:value})
        with tempfile.TemporaryDirectory() as root:
            with patch("panel.APP_ROOT",Path(root)):
                p=Panel(Path(root),Path(root)/"usb.html")
            state,saved,env,_,cmd=p.options(dict(engine="talk",secret="fixture-token",host="127.0.0.1",**values))
            self.assertEqual(env["OPENCLAW_GATEWAY_TOKEN"],"fixture-token")
            self.assertNotIn("fixture-token",repr([state,saved,cmd]))
            self.assertIn("--pocket",cmd)
            for key,value in values.items():
                self.assertEqual(saved[key],value)
                self.assertIn("--"+key.replace("_","-")+"="+value,cmd)

    def test_pcm(self):
        for size in (1,2,3,1024,16000,16001):
            for value in (b"\x00\x80",b"\xff\x7f",b"\x00\x00"):
                up=realtime.convert(value*size,True)
                self.assertEqual(up,value*((size*3+1)//2))
                self.assertEqual(realtime.convert(up,False)[:size*2],value*size)
        for data in (b"",b"1",b"123"):
            with self.assertRaises(ValueError):
                realtime.convert(data,True)
        for data in (b"",b"!",base64.b64encode(b"\0"),base64.b64encode(bytes(48002))):
            with self.assertRaises(bridge.BridgeError):
                realtime.pcm({"audioBase64":data})

    async def test_warming(self):
        calls=[]
        async def rpc(method,args,timeout):
            calls.append(method)
            if len(calls)==1:
                raise bridge.BridgeError(b"W","warming")
            provider=dict(id="demo",configured=True,models=["m","<b>"],voices=["riu"],
                          voicesByModel={"m":["niu"]},secret="must-not-leak",brains=["none","direct-tools"])
            return {"realtime":{"activeProvider":"demo","ready":True,"providers":[provider,
                dict(provider,id="no-relay",transports=["webrtc"])]}}
        result=await realtime.query(SimpleNamespace(methods=["talk.catalog"],rpc=rpc))
        self.assertEqual(calls,["talk.catalog"]*2)
        self.assertEqual(result,{"active":"demo","ready":True,"providers":[{
            "id":"demo","configured":True,"voices":["riu"],"voicesByModel":{"m":["niu"]},"models":["m"],"brains":["none"]}]})

    async def test_cancel_stale_audio_and_repeated_events(self):
        queue=asyncio.Queue()
        calls=[]
        async def rpc(method,args):
            calls.append((method,args))
            return {"status":"applied"}
        gateway=SimpleNamespace(events=queue,methods=["talk.session.cancelOutput"],rpc=rpc)
        frames=[]
        async def send(writer,key,payload=b""):
            frames.append((key,payload))
        playback=bridge.Playback(gateway,None,"mine")
        def put(kind,turn,number,**kwargs):
            queue.put_nowait({"relaySessionId":"mine","type":kind,"talkEvent":{"id":number,"turnId":turn},**kwargs})
        with patch("bridge.send_frame",send):
            task=asyncio.create_task(bridge.gateway_events(gateway,None,playback,"mine",asyncio.Event(),True))
            put("ready","first",1)
            put("ready","first",1)
            put("responseStarted","first",2)
            await asyncio.sleep(.01)
            await playback.interrupt()
            put("audio","first",3,audioBase64="AQI=")
            put("transcript","first",4,role="assistant",text="stale",final=True)
            put("audioDone","first",5)
            put("responseStarted","second",6)
            put("audio","first",7,audioBase64="AQI=")
            put("transcript","second",8,role="assistant",text="Bon dia",final=True)
            put("audio","second",9,audioBase64="AwQ=")
            put("audio","second",9,audioBase64="AwQ=")
            put("audioDone","second",10)
            put("close","second",11)
            await asyncio.wait_for(task,1)
        self.assertEqual(calls,[("talk.session.cancelOutput",{"sessionId":"mine","turnId":"first","reason":"barge-in"})])
        self.assertEqual([data for kind,data in frames if kind==b"A"],[b"Bon dia"])
        self.assertEqual([kind for kind,data in frames].count(b"R"),1)
        self.assertEqual(playback.queue.get_nowait()[:2],(b"V",b"\x03\x04"))
        self.assertEqual(playback.queue.get_nowait()[:2],(b"D",b""))
        self.assertTrue(playback.queue.empty())

    async def test_retry_connect_only(self):
        calls=[]
        class Connection:
            async def __aenter__(self):
                calls.append("open")
                if len(calls)==1:raise ConnectionRefusedError()
                return self
            async def __aexit__(self,*args):
                calls.append("close")
        with patch("bridge.connect_gateway",lambda url:Connection()):
            with self.assertRaises(ConnectionResetError):
                async with bridge.open_gateway("ws://127.0.0.1:123"):
                    calls.append("question")
                    raise ConnectionResetError()
        self.assertEqual(calls,["open","open","question","close"])

