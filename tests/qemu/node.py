#!/usr/bin/env python3
"""Exercise the same OpenClaw node via paired GATT, direct WSS and reboot.
Only disposable flash, loopback WebSockets, and a throwaway test CA are used.
"""
import asyncio
import base64
import contextlib
import hashlib
import io
import json
import re
import secrets
import ssl
import struct
import subprocess
import tempfile
import time
import wave
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
from websockets.asyncio.server import serve
from websockets.asyncio.client import connect
from websockets.exceptions import ConnectionClosed
from smoke import Machine, QEMU, ROOT, image
from online import authority, new_authority

ORIGIN = "wss://127.0.0.1:8123/"
QUESTION = "node-fixture"
ANSWER = "node-ok"
SESSION = "agent:main:mica"


def encode(obj):
    return json.dumps(obj, separators=(",", ":"), ensure_ascii=False)


def decode(raw):
    return base64.urlsafe_b64decode(raw + "===")


class Gateway:
    def __init__(self):
        self.code = secrets.token_urlsafe(32)
        self.tokens = {role: secrets.token_urlsafe(32) for role in ("node", "operator")}
        self.id = None
        self.roles, self.turns, self.errors = [], set(), []
        self.session = SESSION
        self.live = set()
        self.pending_chat = False
        self.reject_chat = False
        self.recovery_code = None
        self.require_audio = True
        self.transcripts, self.spoken = 0, 0
        self.notes, self.realtime = 0, 0

    async def talk(self, ws, request, samples):
        async def event(kind, **kwargs):
            payload = dict(type=kind, transcriptionSessionId="fixture-1", **kwargs)
            await ws.send(encode(dict(type="event", event="talk.event", payload=payload)))
        method, params = request["method"], request["params"]
        response = dict(type="res",id=request["id"],ok=True,payload={})
        if params.get("mode")=="realtime" or params.get("sessionId")=="live-1":
            async def live(kind, relay="events-1", **kwargs):
                payload = dict(type=kind, relaySessionId=relay, **kwargs)
                await ws.send(encode(dict(type="event",event="talk.event",payload=payload)))
            if method=="talk.session.create":
                assert params==dict(mode="realtime",transport="gateway-relay",brain="agent-consult",sessionKey=SESSION,language="ca")
                samples.clear()
                await live("ready")
                response["payload"]=dict(sessionId="live-1",relaySessionId="events-1",
                    audio=dict(inputEncoding="pcm16",inputSampleRateHz=24000,outputEncoding="pcm16",outputSampleRateHz=24000))
            elif method=="talk.session.appendAudio":
                chunk=base64.b64decode(params["audioBase64"],validate=True)
                assert 0<len(chunk)<=12000 and not len(chunk)%2
                samples.extend(chunk)
                if len(samples)>=57600 and not any(samples[-57600:]):
                    assert 12000<=len(samples)-57600<=720000 and len(set(samples))>5
                    self.realtime+=1
                    await live("error",relay="someone-else")
                    await live("clear")
                    await live("transcript",role="user",text="do-not-resend",final=True)
                    await live("transcript",role="assistant",text=ANSWER,final=True)
                    await live("audio",audioBase64=base64.b64encode(b"\x34\x12"*9600).decode())
                    await live("mark",markName="played")
                    await live("audioDone")
            elif method=="talk.session.acknowledgeMark":
                assert params["markName"]=="played"
            else:
                assert method=="talk.session.close"
            await ws.send(encode(response))
            return
        if method=="talk.session.create":
            assert params==dict(mode="transcription",transport="gateway-relay",brain="none",sessionKey=SESSION,language="ca")
            samples.clear()
            await event("ready")
            response["payload"]=dict(sessionId="talk-1",transcriptionSessionId="fixture-1",
                audio=dict(inputEncoding="g711_ulaw",inputSampleRateHz=8000))
        elif method=="talk.session.appendAudio":
            assert params["sessionId"]=="talk-1"
            chunk=base64.b64decode(params["audioBase64"],validate=True)
            assert 0<len(chunk)<=6000
            samples.extend(chunk)
        elif method=="talk.session.close":
            assert params["sessionId"]=="talk-1"
            if params.get("discard"):
                assert not samples
                await event("close",reason="completed")
                await ws.send(encode(response))
                return
            assert 2000<=len(samples)<=120000 and len(set(samples))>5
            self.transcripts+=1
            await event("transcript",text="partial",final=False)
            await event("transcript",text=QUESTION,final=True)
            await event("close",reason="completed")
        else:
            assert method=="talk.speak" and params==dict(text=ANSWER)
            self.spoken+=1
            silence=subprocess.check_output(["ffmpeg","-v","error","-f","lavfi","-i",
                "anullsrc=r=24000:cl=mono","-t","0.68","-codec:a","libmp3lame","-b:a","64k","-f","mp3","pipe:1"])
            response["payload"]=dict(mimeType="audio/mpeg",audioBase64=base64.b64encode(silence).decode())
        await ws.send(encode(response))

    def verify(self, req, challenge):
        assert req["id"] == req["method"] == "connect"
        p = req["params"]
        client, device, auth, role = (p[k] for k in ("client", "device", "auth", "role"))
        assert p["minProtocol"] <= 4 <= p["maxProtocol"]
        assert p["scopes"] == ([] if role == "node" else ["operator.read", "operator.write"])
        assert p["commands"] == (["device.info"] if role == "node" else [])
        assert ("tool-events" in p["caps"]) == (role=="operator")
        assert client["platform"] == client["deviceFamily"] == "esp32"
        assert client["mode"] == ("node" if role == "node" else "cli")
        assert client["id"] == ("node-host" if role == "node" else "gateway-client")
        # A fresh, reviewed offer after an interrupted role upgrade still
        # has to prove possession of the very same device key below.
        if role=="node" and self.recovery_code and auth=={"bootstrapToken":self.recovery_code}:
            assert self.id and "node" in self.roles and "operator" not in self.roles
            self.code,self.recovery_code=self.recovery_code,None
            self.roles.clear()
        expected = {"deviceToken": self.tokens[role]} if role in self.roles else {"bootstrapToken": self.code}
        assert auth == expected, "wrong grant for this role"
        key = decode(device["publicKey"])
        did = hashlib.sha256(key).hexdigest()
        assert did == device["id"] and (self.id is None or did == self.id)
        assert device["nonce"] == challenge["nonce"] and device["signedAt"] == challenge["ts"]
        message = "|".join(["v3", did, client["id"], client["mode"], role, ",".join(p["scopes"]),
                            str(device["signedAt"]), next(iter(auth.values())), device["nonce"], "esp32", "esp32"])
        Ed25519PublicKey.from_public_bytes(key).verify(decode(device["signature"]), message.encode())
        self.id = did
        self.roles.append(role)
        return role

    async def handle(self, ws):
        role = None
        try:
            challenge = {"nonce": secrets.token_hex(18), "ts": int(time.time()*1000)}
            await ws.send(encode(dict(type="event", event="connect.challenge", payload=challenge)))
            req = json.loads(await ws.recv())
            role = self.verify(req, challenge)
            if role == "operator" and self.pending_chat:
                # This relay requires a separate role upgrade after the node
                # was approved. No second grant or new identity is issued yet.
                self.pending_chat = False
                self.roles.pop()
                await ws.send(encode(dict(type="res",id="connect",ok=False,error={
                    "code":"NOT_PAIRED","details":{"code":"PAIRING_REQUIRED","reason":"role-upgrade",
                    "requestId":"b03364a2-7878-450b-917a-773ddf2d6470"}})))
                await ws.wait_closed()
                return
            if role == "operator" and self.reject_chat:
                # The owner approved the upgrade but the code no longer
                # works. The first grant is still valid for the node alone.
                self.reject_chat=False
                self.roles.pop()
                await ws.send(encode(dict(type="res",id="connect",ok=False,error={
                    "code":"INVALID_REQUEST","details":{"code":"AUTH_BOOTSTRAP_TOKEN_INVALID"}})))
                await ws.wait_closed()
                return
            self.live.add(ws)
            if role=="node":
                await ws.send(encode(dict(type="event",event="voicewake.changed",payload={})))
            auth = dict(role=role, deviceToken=self.tokens[role], scopes=req["params"]["scopes"])
            # Typical hellos contain a large snapshot. Test a multi-record
            # TLS read and WebSocket continuation in the ESP-IDF transport.
            reply = encode(dict(type="res", id="connect", ok=True, payload={
                "type":"hello-ok", "protocol":4, "auth":auth, "snapshot":{"padding":"x"*31124}}))
            await ws.send([reply[:9100], reply[9100:]])
            samples=bytearray()
            async for line in ws:
                request = json.loads(line)
                if request["method"] == "node.invoke.result":
                    assert role == "node" and request["params"]["nodeId"] == self.id
                    continue
                if request["method"].startswith("talk."):
                    assert role=="operator"
                    await self.talk(ws,request,samples)
                    continue
                if request["method"]=="agents.list":
                    assert role=="operator" and not request["params"]
                    await ws.send(encode(dict(type="res",id=request["id"],ok=True,payload=dict(
                        agents=[{"id":"main"},{"id":"pocket_lab_gala"},{"id":"bad/agent"}]))))
                    self.session="agent:pocket_lab_gala:mica"
                    continue
                assert request["method"] == "chat.send" and role == "operator"
                params = request["params"]
                assert params["deliver"] is False
                if "attachments" in params:
                    assert "[[q]]" in params["message"] and "[[/q]]" in params["message"]
                    assert "Català (ca) / Castellano (es)" in params["message"] and "sense traduir" in params["message"]
                    assert "language" not in params
                    item,=params["attachments"]
                    raw=base64.b64decode(item.pop("content"),validate=True)
                    assert item==dict(type="file",mimeType="audio/wav",fileName="mica.wav")
                    with wave.open(io.BytesIO(raw)) as sound:
                        assert sound.getparams()[:3]==(1,2,16000)
                        assert 4000<=sound.getnframes()<=240000
                        assert len(set(sound.readframes(sound.getnframes())))>5
                    self.notes+=1
                else:
                    assert params["message"] == QUESTION
                assert params["sessionKey"] == self.session
                run = params["idempotencyKey"]
                assert run not in self.turns
                self.turns.add(run)
                await ws.send(encode(dict(type="res", id=request["id"], ok=True, payload=dict(runId=run))))
                for phase in ("preparing_workspace","preparing_context","private","starting_model"):
                    body=dict(sessionKey=self.session,runId=run,state="status",phase=phase)
                    await ws.send(encode(dict(type="event",event="chat",payload=body)))
                for key,rid,tool,phase in ((self.session,"unrelated","exec","start"),
                        ("elsewhere",run,"exec","start"),(self.session,run,"web_search","start"),
                        (self.session,run,"web_search","result")):
                    body=dict(sessionKey=key,runId=rid,stream="tool",data=dict(name=tool,phase=phase,
                        toolCallId="task-1",args={"private":"internal"},result="private"))
                    await ws.send(encode(dict(type="event",event="agent",payload=body)))
                    if tool=="web_search" and phase=="start" and getattr(self,"hold_step",None):
                        await asyncio.wait_for(self.hold_step.wait(),20)
                for key, rid in ((SESSION if self.session!=SESSION else "elsewhere",run),
                                 (self.session,"unrelated"),(self.session,run)):
                    answer = ANSWER if key == self.session and run == rid else "wrong"
                    body = dict(sessionKey=key,runId=rid,state="final",message=dict(role="assistant",
                        content=[dict(type="thinking", text="private"),dict(type="text",text=answer)]))
                    await ws.send(encode(dict(type="event",event="chat",payload=body)))
                if self.session=="agent:pocket_lab_gala:mica":self.session=SESSION
        except ConnectionClosed:
            pass
        except Exception as exc:
            self.errors.append(exc)
            raise
        finally:
            self.live.discard(ws)


