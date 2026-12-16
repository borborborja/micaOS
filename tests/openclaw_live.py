#!/usr/bin/env python3
"""Exercise the actual OpenClaw Gateway in disposable directories, using a local
Realtime provider fixture. No user gateway, paid provider or network account.
Requires openclaw on PATH and the bridge Python dependencies.
"""
import asyncio
import argparse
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
import pocket_link
import realtime

def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1",0))
        return sock.getsockname()[1]

pcm=b"\x21\x01"*960
observed=[]
turns=[]
requests=[]
# The browser tests can hold a synthetic reply until the operator explicitly
# finishes speaking. Otherwise the fixture responds to the first audio frame.
voice_gate=None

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
                requests.append(pkt["session"])
                await emit("session.updated",session=pkt["session"])
            if kind=="input_audio_buffer.append" and not responded:
                block=base64.b64decode(pkt["audio"])
                if not any(block):
                    # The gateway may reconnect between a dropped utterance
                    # and the trailing VAD silence. Silence is never a prompt.
                    continue
                turns.append(block)
                responded=True
                if block==b"\x00\x06"*960:
                    await ws.close(code=1011,reason="temporary lab outage")
                    return
                if voice_gate is not None:
                    await asyncio.wait_for(voice_gate.wait(),15)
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

async def native_turns(directory,options,client,binary):
    from voice_live import native
    host="127.0.0.1" if client=="apple" else "10.0.2.2"
    assert options.bind=="127.0.0.1"
    bridge.issue_leaf(directory,host)
    bridge.write_secret(directory/"host",host.encode())
    wrong=directory.parent/("wrong-"+client)
    bridge.initialize(wrong,host)
    ca=ssl.PEM_cert_to_DER_cert((wrong/"ca.pem").read_text())
    invitation=pocket_link.issue(directory,{"engine":"talk","host":host,"port":options.port,
                                           "session":options.session},bridge.write_secret)
    fixtures=directory/("fixtures-"+client)
    fixtures.mkdir(mode=0o700)
    for name,value in (("invitation",invitation),("wrong",dict(invitation,anchor=base64.b64encode(ca).decode()))):
        (fixtures/(name+".json")).write_text(json.dumps(value))
    (fixtures/"spoken.pcm").write_bytes(pcm*3)
    ready=asyncio.Event()
    server=asyncio.create_task(native(directory,options,binary,ready) if binary else bridge.serve(directory,options))
    try:
        if binary:
            await asyncio.wait_for(ready.wait(),25)
        if client=="apple":
            exe=fixtures/"client"
            compiler=await asyncio.create_subprocess_exec("xcrun","swiftc","-parse-as-library","-swift-version","5",
                "-target","arm64-apple-macos14.0","companion/apple/PocketRelay.swift","tests/apple/RelayCheck.swift","-o",str(exe))
            assert await compiler.wait()==0
            cli=[str(exe),str(fixtures)]
        else:
            cli=["tools/check_android_ble.sh"]
        before=len(turns)
        proc=await asyncio.create_subprocess_exec(*cli,env={**os.environ,"MICA_TEST_POCKET":str(fixtures)})
        try:
            assert await asyncio.wait_for(proc.wait(),400)==0
        except asyncio.TimeoutError:
            proc.terminate();await proc.wait();raise
        assert pocket_link.status(directory)=="active"
        assert len(turns)==before+2
        print("Pocket",client,"· two real native turns over TLS, explicit text and voice OK")
    finally:
        pocket_link.revoke(directory)
        server.cancel()
        await asyncio.gather(server,return_exceptions=True)


async def browser_turns(cli,url,token):
    """Test the actual browser and launcher against this isolated Gateway only."""
    global voice_gate
    script=Path(__file__).resolve().parents[1]/"installer/fixtures/voice.mjs"
    compiler=await asyncio.create_subprocess_exec("c++","-std=c++17","-Wall","-Wextra","-Werror","-O2",
        "-Itests/ble","-Itests/host","-IHaloWatch/src","tests/ble/watch_peer.cpp","HaloWatch/src/studio.cpp",
        "-lz","-o","build/web-voice-peer")
    assert await compiler.wait()==0
    data=dict(url=url,token=token,port=free_port())
    count=len(turns)
    job=await asyncio.create_subprocess_exec("node",str(script),stdin=asyncio.subprocess.PIPE,stdout=asyncio.subprocess.PIPE)
    try:
        job.stdin.write(json.dumps(data).encode()+b"\n")
        while line:=await asyncio.wait_for(job.stdout.readline(),90):
            if line.strip()==b"ARM-BOOT":
                assert voice_gate is None
                voice_gate=asyncio.Event()
                job.stdin.write(b"ok\n")
            elif line.strip()==b"SEND-BOOT":
                assert voice_gate is not None
                voice_gate.set()
                voice_gate=None
            elif line.strip()==b"PAIR-LAB":
                assert url.startswith("ws://127.0.0.1:")
                approval=await cli("devices","approve","--latest","--url",url)
                await approval.communicate()
                assert not approval.returncode,"Lab pairing failed"
                job.stdin.write(b"ok\n")
            else:print(line.decode(errors="replace").strip(),flush=True)
        assert not await job.wait(),"The browser did not complete the OpenClaw checks."
        assert voice_gate is None and len(turns)-count==7 and all(any(chunk) for chunk in turns[count:])
    finally:
        if job.returncode is None:
            job.terminate()
            await job.wait()


