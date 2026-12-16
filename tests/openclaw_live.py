#!/usr/bin/env python3
"""Exercise the actual OpenClaw Gateway in disposable directories, using a local
Realtime provider fixture. No user gateway, paid provider or network account.
Requires openclaw on PATH and the bridge Python dependencies.
"""
import asyncio
import base64
import contextlib
import json
import os
from pathlib import Path
import secrets
import signal
import socket
import ssl
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch
from websockets.asyncio.server import serve
from websockets.asyncio.client import ClientConnection
from websockets.exceptions import ConnectionClosed

sys.path.insert(0,str(Path(__file__).resolve().parents[1] / "tools/openclaw"))
import bridge

def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1",0))
        return sock.getsockname()[1]

pcm=b"\x21\x01"*960
observed=[]

async def provider(ws):
    async def emit(kind,**extra):
        await ws.send(json.dumps(dict(type=kind,event_id=secrets.token_hex(4),**extra)))
    print("Local Realtime fixture connected",flush=True)
    await emit("session.created",session={"id":"local","type":"realtime"})
    responded=False
    try:
        async for message in ws:
            pkt=json.loads(message)
            kind=pkt.get("type")
            observed.append(kind)
            if len(observed)<8:print("Realtime fixture",kind,flush=True)
            if kind=="session.update":
                await emit("session.updated",session=pkt["session"])
            if kind=="input_audio_buffer.append" and not responded:
                assert base64.b64decode(pkt["audio"])==pcm
                responded=True
                await emit("input_audio_buffer.speech_started",item_id="item-1",audio_start_ms=0)
                await emit("input_audio_buffer.speech_stopped",item_id="item-1",audio_end_ms=40)
                await emit("input_audio_buffer.committed",item_id="item-1")
                await emit("conversation.item.input_audio_transcription.completed",item_id="item-1",transcript="Bon dia!")
                await emit("response.created",response={"id":"response-1","status":"in_progress"})
                await emit("response.output_audio_transcript.done",response_id="response-1",item_id="item-2",transcript="Hola, Mica!")
                await emit("response.output_audio.delta",response_id="response-1",item_id="item-2",delta=base64.b64encode(pcm*2).decode())
                await emit("response.output_audio.done",response_id="response-1",item_id="item-2")
                await emit("response.done",response={"id":"response-1","status":"completed","output":[]})
    except ConnectionClosed:
        pass

async def wait_server(proc,port):
    for _ in range(225):
        if proc.returncode is not None:raise RuntimeError("Gateway failed to start")
        try:
            _,w=await asyncio.open_connection("127.0.0.1",port)
            w.close();await w.wait_closed();return
        except ConnectionRefusedError:
            await asyncio.sleep(.2)
    raise RuntimeError("No loopback listener")

recv=ClientConnection.recv
async def inspect_event(ws,*args,**kwargs):
    message=await recv(ws,*args,**kwargs)
    parsed=json.loads(message)
    payload=parsed.get("payload") or {}
    if isinstance(payload,dict) and (parsed.get("event","").startswith("talk") or "sessionId" in payload):
        print("Gateway event",parsed.get("event"),payload.get("type"),flush=True)
    return message