class Guest:
    def __init__(self, port):
        self.port = port
        self.ready = asyncio.Event()
        self.status = asyncio.Queue()
        self.acks = asyncio.Queue()
        self.frames = asyncio.Queue()
        self.lock = asyncio.Lock()
        self.streams = {}
        self.writer = None

    async def forward(self, index, reader, writer):
        try:
            while data := await reader.read(166):
                if self.streams.get(index) != writer:
                    return
                self.writer.write(b"T"+index+data.hex().encode()+b"\n")
                await self.writer.drain()
        except (ConnectionError, asyncio.IncompleteReadError):
            pass
        finally:
            if self.streams.get(index)==writer and not self.writer.is_closing():
                with contextlib.suppress(ConnectionError):
                    self.writer.write(b"E"+index+b"\n")
                    await self.writer.drain()

    async def connect(self, reader, writer):
        self.writer = writer
        downstream = []
        try:
            while line := await reader.readline():
                line = line.strip()
                if line==b"READY":
                    self.ready.set()
                elif line.startswith(b"A"):
                    await self.acks.put(int(line[1:]))
                elif line.startswith(b"R"):
                    await self.status.put(line[1:].decode().split())
                elif line.startswith(b"N"):
                    await self.frames.put(bytes.fromhex(line[1:].decode()))
                elif line.startswith(b"O"):
                    target, sender = await asyncio.open_connection("127.0.0.1", self.port)
                    self.streams[line[1:]]=sender
                    downstream.append(asyncio.create_task(self.forward(line[1:], target, sender)))
                elif line.startswith(b"E"):
                    self.streams.pop(line[1:]).close()
                elif line.startswith(b"T"):
                    remote = self.streams[line[1:2]]
                    remote.write(bytes.fromhex(line[2:].decode()))
                    await remote.drain()
                else:
                    raise ValueError("Unexpected UART packet")
        except ConnectionError:
            pass
        finally:
            for task in downstream:
                task.cancel()
            await asyncio.gather(*downstream,return_exceptions=True)
            for sock in self.streams.values():
                sock.close()
            writer.close()

    async def command(self, data, expected=0):
        async with self.lock:
            self.writer.write(data.encode()+b"\n")
            await self.writer.drain()
            value = await asyncio.wait_for(self.acks.get(), 6)
            assert value==expected, (data[:4] if not data.startswith("W") else "GATT",value)

    async def watch(self, predicate, timeout=35, command="status"):
        end=time.monotonic()+timeout
        last=None
        while time.monotonic()<end:
            await self.command(command)
            row=await asyncio.wait_for(self.status.get(),3)
            if last!=row:
                print("watch phase, BLE, chat, busy, reply, Wi-Fi, voice, ID" if command=="status" else command,*row,flush=True)
                last=row
            if predicate(row):
                return row
            await asyncio.sleep(.2)
        raise TimeoutError(last)

    async def send(self, **packet):
        data=encode(packet).encode()
        for i in range(0,len(data),170):
            flags=(128 if i+170>=len(data) else 0)|(i//170)
            await self.command("W"+(bytes((35,flags))+data[i:i+170]).hex())

    async def receive(self, op, predicate=lambda _:True):
        data=b""
        async with asyncio.timeout(16):
            while True:
                block=await self.frames.get()
                if block[0]!=35:
                    continue
                if block[1]&127==0:
                    data=b""
                assert block[1]&127==len(data)//170
                data+=block[2:]
                if block[1]&128:
                    msg=json.loads(data)
                    if msg["op"]==op and predicate(msg):
                        return msg

async def pocket_audio(guest,mode,duplex=False,*,cold=False):
    """Exercise the real BLE worker, first without a DAC, then in duplex."""
    # On a cold reconnect Pocket may not have received the watch version.
    # A ready link already sent its gate and needs no extra announcement.
    if not cold:await guest.command("W"+b"v1".hex())
    announced=False
    await guest.command("voice-duplex" if duplex else "voice-press")
    sound=[]
    count=0
    async with asyncio.timeout(12):
        while True:
            frame=await guest.frames.get()
            if frame[:1]==b"#":continue
            if frame[:1]==b"B":
                assert re.fullmatch(b"Bca"+mode,frame),frame
            elif frame[:1]==b"V":
                assert len(frame)==165 and frame[1]==count%256 and len(set(frame[5:]))>3
                count+=1
                if duplex and count<=7:sound.append(b"P"+frame[1:])
                if count==22:await guest.command("voice-release")
            elif frame.startswith(b"S3"):
                assert cold and not announced and count>=22
                assert re.fullmatch(rb"S3[1-9]\d{0,9}\.\d{1,10}",frame),frame
                announced=True
            elif frame==b"F":
                assert count>=22 and announced==cold
                break
            else:raise AssertionError(frame[:1])
    if b"/" in mode:
        for frame in ("q+Què ", "q.tal?", "Z=node-ok"):
            await guest.command("W"+frame.encode().hex())
        # Don't send D yet. The transcription and answer must already be
        # readable on the selected profile, before audio playback ends.
        await guest.watch(lambda row:row[:2]==["1","2"] and row[7:]==["1","1"],
                          timeout=5,command="history")
        print("MICA CHAT PASS · quoted answer visible before audio end",flush=True)
    await guest.command("W"+b"Anode-ok".hex())
    for data in sound:await guest.command("W"+data.hex())
    await guest.command("W44")
    await asyncio.sleep(.5)
    await guest.command("voice-finished")
    print("MICA POCKET AUDIO PASS · capture, ADPCM, release and reply",count,"duplex" if duplex else "no DAC",flush=True)


async def pocket(guest, gateway, root, port, first=True):
    await guest.command("bond")
    if first:
        await guest.command("W"+b"Sl12".hex())
        await guest.command("is-speech-12")
        await guest.send(op="pair",url=ORIGIN,code=gateway.code,ttl=360000)
        await guest.receive("state",lambda m:m["phase"]=="review")
        await guest.watch(lambda row:row[0]=="1" and row[-1]=="visible")
        await guest.command("decline")
        await guest.receive("cancelled")
        await guest.watch(lambda row:row[0]=="0")
        assert not gateway.roles
        await guest.send(op="pair",url=ORIGIN,code=gateway.code,ttl=360000)
        await guest.receive("state",lambda m:m["phase"]=="review")
        await guest.watch(lambda row:row[0]=="1" and row[-1]=="visible")
        assert not gateway.roles
        await guest.command("allow")
    else:
        await guest.send(op="info")
        state=await guest.receive("state",lambda m:m["route"]=="pocket")
        assert state["id"]==gateway.id
        await guest.send(op="route",url=ORIGIN,id=gateway.id)
    state=await guest.receive("state",lambda m:m["ticket"]>0)
    ticket=state["ticket"]
    context=ssl.create_default_context(cafile=root/"ca.pem")
    sockets=[]
    try:
        for i in range(2):
            ws=await connect(f"wss://127.0.0.1:{port}/",ssl=context,compression=None,proxy=None)
            sockets.append(ws)
            challenge=json.loads(await ws.recv())["payload"]
            await guest.send(op="sign",ticket=ticket,rid=10+i,chat=bool(i),**challenge)
            frame=await guest.receive("signed")
            assert frame["ticket"]==ticket and frame["rid"]==10+i
            assert frame["request"]["params"]["device"]["id"]==state["id"]
            await ws.send(encode(frame["request"]))
            hello=json.loads(await ws.recv())
            if hello.get("event")=="voicewake.changed":
                hello=json.loads(await ws.recv())
            assert hello.get("ok"), hello.get("error",{}).get("code")
            auth=hello["payload"]["auth"]
            await guest.send(op="grant",ticket=ticket,chat=bool(i),rid=10+i,auth=auth)
            ok=await guest.receive("accepted")
            assert ok["chat"]==bool(i)
        await guest.watch(lambda row:row[:3]==["6","1","1"])
        session=SESSION
        if first:
            await guest.command("voice-stall")
            async with asyncio.timeout(3):
                while True:
                    frame=await guest.frames.get()
                    if frame[:1]!=b"#":
                        assert frame==b"Xvoice",frame[:1]
                        break
            print("MICA POCKET AUDIO PASS · RX startup timeout released the microphone",flush=True)
            await pocket_audio(guest,b"T",cold=True)
            await pocket_audio(guest,b"",True)
        else:
            await guest.send(op="voice",ticket=ticket,id=gateway.id,url=ORIGIN,previous="0",mode=4)
            assert (await guest.receive("state"))["voice"]==0
            await guest.send(op="voice",ticket=ticket,id=gateway.id,url=ORIGIN,previous=0,mode=1)
            state=await guest.receive("state",lambda m:m["voice"]==1)
            assert state["ticket"]==ticket
            # A stale confirmation cannot overwrite a more recent selection.
            await guest.send(op="voice",ticket=ticket,id=gateway.id,url=ORIGIN,previous=0,mode=4)
            assert (await guest.receive("state"))["voice"]==1
            await pocket_audio(guest,b"T1")
            if getattr(gateway,"profiles_test",False):
                assert ok["agents"]==dict(a="main",b="",c="",provider=0,alternate=0,current=0,revision=1)
                targets=dict(op="agents",ticket=ticket,id=gateway.id,url=ORIGIN,a="main",b="gala",
                             c="nova",provider=0,alternate=0,current=1,previous=1)
                await guest.send(**{**targets,"c":"gala"})
                assert (await guest.receive("state"))["agents"]==ok["agents"]
                await guest.send(**{**targets,"b":"wrong:agent"})
                assert (await guest.receive("state"))["agents"]==ok["agents"]
                await guest.send(**targets)
                changed=(await guest.receive("state",lambda m:m["agents"]["revision"]==2))["agents"]
                assert changed==dict(a="main",b="gala",c="nova",provider=0,alternate=0,current=1,revision=2)
                await guest.send(**{**targets,"current":0})
                assert (await guest.receive("state"))["agents"]==changed
                await guest.command("history-on")
                await pocket_audio(guest,b"T1/1/2")
                session=gateway.session="agent:gala:mica"
        await guest.command("ask")
        ask=await guest.receive("ask")
        assert ask["text"]==QUESTION
        await guest.send(op="step",ticket=ticket,rid=ask["rid"],task=2)
        await guest.watch(lambda row:row[1:]==["1","2"],command="activity")
        await guest.send(op="step",ticket=ticket,rid=ask["rid"]+1,task=6)
        await guest.send(op="step",ticket=ticket,rid=ask["rid"],task=254)
        await guest.watch(lambda row:row[1:]==["1","2"],command="activity")
        run=secrets.token_hex(16)
        await ws.send(encode(dict(type="req",id="ask",method="chat.send",
            params=dict(sessionKey=session,message=QUESTION,deliver=False,idempotencyKey=run))))
        while True:
            msg=json.loads(await asyncio.wait_for(ws.recv(),8))
            p=msg.get("payload",{})
            if msg.get("event")=="chat" and p.get("runId")==run and p.get("sessionKey")==session and p["state"]=="final":
                break
        answer=next(item["text"] for item in p["message"]["content"] if item.get("type")=="text")
        assert answer==ANSWER
        await guest.send(op="reply",ticket=ticket,rid=ask["rid"],text=answer)
        await guest.watch(lambda row:row[3:5]==["0","1"])
        await guest.command("answer")
        if session!=SESSION:
            assert ask["revision"]==2
            await guest.watch(lambda row:row==["1","2","1","0","0","0","2","2","1"],command="history")
    finally:
        await guest.command("drop")
        for ws in sockets:await ws.close()


async def direct(guest,gateway):
    row=await guest.watch(lambda row:row[:3]==["6","0","1"] and row[5]=="1",44)
    assert row[-1]==gateway.id[:8]
    check=getattr(gateway,"profiles_test",False)
    if check:gateway.hold_step=asyncio.Event()
    await guest.command("ask")
    if check:
        try:await guest.watch(lambda r:r[1:]==["1","2"],timeout=18,command="activity")
        finally:gateway.hold_step.set()
        gateway.hold_step=None
    await guest.watch(lambda row:row[3:5]==["0","1"])
    await guest.command("answer")
    if check:await guest.watch(lambda r:r[1:]==["0","255"],command="activity")


async def dictate(guest,gateway):
    before=len(gateway.turns)
    previous=gateway.transcripts
    await guest.command("voice")
    await guest.watch(lambda row:row[6]=="1" and row[3]=="1")
    await asyncio.sleep(1.05)
    await guest.command("release")
    seen=set()
    def done(row):
        seen.add(row[6])
        return row[3]=="0"
    row=await guest.watch(done,75)
    assert row[4]=="1" and row[6] in ("0","9"), row
    await guest.command("answer")
    assert len(gateway.turns)==before+1
    if gateway.require_audio:
        assert gateway.transcripts==previous+1 and gateway.spoken==1 and "5" in seen, seen
    # Cancelling before release must not send a clip or duplicate a turn.
    await guest.command("silent")
    await guest.watch(lambda row:row[6]=="1")
    await guest.command("cancel")
    await guest.watch(lambda row:row[6]=="10" and row[3]=="0")
    assert len(gateway.turns)==before+1


async def alternatives(guest,gateway):
    before=len(gateway.turns)
    notes,live,transcripts,spoken=gateway.notes,gateway.realtime,gateway.transcripts,gateway.spoken
    await guest.command("is-mode-1")
    for mode in (1,4,3):
        if mode!=1:
            await guest.command("mode-"+str(mode))
            await asyncio.sleep(.4)
            await guest.command("is-mode-"+str(mode))
        await guest.command("voice")
        if mode==3:
            await guest.watch(lambda row:row[6]=="11" and row[3]=="0")
            await guest.command("release")
            break
        await guest.watch(lambda row:row[6]=="1" and row[3]=="1")
        await asyncio.sleep(1.05)
        await guest.command("release")
        row=await guest.watch(lambda row:row[3]=="0",75)
        assert row[4]=="1" and row[6] in ("0","9"), row
        await guest.command("answer")
    assert gateway.notes==notes+1 and gateway.realtime==live+1
    assert gateway.transcripts==transcripts and gateway.spoken==spoken and len(gateway.turns)==before+1
    await guest.command("mode-2")
    await asyncio.sleep(.4)
    await guest.command("is-mode-2")
    print("MICA VOICE PASS · persisted file mode, one WAV, Realtime and no Android audio upload",flush=True)


async def diagnostics(guest):
    """The node captured voice without the phone. Retrieve it after bonding."""
    await guest.command("bond")
    stream=cursor=0
    rows=[]
    async def page(nonce):
        packet=struct.pack("<BBIII",37,1,nonce,stream,cursor)
        await guest.command("W"+packet.hex())
        async with asyncio.timeout(7):
            while True:
                data=await guest.frames.get()
                if data.startswith(packet[:6]):
                    return data
    for nonce in range(1,21):
        data=await page(nonce)
        current,when,start,flags,count=struct.unpack_from("<IIIBB",data,6)
        assert current and (not stream or stream==current) and start==cursor
        assert flags in (1,3) and count<=12 and len(data)==60+9*count
        beta=int(re.search(r"^BETA = (\d+)$",(ROOT/"tools/pocket_ota.py").read_text(),re.M)[1])
        assert data[20] in (0,beta) and data[24]==0
        for at,kind,value in struct.iter_unpack("<IBi",data[60:]):
            assert (when-at)&0xffffffff<600000 and 1<=kind<=67
            rows.append((kind,value))
        stream=current
        cursor+=count
        if flags==1:break
    else:
        raise AssertionError("Diagnostic paging did not converge")
    assert rows[0]==(1,1) and (3,0) not in rows  # switch persisted, prior RAM did not
    assert (25,1) in rows and (35,1) in rows and (35,2) in rows
    assert any(k==27 and v>0 for k,v in rows) and any(k==30 and v>0 for k,v in rows)
    await guest.command("diag-stop")
    disabled=await page(999)
    assert len(disabled)==20 and not any(disabled[6:])
    print("MICA DIAGNOSTIC QEMU PASS · cold boot, offline voice, numeric levels, paging, erase",flush=True)


async def run(root,gateway=None,mobile=pocket):
    if gateway is None:
        gateway=Gateway()
        gateway.profiles_test=mobile is pocket
    new_authority(root,"127.0.0.1")
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(root/"server.pem",root/"server-key.pem")
    ca=authority((root/"ca.pem").read_bytes())
    folder=QEMU/"test-firmware"
    path=root/"node.bin"
    image(path,folder)
    with path.open("r+b") as f:
        f.seek(0x910000)
        f.write(b"MICANOD1"+struct.pack("<I",int(time.time())))
        f.seek(0x910000+2048)
        f.write(struct.pack("<I",len(ca))+ca)
    async with serve(gateway.handle,"127.0.0.1",0,ssl=ctx,compression=None,ping_interval=None) as server:
        port=server.sockets[0].getsockname()[1]
        for i in range(2):
            guest=Guest(port)
            serial=root/f"node{i}.sock"
            async with await asyncio.start_unix_server(guest.connect,serial):
                with Machine(path,folder,uart1=serial) as vm:
                    try:
                        await asyncio.wait_for(guest.ready.wait(),35)
                        if not i:
                            await guest.command("diag-start")
                            await mobile(guest,gateway,root,port,True)
                            await direct(guest,gateway)
                            await mobile(guest,gateway,root,port,False)
                            # Drop power only after reconnection, so a partially
                            # torn down TLS handshake cannot hide a test issue.
                            await guest.watch(lambda row:row[:3]==["6","0","1"] and row[5]=="1")
                        else:
                            await guest.command("is-speech-12")
                            print("MICA SPEECH PASS · ca + es saved across cold boot",flush=True)
                            if getattr(gateway,"profiles_test",False):
                                await guest.watch(lambda row:row==["1","2","1","0","0","0","2","2","1"],command="history")
                            await direct(guest,gateway)
                            if getattr(gateway,"profiles_test",False):
                                await guest.command("agent-2")
                                await guest.watch(lambda row:row[:2]==["2","3"],command="history")
                                gateway.session="agent:nova:mica"
                                await direct(guest,gateway)
                                await guest.command("agent-0")
                                await guest.watch(lambda row:row[:2]==["0","4"] and row[6:]==["2","3","1"],command="history")
                                gateway.session=SESSION
                                await guest.command("history-off")
                                await guest.watch(lambda row:row[2:5]==["0","0","0"],command="history")
                                print("MICA CHAT PASS · profile, GATT quote, local retention, cold boot, direct Wi-Fi and switch",flush=True)
                            await alternatives(guest,gateway)
                            await dictate(guest,gateway)
                            await guest.command("forget")
                            await guest.watch(lambda r:r[0]=="0")
                            await diagnostics(guest)
                        assert not gateway.errors, gateway.errors
                        trace=vm.trace()
                        assert all(x not in trace for x in [gateway.code, *gateway.tokens.values(),QUESTION,ANSWER])
                        assert not any(x in trace for x in ["MICA FAIL","panic'ed","Guru Meditation"])
                    except BaseException:
                        safe=vm.trace()[-1200:]
                        for x in [gateway.code,*gateway.tokens.values()]:
                            safe=safe.replace(x,"<redacted>")
                        print(safe,flush=True)
                        raise
    assert len(gateway.turns)==5+gateway.notes+int(getattr(gateway,"profiles_test",False)), len(gateway.turns)
    print("MICA NODE PASS · one identity, two roles, authenticated GATT, direct TLS, failback, cold boot, voice and unlink")


if __name__=="__main__":
    if not __debug__:raise SystemExit("Run with assertions enabled")
    with tempfile.TemporaryDirectory(prefix="mica-node-",dir="/tmp") as work:
        asyncio.run(run(Path(work)))