async def run(root,clients=(),binary=None,web=False):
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
        opts=SimpleNamespace(gateway_url=f"ws://127.0.0.1:{port}",bind="127.0.0.1",port=watch_port,session="agent:main:mica-lab",provider="openai",pocket=True,
                             talk_voice="coral",talk_model="gpt-realtime",silence_ms="640",vad_threshold=".47")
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
                async with bridge.connect_gateway(opts.gateway_url) as ws:
                    connection=bridge.Gateway(ws,directory,"ca",opts.gateway_url)
                    try:
                        await connection.open()
                        catalog=await realtime.query(connection)
                        assert catalog["ready"] and catalog["active"]=="openai"
                        assert any(row["id"]=="openai" and "coral" in row["voices"] for row in catalog["providers"])
                        assert "test-local" not in str(catalog)
                        print("Talk catalog · active provider, relay transport and voices OK")
                    finally:
                        await connection.stop()
                bridge.TURN_TIMEOUT=4  # Accelerate the dropped session check only.
                server=asyncio.create_task(bridge.serve(directory,opts))
                await asyncio.sleep(.2)
                tls=ssl.create_default_context(cafile=str(directory/"ca.pem"))
                token_watch=(directory/"watch-token").read_bytes()
                async def watch(version,block=pcm):
                    n=len(turns)
                    reader,writer=await asyncio.open_connection("127.0.0.1",watch_port,ssl=tls)
                    await bridge.send_frame(writer,b"L",version+b"\n"+token_watch+b"\nca"+(b"\ntext" if version==b"3" else b""))
                    frames=[]
                    audio=bytearray()
                    for _ in range(40):
                        k,d=await asyncio.wait_for(bridge.read_frame(reader),12)
                        frames.append(k)
                        if frames.count(b"H")>5:raise RuntimeError("Talk event timeout")
                        if k in (b"E",b"Q"):break
                        if k==b"R":
                            await bridge.send_frame(writer,b"M",block)
                            if block!=pcm:
                                await bridge.send_frame(writer,b"F")
                        elif k==b"H":await bridge.send_frame(writer,b"H")
                        elif k==b"Z":assert d==b"=Hola, Mica!"
                        elif k==b"V":audio.extend(d)
                        elif k==b"D":break
                    print("Frames",b"".join(frames))
                    if block==pcm:
                        assert audio==(pcm*2 if version==b"2" else b"")
                        assert all(kind in frames for kind in (b"R",b"A",b"U",b"D",b"Z"))
                        await bridge.send_frame(writer,b"C")
                    else:
                        assert frames[-1] in (b"E",b"Q") and b"V" not in frames
                        if frames[-1]==b"E":assert d in (b"O",b"T",b"G")
                    await asyncio.wait_for(reader.read(),7)
                    writer.close()
                    await writer.wait_closed()
                    assert turns[n:]==[block], "Turn was repeated"
                await watch(b"2")
                await watch(b"3",b"\x00\x06"*960)
                await watch(b"3")
                assert "input_audio_buffer.append" in observed
                assert all("coral" in str(item) for item in requests)
                print("Wi-Fi · original voice, explicit outage, text without audio and no replay OK")

                async def post(path,secret,body=b"{}",turn=""):
                    reader,writer=await asyncio.open_connection("127.0.0.1",watch_port,ssl=tls)
                    fmt="octet-stream" if turn else "json"
                    meta=f"X-Mica-Turn: {turn}\r\nX-Mica-Language: ca\r\n" if turn else ""
                    head=(f"POST /pocket/v1/{path} HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer {secret}\r\n"
                          f"Content-Type: application/{fmt}\r\nContent-Length: {len(body)}\r\n{meta}\r\n")
                    writer.write(head.encode()+body)
                    await writer.drain()
                    reply=await asyncio.wait_for(reader.read(),50)
                    writer.close()
                    await writer.wait_closed()
                    h,b=reply.split(b"\r\n\r\n",1)
                    return int(h.split()[1]),json.loads(b)
                invite=pocket_link.issue(directory,{"engine":"talk","host":"127.0.0.1","port":watch_port,"session":opts.session},bridge.write_secret)
                code,item=await post("activate",invite["invite"])
                assert code==200 and item["engine"]=="talk"
                key=item["token"]
                assert (await post("ask",key))[0]==404
                for mode in ("text","voice"):
                    tag=secrets.token_hex(16)+":"+mode
                    question=b"\x21\x01"*1920
                    code,item=await post("realtime",key,question,tag)
                    assert code==200 and item["question"]=="Bon dia!" and item["answer"]=="Hola, Mica!",(code,item.get("answer"))
                    assert base64.b64decode(item["audio"])==(b"\x21\x01"*1280 if mode=="voice" else b"")
                    assert not item["clipped"]
                    assert (await post("realtime",key,question,tag))[0]==409
                pocket_link.revoke(directory)
                assert (await post("realtime",key,question,tag))[0]==401
                assert len(turns)==5
                print("Pocket · PTT relay, provider voice, text-only frames, revocation and no duplicates OK")
                if web:await browser_turns(cli,opts.gateway_url,token)
                if clients:
                    server.cancel()
                    await asyncio.gather(server,return_exceptions=True)
                    for client in clients:
                        await native_turns(directory,opts,client,binary)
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
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument("--native",action="append",default=[],choices=["apple","android-ble"])
    args.add_argument("--binary",type=Path)
    args.add_argument("--web",action="store_true",help="exercise Mica Web with Chromium and a fake microphone")
    opt=args.parse_args()
    with tempfile.TemporaryDirectory(prefix="mica-lab-") as folder:asyncio.run(run(Path(folder),opt.native,opt.binary,opt.web))