async def run(root):
    root=root.resolve()
    port=free_port()
    watch_port=free_port()
    directory=root/"bridge"
    bridge.initialize(directory,"127.0.0.1")
    async with serve(provider,"127.0.0.1",0) as api:
        realtime_port=api.sockets[0].getsockname()[1]
        workspace,home,state,logs=(root/p for p in ("workspace","home","state","logs"))
        for d in (workspace,home,state,logs):d.mkdir(mode=0o700)
        config=state/"openclaw.json"
        token=secrets.token_urlsafe(34)
        settings={
            "gateway":{"port":port,"mode":"local","bind":"loopback","controlUi":{"enabled":False},"auth":{"mode":"token"}},
            "agents":{"defaults":{"workspace":str(workspace),"skipBootstrap":True}},
            "logging":{"file":str(logs/"gateway.log"),"level":"info"},
            "talk":{"realtime":{"provider":"openai","transport":"gateway-relay","mode":"realtime",
                                "brain":"agent-consult","model":"gpt-realtime",
                                "providers":{"openai":{"apiKey":"test-local","baseUrl":"ws://127.0.0.1:%s/v1/realtime"%realtime_port}}}},
        }
        config.write_text(json.dumps(settings))
        env={"PATH":os.environ["PATH"],"HOME":str(home),"OPENCLAW_HOME":str(home),"OPENCLAW_STATE_DIR":str(state),
             "OPENCLAW_CONFIG_PATH":str(config),"OPENCLAW_NO_RESPAWN":"1","OPENCLAW_GATEWAY_TOKEN":token,
             "OPENCLAW_SKIP_CHANNELS":"1","OPENCLAW_SKIP_CRON":"1","OPENCLAW_DISABLE_BONJOUR":"1",
             "OPENCLAW_SKIP_BROWSER_CONTROL_SERVER":"1","OPENCLAW_SKIP_GMAIL_WATCHER":"1","TMPDIR":str(root)}
        async def cli(*args):
            return await asyncio.create_subprocess_exec("openclaw",*args,env=env,cwd=home,
                   stdout=asyncio.subprocess.PIPE,stderr=asyncio.subprocess.STDOUT,start_new_session=True)
        gateway=await cli("gateway","run","--bind","loopback","--port",str(port),"--tailscale","off")
        opts=SimpleNamespace(gateway_url=f"ws://127.0.0.1:{port}",bind="127.0.0.1",port=watch_port,session="agent:main:mica-lab",provider="openai")
        stdout=asyncio.create_task(gateway.stdout.read())
        server=None
        failure=True
        try:
            await wait_server(gateway,port)
            with patch.dict(os.environ,{"OPENCLAW_GATEWAY_TOKEN":token}), patch.object(ClientConnection,"recv",inspect_event):
                try:
                    await bridge.check(directory,opts)
                except bridge.BridgeError as e:
                    if e.status!=b"P":raise
                    approval=await cli("devices","approve","--latest","--url",opts.gateway_url)
                    await approval.communicate()
                    if approval.returncode:raise RuntimeError("Automatic lab-only pairing failed") from e
                    await bridge.check(directory,opts)
                assert (directory/"device-token").exists(), "Expected an independently paired client"
                os.environ.pop("OPENCLAW_GATEWAY_TOKEN",None)
                server=asyncio.create_task(bridge.serve(directory,opts))
                await asyncio.sleep(.2)
                tls=ssl.create_default_context(cafile=str(directory/"ca.pem"))
                reader,writer=await asyncio.open_connection("127.0.0.1",watch_port,ssl=tls)
                await bridge.send_frame(writer,b"L",b"2\n"+(directory/"watch-token").read_bytes()+b"\nca")
                frames=[]
                audio=bytearray()
                for _ in range(40):
                    k,d=await asyncio.wait_for(bridge.read_frame(reader),12)
                    print("Watch",k,len(d),flush=True)
                    frames.append(k)
                    if frames.count(b"H")>5:raise RuntimeError("Talk event timeout")
                    if k==b"E":raise RuntimeError("Bridge status "+repr(d))
                    if k==b"R":await bridge.send_frame(writer,b"M",pcm)
                    elif k==b"H":await bridge.send_frame(writer,b"H")
                    elif k==b"Z":assert d==b"=Hola, Mica!"
                    elif k==b"V":audio.extend(d)
                    elif k==b"D" and b"V" in frames:break
                await bridge.send_frame(writer,b"C")
                await asyncio.wait_for(reader.read(),7)
                writer.close()
                await writer.wait_closed()
                print("Frames",b"".join(frames))
                assert audio==pcm*2 and all(kind in frames for kind in (b"R",b"A",b"U",b"D",b"Z"))
                assert "input_audio_buffer.append" in observed
                failure=False
        finally:
            if server:
                server.cancel()
                await asyncio.gather(server,return_exceptions=True)
            if gateway.returncode is None:
                with contextlib.suppress(ProcessLookupError):os.killpg(gateway.pid,signal.SIGTERM)
                try:await asyncio.wait_for(gateway.wait(),8)
                except asyncio.TimeoutError:
                    with contextlib.suppress(ProcessLookupError):os.killpg(gateway.pid,signal.SIGKILL)
                    await gateway.wait()
            output=(await stdout).decode(errors="replace").replace(token,"<redacted>")
            if failure:print("Observed",observed[:12],"gateway log",output[-1500:])
            else:print("OpenClaw Gateway and TLS relay passed with loopback Realtime fixture")

if __name__=="__main__":
    with tempfile.TemporaryDirectory(prefix="mica-lab-") as folder:asyncio.run(run(Path(folder)))
