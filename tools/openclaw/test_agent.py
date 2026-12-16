import asyncio
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import bridge
import panel


class Fixture:
    def __init__(self):
        self.submission = self.receiver = None
        self.events = asyncio.Queue()
        self.sent = asyncio.Event()
        self.calls = []
        self.frames = []

    async def rpc(self, method, params, timeout):
        self.calls.append((method, params))
        self.sent.set()
        if method=="chat.send":
            return {"runId":params["idempotencyKey"], "status":"started"}
        return {}

    def write(self, data):
        self.frames.append(data)

    async def drain(self):
        pass


class Agent(unittest.IsolatedAsyncioTestCase):
    async def start(self):
        g=Fixture()
        session="agent:main:mica"
        task=asyncio.create_task(bridge.ask_agent(g,session,"Què faig avui?","En català.",g))
        await asyncio.wait_for(g.sent.wait(),1)
        cmd=g.calls[0][1]
        self.assertEqual(cmd["sessionKey"],session)
        self.assertFalse(cmd["deliver"])
        self.assertIn("Què faig avui?",cmd["message"])
        self.assertEqual(cmd["idempotencyKey"],g.submission)
        return g,task,{"sessionKey":session,"runId":g.submission}

    async def test_native_agent(self):
        g,task,match=await self.start()
        for attr in ("runId","sessionKey"):
            g.events.put_nowait({**match,attr:"other","state":"final",
                                 "message":{"role":"assistant","content":"unrelated"}})
        g.events.put_nowait({**match,"state":"delta","message":{"role":"assistant","content":"Bon dia!"}})
        g.events.put_nowait({**match,"state":"final","message":{"role":"assistant","content":[
            {"type":"thinking","text":"hidden"},{"type":"toolCall","text":"private"},
            {"type":"text","text":"<think>secret</think> La reunió és a les deu."}]}})
        self.assertEqual(await asyncio.wait_for(task,2),"La reunió és a les deu.")
        self.assertEqual(g.frames,[b"A\0\x08Bon dia!"])
        self.assertIsNone(g.submission)
        self.assertEqual(len(g.calls),1)
        self.assertEqual(bridge.visible_text({"role":"tool","content":"hidden"}),"")
        self.assertEqual(bridge.visible_text({"role":"assistant","content":"<think>unfinished"}),"")

    async def test_stop_only_the_active_submission(self):
        g,task,match=await self.start()
        task.cancel()
        with self.assertRaises(asyncio.CancelledError):
            await task
        self.assertEqual(g.calls[-1],("chat.abort",match))
        self.assertIsNone(g.submission)

    async def test_missing_final_or_stale_session(self):
        for state in ("aborted","error","final"):
            g,task,match=await self.start()
            g.events.put_nowait({**match,"state":state})
            with self.assertRaises(bridge.BridgeError):
                await asyncio.wait_for(task,2)
            self.assertEqual(len(g.calls),1)
        for key in ["agent:main:whatsapp:group:abc","group:user","main","/","agent:app:","agent:app:hé"]:
            with self.assertRaises(ValueError):bridge.agent_session(key)

    def test_isolated_app_credential(self):
        with tempfile.TemporaryDirectory() as folder,patch.object(panel.shutil,"which",return_value="/test"):
            controller=panel.Panel(Path(folder),Path(folder)/"site.html")
            controller.model="available"
            sample={"host":"127.0.0.1","engine":"agent","secret":"fake-credential"}
            state,values,env,args,command=controller.options(sample)
            self.assertEqual(env["OPENCLAW_GATEWAY_TOKEN"],sample["secret"])
            self.assertNotIn("MICA_CHAT_KEY",env)
            self.assertTrue("--gateway-url" in command and "--pipeline" in command and "--session" in command)
            self.assertEqual(json.loads((state/"profile.json").read_text())["provider"],"agent")
            for item in state.iterdir():
                self.assertNotIn(sample["secret"].encode(),item.read_bytes())
            self.assertNotIn(sample["secret"],str(values)+str(command)+str(args))
            second,*_=controller.options(dict(sample,engine="talk"))
            self.assertNotEqual(second,state)
            self.assertNotEqual((second/"watch-token").read_bytes(),(state/"watch-token").read_bytes())
            with self.assertRaises(ValueError):
                controller.options(dict(sample,session="main"))
