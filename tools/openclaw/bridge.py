#!/usr/bin/env python3
"""micaOS local voice bridge. Use TLS to connect a watch to OpenClaw or a private speech pipeline."""

import argparse
import asyncio
from asyncio import TimeoutError
import base64
import contextlib
import datetime as dt
import hashlib
import hmac
import ipaddress
import json
import os
import re
import secrets
import ssl
import struct
import sys
import tempfile
import time
import uuid
from getpass import getpass
from pathlib import Path
from urllib.parse import urlsplit

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, ed25519
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID
from websockets.asyncio.client import connect
from websockets.exceptions import WebSocketException
import pocket_link
import realtime
from realtime import BridgeError
from assistant import plain

RATE = 24000
MAX_FRAME = 2048
AUDIO_BYTES = 1920  # 40 ms of signed 16-bit mono PCM
# OpenClaw v4 gates talk.event delivery on the read scope even after
# talk.session.create succeeds. The watch itself never receives these scopes.
SCOPES = ["operator.talk", "operator.read"]
AGENT_SCOPES = ["operator.write", "operator.read"]
TLS_PROTOCOL = b"2"
TURN_TIMEOUT = 28



def write_secret(path, data):
    fd, filename = tempfile.mkstemp(prefix=path.name + ".", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
        os.replace(filename, path)
    finally:
        with contextlib.suppress(FileNotFoundError):
            os.unlink(filename)


def private_pem(key):
    return key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                             serialization.NoEncryption())


def cert_pem(cert):
    return cert.public_bytes(serialization.Encoding.PEM)


def host_name(host):
    if len(host) > 95 or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9.\-]*", host):
        raise ValueError("Use an IPv4 address or a DNS hostname of up to 95 ASCII characters")
    return host


def tls_dir(state):
    # A previous release intentionally discarded its CA key. Keep that pair
    # untouched until the owner explicitly requests a new trust anchor.
    newer=state/"tls-v2"
    return newer if newer.is_dir() else state


def issue_leaf(path,host,now=None):
    host=host_name(host)
    now=now or dt.datetime.now(dt.timezone.utc)
    ca=x509.load_pem_x509_certificate((path/"ca.pem").read_bytes())
    signing=serialization.load_pem_private_key((path/"ca-key.pem").read_bytes(),None)
    server=serialization.load_pem_private_key((path/"server-key.pem").read_bytes(),None)
    if not ca.public_key()==signing.public_key():
        raise ValueError("Invalid local signing identity")
    try:
        alternative=x509.IPAddress(ipaddress.IPv4Address(host))
    except ValueError:
        alternative=x509.DNSName(host)
    name=x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,host)])
    leaf=(x509.CertificateBuilder().subject_name(name).public_key(server.public_key())
          .issuer_name(ca.subject).serial_number(x509.random_serial_number())
          .not_valid_before(now-dt.timedelta(days=1)).not_valid_after(now+dt.timedelta(days=89))
          .add_extension(x509.BasicConstraints(ca=False,path_length=None),critical=True)
          .add_extension(x509.SubjectKeyIdentifier.from_public_key(server.public_key()),critical=False)
          .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(signing.public_key()),critical=False)
          .add_extension(x509.SubjectAlternativeName([alternative]),critical=False)
          .add_extension(x509.KeyUsage(True,False,False,False,False,False,False,False,False),critical=True)
          .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]),critical=False)
          .sign(signing,hashes.SHA256()))
    write_secret(path/"server.pem",cert_pem(leaf))


def new_authority(directory,host):
    ca_key=ec.generate_private_key(ec.SECP256R1())
    name=x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,"micaOS local CA")])
    now=dt.datetime.now(dt.timezone.utc)
    ca=(x509.CertificateBuilder().subject_name(name).public_key(ca_key.public_key())
        .issuer_name(name).serial_number(x509.random_serial_number())
        .not_valid_before(now-dt.timedelta(days=2)).not_valid_after(now+dt.timedelta(days=7304))
        .add_extension(x509.BasicConstraints(ca=True,path_length=0),critical=True)
        .add_extension(x509.SubjectKeyIdentifier.from_public_key(ca_key.public_key()),critical=False)
        .add_extension(x509.KeyUsage(False,False,False,False,False,True,True,False,False),critical=True)
        .sign(ca_key,hashes.SHA256()))
    write_secret(directory/"ca.pem",cert_pem(ca))
    write_secret(directory/"ca-key.pem",private_pem(ca_key))
    write_secret(directory/"server-key.pem",private_pem(ec.generate_private_key(ec.SECP256R1())))
    issue_leaf(directory,host,now)


def upgrade_authority(state):
    if (tls_dir(state)/"ca-key.pem").exists() or not (state/"ca.pem").exists():
        raise ValueError("Aquest perfil ja utilitza certificats renovables.")
    host=host_name((state/"host").read_text().strip())
    with tempfile.TemporaryDirectory(dir=state) as tmp:
        path=Path(tmp)/"authority"
        path.mkdir(mode=0o700)
        new_authority(path,host)
        path.rename(state/"tls-v2")
    pocket_link.revoke(state)


def renew_if_due(state,now=None):
    path=tls_dir(state)
    if not (path/"ca-key.pem").is_file():
        return False
    now=now or dt.datetime.now(dt.timezone.utc)
    leaf=x509.load_pem_x509_certificate((path/"server.pem").read_bytes())
    if now<leaf.not_valid_before_utc or leaf.not_valid_after_utc-now<=dt.timedelta(days=30):
        issue_leaf(path,(state/"host").read_text().strip(),now)
        return True
    return False


def initialize(state, host):
    host = host_name(host)
    for name in ("device.pem","ca.pem","ca-key.pem","server.pem","server-key.pem","watch-token","host","tls-v2"):
        if (state/name).exists():
            raise ValueError(f"{state} already contains bridge settings")
    state.mkdir(parents=True, mode=0o700, exist_ok=True)
    new_authority(state,host)
    write_secret(state / "device.pem", private_pem(ed25519.Ed25519PrivateKey.generate()))
    write_secret(state / "watch-token", secrets.token_urlsafe(32).encode("ascii"))
    write_secret(state / "host", host.encode("ascii"))
    print(f"Created micaOS bridge identity for {host} in {state}")


def encode64(data):
    return base64.urlsafe_b64encode(data).decode("ascii").rstrip("=")


def gateway_url(url):
    parsed = urlsplit(url)
    local = parsed.hostname in ("localhost", "127.0.0.1", "::1")
    if (not parsed.hostname or parsed.username is not None or parsed.password is not None or parsed.fragment or parsed.query
            or (parsed.scheme != "wss" and not (local and parsed.scheme == "ws"))):
        raise ValueError("Use wss:// for a remote Gateway or ws:// for a loopback Gateway")
    return url


class Gateway:
    def __init__(self, ws, state, locale, url, agent=False):
        self.agent = agent
        self.scopes = AGENT_SCOPES if agent else SCOPES
        self.submission = None
        self.url = gateway_url(url)
        self.ws = ws
        self.state = state
        self.locale = locale
        self.events = asyncio.Queue(maxsize=256)
        self.requests = {}
        self.next_id = 1
        self.receiver = None
        self.capabilities = []
        self.methods = []

    async def open(self):
        path = self.state / "device-token"
        stored = path.read_text().strip() if path.exists() else ""
        origin = self.state / "gateway-origin"
        purpose = self.state / "gateway-mode"
        wanted = "agent" if self.agent else "talk"
        if stored and (purpose.read_text().strip() if purpose.is_file() else "talk") != wanted:
            raise BridgeError(b"P", "Use a separate --state directory for the OpenClaw agent and Talk")
        if stored and (not origin.is_file() or origin.read_text().strip() != self.url):
            raise BridgeError(b"P", "Different Gateway address. Use a separate --state directory to pair.")
        token = os.environ.get("OPENCLAW_GATEWAY_TOKEN", "").strip()
        if not (stored or token):
            raise BridgeError(b"P", "Set OPENCLAW_GATEWAY_TOKEN for initial pairing")
        key = serialization.load_pem_private_key((self.state / "device.pem").read_bytes(), None)
        public_key = key.public_key().public_bytes(serialization.Encoding.Raw,
                                                  serialization.PublicFormat.Raw)
        device_id = hashlib.sha256(public_key).hexdigest()
        message = json.loads(await asyncio.wait_for(self.ws.recv(), 6))
        if message.get("event") != "connect.challenge":
            raise BridgeError(b"G", "Gateway did not send its signed-device challenge")
        challenge = message["payload"]
        nonce, signed_at = challenge["nonce"], challenge["ts"]
        platform = sys.platform
        auth = {"deviceToken": stored} if stored else {"token": token}
        # A local "backend" uses the shared credential for every connection.
        # This CLI should enroll its own device, including on loopback.
        mode="cli"
        signed = "|".join(("v3", device_id, "gateway-client", mode, "operator",
                           ",".join(self.scopes), str(signed_at), stored or token, nonce,
                           platform, "micaos"))
        await self.ws.send(json.dumps({
            "type": "req", "id": "connect", "method": "connect", "params": {
                "minProtocol": 3, "maxProtocol": 4, "role": "operator", "scopes": self.scopes,
                "client": {"id": "gateway-client", "mode": mode, "version": "0.9.0",
                           "platform": platform, "deviceFamily": "micaos",
                           "displayName": "micaOS voice bridge"},
                "device": {"id": device_id, "publicKey": encode64(public_key),
                           "signature": encode64(key.sign(signed.encode("utf-8"))),
                           "signedAt": signed_at, "nonce": nonce},
                "auth": auth, "locale": self.locale,
            },
        }))
        while True:
            reply = json.loads(await asyncio.wait_for(self.ws.recv(), 6))
            if reply.get("type") == "res" and reply.get("id") == "connect":
                break
        if not reply.get("ok"):
            error = reply.get("error") or {}
            reason = (error.get("details") or {}).get("code") or error.get("code")
            if reason in ("PAIRING_REQUIRED", "NOT_PAIRED", "DEVICE_NOT_PAIRED"):
                raise BridgeError(b"P", f"Approve micaOS voice bridge for device {device_id}")
            raise BridgeError(b"G", f"Gateway rejected micaOS authentication ({reason})")
        hello = reply["payload"]
        if hello.get("type") != "hello-ok":
            raise BridgeError(b"G", "Gateway returned an unsupported handshake")
        approved = (hello.get("auth") or {}).get("deviceToken")
        if approved and approved != stored:
            write_secret(purpose, wanted.encode("ascii"))
            write_secret(origin, self.url.encode("utf-8"))
            write_secret(path, approved.encode("utf-8"))
        features = hello.get("features") or {}
        self.methods = features.get("methods") or []
        self.capabilities = features.get("capabilities") or []
        granted = (hello.get("auth") or {}).get("scopes")
        if isinstance(granted, list) and not set(self.scopes).issubset(granted) and "operator.admin" not in granted:
            raise BridgeError(b"P", "Approve "+" and ".join(self.scopes)+" for this bridge")
        if self.agent:
            if not {"chat.send","chat.abort"}.issubset(self.methods):
                raise BridgeError(b"G","Gateway does not advertise chat.send and chat.abort")
        elif not {"talk.session.create", "talk.session.appendAudio", "talk.session.close"}.issubset(self.methods):
            raise BridgeError(b"G", "Gateway does not advertise Realtime Talk relay methods")
        self.receiver = asyncio.create_task(self.receive())

    async def receive(self):
        try:
            async for raw in self.ws:
                message = json.loads(raw)
                if message.get("type") == "res":
                    request = self.requests.get(message.get("id"))
                    if request and not request.done():
                        request.set_result(message)
                elif self.agent and message.get("event") == "chat":
                    item=message.get("payload")
                    if self.submission and isinstance(item,dict) and item.get("runId")==self.submission:
                        self.events.put_nowait(item)
                elif not self.agent and message.get("event") == "talk.event":
                    self.events.put_nowait(message["payload"])
        finally:
            for request in self.requests.values():
                if not request.done():
                    request.set_exception(BridgeError(b"G", "OpenClaw disconnected the voice bridge"))

    async def rpc(self, method, params, timeout=8):
        request_id = str(self.next_id)
        self.next_id += 1
        request = asyncio.get_running_loop().create_future()
        self.requests[request_id] = request
        try:
            await self.ws.send(json.dumps({"type": "req", "id": request_id, "method": method,
                                           "params": params}))
            response = await asyncio.wait_for(request, timeout)
        finally:
            self.requests.pop(request_id, None)
        if not response.get("ok"):
            error=response.get("error") or {}
            code=error.get("code")
            if method=="talk.catalog" and (error.get("details") or {}).get("reason")=="talk-catalog-warming":
                warming=BridgeError(b"W","Talk catalog is warming up")
                ms=error.get("retryAfterMs")
                if type(ms) is int:
                    warming.retry=ms/1000
                raise warming
            status=b"L" if code in ("RATE_LIMITED","RATE_LIMIT_EXCEEDED") else b"P" if code in (
                "NOT_PAIRED","PAIRING_REQUIRED","FORBIDDEN","MISSING_SCOPE") else b"T"
            raise BridgeError(status,f"Gateway rejected {method}")
        return response.get("payload") or {}

    async def stop(self):
        if self.receiver:
            self.receiver.cancel()
            await asyncio.gather(self.receiver, return_exceptions=True)


async def read_frame(reader,header=None):
    kind, length = struct.unpack("!cH", header or await reader.readexactly(3))
    if length > MAX_FRAME:
        raise BridgeError(b"G", "Watch sent an oversized frame")
    return kind, await reader.readexactly(length)


async def send_frame(writer, kind, payload=b""):
    writer.write(struct.pack("!cH", kind, len(payload)) + payload)
    await asyncio.wait_for(writer.drain(), 5)


class Playback:
    def __init__(self, gateway, writer, session_id, spoken=True):
        self.deadline=0
        self.completed=False
        self.stream=realtime.Stream(session_id)
        self.spoken=spoken
        self.gateway = gateway
        self.writer = writer
        self.session_id = session_id
        self.queue = asyncio.Queue(maxsize=1536)
        self.generation = 0
        self.sent_until = 0.0
        self.turn_id = None
        self.discard = False

    def expect(self,seconds=None):
        self.deadline=asyncio.get_running_loop().time()+(seconds or TURN_TIMEOUT)

    async def guard(self):
        while True:
            await asyncio.sleep(.5)
            if self.deadline and asyncio.get_running_loop().time()>=self.deadline:
                raise BridgeError(b"O","Talk turn timed out. Check the conversation before repeating an action.")

    async def interrupt(self):
        self.deadline=0
        self.discard = True
        if self.turn_id:
            self.stream.stale.append(self.turn_id)
        await self.clear()
        if self.turn_id and "talk.session.cancelOutput" in self.gateway.methods:
            # A stale turn is safe to ignore. Do not retry cancellation on the next turn.
            await self.gateway.rpc("talk.session.cancelOutput", {
                "sessionId": self.session_id, "turnId": self.turn_id, "reason": "barge-in",
            })

    def add(self, kind, data=b""):
        if kind==b"V" and not self.spoken:
            return
        try:
            self.queue.put_nowait((kind, data, self.generation))
        except asyncio.QueueFull as exc:
            raise BridgeError(b"T", "Gateway exceeded the queued speech limit") from exc

    async def clear(self):
        self.generation += 1
        self.sent_until = 0.0
        while not self.queue.empty():
            self.queue.get_nowait()
        await send_frame(self.writer, b"X")

    async def play(self):
        loop = asyncio.get_running_loop()
        while True:
            kind, data, generation = await self.queue.get()
            wait = self.sent_until - loop.time()
            if kind == b"V":
                wait -= 0.16  # Keep a small playback buffer on the watch.
            if wait > 0:
                await asyncio.sleep(wait)
            if generation != self.generation:
                continue
            if kind == b"K":
                await self.gateway.rpc("talk.session.acknowledgeMark",
                                       {"sessionId": self.session_id, "markName": data})
            else:
                await send_frame(self.writer, kind, data)
            if kind == b"V":
                self.sent_until = max(loop.time(), self.sent_until) + len(data) / (RATE * 2)


async def watch_audio(reader, gateway, session_id, playback, options=None):
    loop = asyncio.get_running_loop()
    started = loop.time()
    requests = set()
    incoming = asyncio.create_task(asyncio.wait_for(read_frame(reader), 18))
    try:
        while True:
            # Keep audio moving if the Gateway round trip is longer than one PCM frame.
            pending = requests | {incoming} if len(requests) < 8 else requests
            done, _ = await asyncio.wait(pending, return_when=asyncio.FIRST_COMPLETED)
            for request in done & requests:
                request.result()
            requests -= done
            if incoming not in done:
                continue
            kind, data = incoming.result()
            if kind == b"C":
                return
            if kind in (b"H", b"I", b"F", b"P") and data:
                raise BridgeError(b"G", "Invalid control frame")
            if kind == b"I":
                await playback.interrupt()
            elif kind in (b"F", b"M"):
                if kind == b"F":
                    if not playback.completed:
                        playback.expect()
                    data = realtime.trailing_silence(options)
                else:
                    playback.completed=False
                if not data or len(data) % 2:
                    raise BridgeError(b"G", "Watch sent an invalid microphone frame")
                requests.add(asyncio.create_task(gateway.rpc("talk.session.appendAudio", {
                    "sessionId": session_id, "audioBase64": base64.b64encode(data).decode("ascii"),
                    "timestamp": round((loop.time() - started) * 1000),
                })))
            elif kind not in (b"H", b"P"):
                raise BridgeError(b"G", "Unknown frame from the watch")
            incoming = asyncio.create_task(asyncio.wait_for(read_frame(reader), 18))
    finally:
        pending = requests | {incoming}
        for task in pending:
            task.cancel()
        await asyncio.gather(*pending, return_exceptions=True)


async def heartbeats(writer):
    while True:
        await send_frame(writer, b"H")
        await asyncio.sleep(4)


async def gateway_events(gateway, writer, playback, session_id, ready, extended=False):
    last_text = {"user": "", "assistant": ""}
    final_text=False
    heard_audio=False
    while True:
        event=await gateway.events.get()
        info=playback.stream.decode(event)
        if not info:
            continue
        legacy,kind,turn=info
        if legacy == "responseStarted" or kind == "turn.started" or (legacy == "transcript" and event.get("role") == "user"):
            if not turn or turn != playback.turn_id:
                playback.discard = False
        if (legacy in ("responseStarted", "audio") or kind=="turn.started") and turn:
            if turn != playback.turn_id:
                playback.discard = False
            playback.turn_id = turn
        if playback.discard and legacy in ("audio", "mark", "audioDone", "toolCall", "toolProgress"):
            continue
        if playback.discard and legacy=="transcript" and event.get("role")=="assistant":
            continue
        if legacy=="responseStarted" or (legacy=="transcript" and event.get("final") and event.get("role")=="user"):
            playback.expect()
        elif legacy in ("toolCall","toolProgress"):
            playback.expect(65)
        elif playback.deadline and legacy in ("audio","transcript"):
            playback.expect()
        if legacy == "ready" or kind == "session.ready":
            if not ready.is_set():
                await send_frame(writer, b"R")
                ready.set()
        elif legacy == "close" or kind == "session.closed":
            await send_frame(writer, b"Q")
            return
        elif legacy == "error" or kind == "session.error":
            raise BridgeError(b"T", "OpenClaw Realtime Talk reported a provider error")
        elif legacy == "clear":
            last_text={"user":"","assistant":""}
            final_text=heard_audio=False
            await playback.clear()
        elif legacy == "audio":
            heard_audio=True
            if not playback.spoken:
                continue
            payload=realtime.pcm(event)
            for start in range(0, len(payload), AUDIO_BYTES):
                playback.add(b"V", payload[start:start + AUDIO_BYTES])
        elif legacy == "mark" and "talk.session.acknowledgeMark" in gateway.methods:
            playback.add(b"K", event["markName"])
        elif legacy == "audioDone" or kind == "turn.ended":
            if extended and not final_text and last_text["assistant"].strip():
                await long_answer(writer,plain(last_text["assistant"]))
            elif not playback.spoken and heard_audio and not final_text:
                raise BridgeError(b"N","Provider did not return a transcript")
            last_text = {"user": "", "assistant": ""}
            final_text=heard_audio=False
            playback.deadline=0
            playback.completed=True
            playback.add(b"D")
        elif legacy in ("responseStarted", "toolCall", "toolProgress"):
            await send_frame(writer, b"W",b"T" if extended and legacy.startswith("tool") else b"")
        elif legacy == "transcript":
            role = event.get("role")
            text = event.get("text")
            if role in last_text and isinstance(text, str):
                if not event.get("final") and not text.startswith(last_text[role]):
                    text = last_text[role] + text
                last_text[role] = "" if event.get("final") else text[-2000:]
                if role=="assistant":
                    text=plain(text)
                if role=="assistant" and event.get("final") and text.strip():
                    final_text=True
                    if extended:
                        await long_answer(writer,text)
                short = " ".join(text.split())[-48:].encode("utf-8")[-150:]
                short = short.decode("utf-8", errors="ignore").encode("utf-8")
                await send_frame(writer, b"U" if role == "user" else b"A", short)
                if role == "user" and event.get("final"):
                    await send_frame(writer, b"W")


async def relay(gateway,reader,writer,options,lang,extended=False,spoken=True):
    async with realtime.session(gateway,options,lang) as session_id:
        playback=Playback(gateway,writer,session_id,spoken)
        ready=asyncio.Event()
        ready_task=asyncio.create_task(asyncio.wait_for(ready.wait(),18))
        tasks={ready_task,asyncio.create_task(playback.guard()),asyncio.create_task(gateway_events(gateway,writer,playback,session_id,ready,extended)),
               asyncio.create_task(playback.play()),asyncio.create_task(watch_audio(reader,gateway,session_id,playback,options))}
        try:
            while True:
                done,_=await asyncio.wait(tasks|{gateway.receiver},return_when=asyncio.FIRST_COMPLETED)
                for task in done:
                    task.result()
                if gateway.receiver in done:
                    raise BridgeError(b"G","OpenClaw disconnected the voice bridge")
                if done!={ready_task}:
                    return
                tasks.remove(ready_task)
        finally:
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)


@contextlib.asynccontextmanager
async def open_gateway(url):
    # Retry a refused/unreachable socket once, before authentication and
    # without replaying a session, question or possible agent side effect.
    async with contextlib.AsyncExitStack() as stack:
        try:
            ws=await stack.enter_async_context(connect_gateway(url))
        except (ConnectionRefusedError,ConnectionResetError,TimeoutError,asyncio.TimeoutError):
            await asyncio.sleep(.65)
            ws=await stack.enter_async_context(connect_gateway(url))
        yield ws


class DirectConnection(connect):
    """Only send credentials to the configured endpoint, even for a WSS redirect."""
    def process_redirect(self, exc):
        return exc


def connect_gateway(url):
    return DirectConnection(gateway_url(url), proxy=None, open_timeout=8, close_timeout=2, max_size=2**20)


def caption(text):
    return " ".join(text.split()).encode("utf-8")[:150].decode("utf-8",errors="ignore").encode("utf-8")


async def long_answer(writer,text):
    # Keep one page set in volatile watch RAM. Limit by encoded byte count.
    words=" ".join("".join(c if c.isprintable() else " " for c in text).split())
    data=words.encode("utf-8")
    if len(data)>1840:
        data=(data[:1837].decode("utf-8",errors="ignore")+"…").encode("utf-8")
    if data:
        await send_frame(writer,b"Z",b"="+data)


def subtitle_pages(text, size):
    """Approximate timing for local TTS engines without word timestamps."""
    words = " ".join(text.split())[:720]
    start = 0
    while start < len(words):
        end = min(start + 42, len(words))
        if end < len(words):
            boundary = words.rfind(" ", start + 18, end + 1)
            if boundary > start:
                end = boundary
        while len(words[start:end].encode("utf-8")) > 144:
            end -= 1
        yield size * start // len(words), words[start:end].encode("utf-8")
        start = end + int(words[end:end+1] == " ")


def agent_session(session):
    # Prohibit accidental attachment to an existing group, DMs, other
    # channels or an ambiguous routing key.
    if not isinstance(session,str) or not re.fullmatch(r"agent:[a-z0-9][a-z0-9_-]{0,62}:[a-z0-9][a-z0-9_-]{0,62}",session):
        raise ValueError("Use a private session such as agent:main:mica")
    return session


def visible_text(message):
    """Only plain assistant text is a wearable answer. Never serialize tools or reasoning."""
    if not isinstance(message,dict) or message.get("role")!="assistant":
        return ""
    content=message.get("content")
    if isinstance(content,list):
        content="\n".join(p["text"] for p in content if isinstance(p,dict) and
                           p.get("type")=="text" and isinstance(p.get("text"),str))
    if not isinstance(content,str):
        return ""
    return re.sub(r"<think>.*?(?:</think>|$)","",content,flags=re.S|re.I).strip()[:16000]


async def ask_agent(gateway, session, question, directions, writer):
    """One explicit turn, scoped to an exact run and a private agent session.

    chat.send is asynchronous. Acknowledgment does not mean success.
    Never retry a submission with a different key or abort another run.
    """
    session=agent_session(session)
    if gateway.submission is not None or not question.strip() or len(question)>(8000 if writer else 52000):
        raise BridgeError(b"T","Unexpected agent turn")
    key=str(uuid.uuid4())
    gateway.submission=key
    while not gateway.events.empty():
        gateway.events.get_nowait()
    done=False
    clock=asyncio.get_running_loop().time
    previous=-1.0
    deadline=clock()+86
    try:
        # Keep the agent's own history. No channel delivery or silent override
        # of its configured model, system instructions, tool policy or owner.
        response=await gateway.rpc("chat.send",{
            "sessionKey":session,"message":directions+"\n\n"+question.strip(),
            "idempotencyKey":key,"deliver":False,"timeoutMs":80000
        },timeout=12)
        if response.get("runId")!=key or response.get("status") in ("error","rejected"):
            raise BridgeError(b"T","OpenClaw did not accept the requested run")
        while True:
            if deadline<=clock():
                raise BridgeError(b"T","OpenClaw agent timed out")
            try:
                event=await asyncio.wait_for(gateway.events.get(),min(.8,deadline-clock()))
            except (asyncio.TimeoutError,TimeoutError):
                if gateway.receiver and gateway.receiver.done():
                    raise BridgeError(b"G","Connection to OpenClaw closed")
                continue
            if (event.get("sessionKey")!=session or event.get("runId")!=key):
                continue
            state=event.get("state")
            if state in ("aborted","error"):
                done=True
                raise BridgeError(b"T","OpenClaw agent turn stopped")
            text=visible_text(event.get("message"))
            if writer and state=="delta" and text and clock()-previous>.2:
                previous=clock()
                await send_frame(writer,b"A",caption(plain(text)[-48:]))
            if state=="final":
                done=True
                if not text:
                    raise BridgeError(b"T","No final text from the agent")
                return text
    finally:
        if not done:
            with contextlib.suppress(Exception):
                await gateway.rpc("chat.abort",{"sessionKey":session,"runId":key},timeout=2)
        gateway.submission=None


async def converse(pipeline, reader, writer, lang, agent=None, session=None, extended=False, spoken=True):
    """Live VAD / PTT with local speech recognition and synthesis."""
    from assistant import SpeechGate
    from intents import parse, phrase, FACTS, event_text

    feedback = None
    decision = None
    nonce = b""

    async def direct(action):
        nonlocal decision, nonce, feedback
        code, value = action
        if code=="E":
            value=event_text(value,lang)
        if code in FACTS:
            if not extended:
                return phrase("g",lang)
            nonce = ("%08x" % (secrets.randbelow(0xffffffff)+1)).encode()
            feedback = asyncio.get_running_loop().create_future()
            try:
                # Earlier firmware treats a longer W message as plain "thinking".
                await send_frame(writer,b"W",b"?"+nonce+code.encode())
                return await asyncio.wait_for(feedback,3)
            except asyncio.TimeoutError:
                return phrase("g",lang)
            finally:
                feedback=None
                nonce=b""
        if code.isupper():
            nonce = ("%08x" % (secrets.randbelow(0xffffffff)+1)).encode()
            decision = asyncio.get_running_loop().create_future()
            try:
                await send_frame(writer,b"J",nonce+code.encode()+value.encode("utf-8"))
                outcome = await asyncio.wait_for(decision,48)
                if outcome != b"+":
                    return phrase("f" if outcome==b"!" and code in ("B","K","A","C") else "!" if outcome==b"!" else "-",lang)
            except TimeoutError:
                return phrase("-",lang)
            finally:
                decision = None
                nonce = b""
        try:
            if code=="q":
                return await asyncio.to_thread(pipeline.book.apply,code,value,lang)
            return pipeline.book.apply(code,value,lang)
        except (ValueError,OSError):
            return phrase("!",lang)

    gate = SpeechGate(pipeline)
    history = []
    task = None

    async def turn(pcm):
        await send_frame(writer,b"W",b"S" if extended else b"")
        text = await pipeline.transcribe(pcm, lang, live=True)
        if not text:
            await send_frame(writer, b"D")
            return
        await send_frame(writer, b"U", caption(text))
        # Deliberately keep local commands, approvals and list contents out
        # of model context, including on subsequent turns of this session.
        action = parse(text)
        if extended:
            await send_frame(writer,b"W",b"A" if agent is not None and not action else b"")
        if action:
            response=await direct(action)
        elif agent is not None:
            response=await ask_agent(agent,session,pipeline.with_memory(text),pipeline.directions(lang),writer)
        else:
            response=await pipeline.ask(text, lang, history)
        if response and not action:
            response=plain(response)
        if not response:
            raise BridgeError(b"T","No response from chat model")
        if extended:
            await long_answer(writer,response)
        await send_frame(writer, b"A", caption(response))
        if not action and agent is None:
            history.append((text[:1000], response[:2000]))
            del history[:-4]
        audio = await pipeline.speak(response, lang) if spoken else b""
        loop = asyncio.get_running_loop()
        start = loop.time()
        pages = list(subtitle_pages(response, len(audio)))
        if len(pages) <= 1:
            pages.clear()
        for pos in range(0,len(audio),AUDIO_BYTES):
            await asyncio.sleep(max(0,start + pos/(RATE*2) - loop.time() - .16))
            if pages and pos >= pages[0][0]:
                await send_frame(writer, b"A", pages.pop(0)[1])
            await send_frame(writer, b"V", audio[pos:pos+AUDIO_BYTES])
        if audio:
            await asyncio.sleep(max(0,start + len(audio)/(RATE*2) - loop.time()))
        await send_frame(writer, b"D")

    async def cancel():
        if task:
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)

    await send_frame(writer, b"R")
    incoming = asyncio.create_task(asyncio.wait_for(read_frame(reader),18))
    try:
        while True:
            pending={incoming}
            if task:
                pending.add(task)
            done, _ = await asyncio.wait(pending,return_when=asyncio.FIRST_COMPLETED)
            if task in done:
                try:
                    task.result()
                except (OSError,ValueError,TimeoutError) as exc:
                    raise BridgeError(b"T","Check local speech tools and model access ("+type(exc).__name__+")") from exc
                task = None
                gate.reset()
            if incoming not in done:
                continue
            kind, data = incoming.result()
            if kind not in (b"M",b"J",b"K") and data:
                raise BridgeError(b"G","Invalid control frame")
            if kind == b"C":
                return
            if kind==b"K":
                if feedback is not None and not feedback.done() and data[:8]==nonce and 8<len(data)<=159:
                    try:
                        value=data[8:].decode()
                    except UnicodeDecodeError:
                        value=""
                    if value.strip() and value.isprintable():
                        feedback.set_result(value.strip())
            elif kind == b"J":
                if decision is not None and not decision.done() and len(data)==9 and data[:8]==nonce and data[-1:] in (b"+",b"-",b"!"):
                    decision.set_result(data[-1:])
            elif kind == b"P":
                gate.hold = True
            elif kind == b"I":
                await cancel()
                task = None
                gate.reset()
                await send_frame(writer, b"X")
            elif kind in (b"M",b"F"):
                if not task:
                    pcm = gate.finish() if kind == b"F" else gate.feed(data)
                    if pcm:
                        task = asyncio.create_task(turn(pcm))
                    elif kind == b"F":
                        await send_frame(writer, b"D")
            elif kind != b"H":
                raise BridgeError(b"G","Invalid microphone frame")
            incoming = asyncio.create_task(asyncio.wait_for(read_frame(reader),18))
    finally:
        incoming.cancel()
        await cancel()
        await asyncio.gather(incoming,return_exceptions=True)


async def serve(state, options):
    pipeline = None
    if getattr(options, "pipeline", None):
        from assistant import Pipeline
        from mica_book import Notebook
        pipeline = Pipeline(options.pipeline)
        pipeline.book = Notebook(state)
        pipeline.check()
        if pipeline.provider=="agent":
            url=gateway_url(options.gateway_url)
            agent_session(options.session)
    else:
        url = gateway_url(options.gateway_url)
    token = (state / "watch-token").read_bytes().strip()
    if not re.fullmatch(rb"[A-Za-z0-9_-]{24,63}",token):
        raise ValueError("Invalid voice bridge credential")
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    renew_if_due(state)
    certs=tls_dir(state)
    tls.load_cert_chain(certs / "server.pem", certs / "server-key.pem")

    async def renew():
        while True:
            await asyncio.sleep(86400)
            if renew_if_due(state):
                tls.load_cert_chain(certs / "server.pem",certs / "server-key.pem")

    call_lock = asyncio.Lock()

    async def mobile_turn(item):
        lang,voice=item["lang"],item["voice"]
        if pipeline.provider!="agent":
            return await pipeline.ask(item["text"],lang,item["history"],voice=voice,include_memory=False)
        async with open_gateway(url) as ws:
            gateway=Gateway(ws,state,lang,url,agent=True)
            try:
                await gateway.open()
                return await ask_agent(gateway,options.session,item["text"],pipeline.directions(lang,voice),None)
            finally:
                await gateway.stop()

    async def mobile_dictation(pcm,lang):
        # Same minimum voiced interval as a spoken turn. Transcription only.
        if len(pcm)<3200:
            return ""
        loud=0
        for (sample,) in struct.iter_unpack("<h",pcm):
            if abs(sample)>=pipeline.threshold:
                loud+=1
                if loud>=200:
                    return await pipeline.transcribe(pcm,lang,live=True,rate=16000)
        return ""

    async def mobile_talk(data,lang,spoken):
        try:
            async with open_gateway(url) as ws:
                gateway=Gateway(ws,state,lang,url)
                try:
                    await gateway.open()
                    return await realtime.mobile(gateway,options,lang,data,spoken,plain)
                finally:
                    await gateway.stop()
        except BridgeError as error:
            raise pocket_link.Refused({b"P":403,b"L":429,b"N":422,b"T":503}.get(error.status,502)) from error

    channel=None
    if not pipeline:
        realtime.overrides(vars(options))
    if getattr(options,"pocket",False):
        engine=pipeline.provider if pipeline else "talk"
        if engine not in pocket_link.ENGINES:
            raise ValueError("Pocket requires an Apple, local or native OpenClaw profile")
        target=options.session if engine in ("agent","talk") else pipeline.model if engine=="local" else "Apple Intelligence"
        channel=pocket_link.Channel(state,write_secret,call_lock,mobile_turn,mobile_dictation,engine,target,mobile_talk)

    async def client(reader, writer):
        authenticated = False
        pulse = None
        try:
            header=await asyncio.wait_for(reader.readexactly(3),5)
            if header==b"POS" and channel:
                await channel.handle(reader,writer)
                return
            kind, packet = await asyncio.wait_for(read_frame(reader,header), 5)
            version, separator, credentials = packet.partition(b"\n")
            received, separator2, language = credentials.partition(b"\n")
            spoken=True
            if version==b"3":
                language,sep,mode=language.partition(b"\n")
                if not sep or mode not in (b"text",b"voice"):
                    raise BridgeError(b"A","Invalid call preference")
                spoken=mode==b"voice"
            if (kind != b"L" or not separator or not separator2 or version not in (b"1",TLS_PROTOCOL,b"3")
                    or not hmac.compare_digest(token, received) or language not in (b"ca", b"es", b"en", b"it")):
                await send_frame(writer, b"E", b"A")
                return
            authenticated = True
            if call_lock.locked():
                raise BridgeError(b"B", "micaOS voice bridge is already in a call")
            async with call_lock:
                pulse = asyncio.create_task(heartbeats(writer))
                lang = language.decode("ascii")
                extended = version!=b"1"
                if pipeline and pipeline.provider!="agent":
                    await converse(pipeline,reader,writer,lang,extended=extended,spoken=spoken)
                    return
                async with open_gateway(url) as ws:
                    gateway = Gateway(ws, state, lang, url, agent=pipeline is not None)
                    try:
                        await gateway.open()
                        if pipeline:
                            await converse(pipeline,reader,writer,lang,gateway,options.session,extended,spoken)
                        else:
                            await relay(gateway,reader,writer,options,lang,extended,spoken)
                    finally:
                        await gateway.stop()
        except (BridgeError, OSError, ValueError, TimeoutError, asyncio.TimeoutError, WebSocketException, KeyError, TypeError, asyncio.QueueFull) as exc:
            if authenticated:
                status = exc.status if isinstance(exc, BridgeError) else b"G"
                detail = str(exc) if isinstance(exc, BridgeError) else type(exc).__name__
                print(f"micaOS call ended: {detail}", file=sys.stderr, flush=True)
                with contextlib.suppress(OSError, TimeoutError):
                    await send_frame(writer, b"E", status)
        except asyncio.IncompleteReadError:
            pass
        finally:
            if pulse:
                pulse.cancel()
                await asyncio.gather(pulse, return_exceptions=True)
            writer.close()
            with contextlib.suppress(OSError, TimeoutError):
                await asyncio.wait_for(writer.wait_closed(), 2)

    server = await asyncio.start_server(client, options.bind, options.port, ssl=tls,
                                        ssl_handshake_timeout=6)
    print(f"micaOS voice bridge is listening on {options.bind}:{options.port}", flush=True)
    async with server:
        rotation=asyncio.create_task(renew())
        try:
            await server.serve_forever()
        finally:
            rotation.cancel()
            await asyncio.gather(rotation,return_exceptions=True)


async def check(state, options):
    async with connect_gateway(options.gateway_url) as ws:
        gateway = Gateway(ws, state, "en", options.gateway_url,agent=getattr(options,"agent",False))
        try:
            await gateway.open()
            if getattr(options,"catalog",False):
                print(json.dumps(await realtime.query(gateway)))
                return
            print("OpenClaw authenticated · "+("chat.send and chat.abort" if gateway.agent else "Realtime Talk relay")+" available.")
            if not (state / "device-token").exists():
                print("The Gateway used the shared token. Keep OPENCLAW_GATEWAY_TOKEN set when serving.")
        finally:
            await gateway.stop()


def watch_link(state, port):
    """Only transport credentials leave the bridge. No provider, device or Gateway secret."""
    host = host_name((state / "host").read_text().strip())
    secret = (state / "watch-token").read_text().strip()
    ca = (tls_dir(state) / "ca.pem").read_text()
    if not re.fullmatch(r"[A-Za-z0-9_-]{24,63}", secret) or len(ca) >= 1400:
        raise ValueError("Invalid bridge state")
    x509.load_pem_x509_certificate(ca.encode("ascii"))
    return {"host": host, "port": port, "token": secret, "ca": ca}


def export_link(state, path, port):
    data = watch_link(state, port)
    if path.exists() or path.is_symlink():
        raise ValueError("Choose a new private .json path. Existing files are never replaced")
    if path.suffix.lower() != ".json":
        raise ValueError("Expected a .json output path")
    with os.fdopen(os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "wb") as file:
        file.write((json.dumps(data, indent=2) + "\n").encode())
    print(f"Private watch link saved to {path}. Import locally, then delete it.")


def provision(state, options):
    import serial

    host = host_name((state / "host").read_text().strip())
    ssid = (options.ssid or input("Wi-Fi network name: ")).encode("utf-8")
    password = getpass("Wi-Fi password, or Enter for an open network: ").encode("utf-8")
    if not 1 <= len(ssid) <= 32 or len(password) > 64 or b"\x00" in ssid + password:
        raise ValueError("Invalid Wi-Fi SSID or password length")
    fields = [ssid, password, host.encode("ascii"), str(options.port).encode("ascii"),
              (state / "watch-token").read_bytes().strip(), (tls_dir(state) / "ca.pem").read_bytes()]
    payload = base64.b64encode(b"\0".join(fields) + b"\0")
    with serial.Serial(options.serial, 115200, timeout=0.25, write_timeout=4) as port:
        def expect(message):
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                line = port.readline().strip()
                if line == message:
                    return
                if line.startswith(b"CLAW ERR"):
                    raise ValueError(line.decode("ascii", errors="replace"))
            raise ValueError("Watch did not acknowledge setup. Check USB port and unlock the watch.")

        port.reset_input_buffer()
        port.write(b"\nclawcfg begin\n")
        expect(b"CLAW READY")
        for start in range(0, len(payload), 48):
            port.write(b"clawcfg +" + payload[start:start + 48] + b"\n")
        port.write(b"clawcfg end\n")
        port.flush()
        expect(b"CLAW SAVED")
    print("Wi-Fi and micaOS bridge credentials saved over USB.")


def tcp_port(value):
    port = int(value)
    if not 1 <= port <= 65535:
        raise argparse.ArgumentTypeError("TCP port must be in the range 1–65535")
    return port


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--state", type=Path, default=Path.home() / ".micaos")
    commands = parser.add_subparsers(dest="command", required=True)
    setup = commands.add_parser("init", help="create a per-bridge device identity and TLS certificate")
    setup.add_argument("--host", required=True, help="hostname or IPv4 address reachable from the watch")
    export = commands.add_parser("export", help="create a private link for the USB or Wi-Fi setup page")
    export.add_argument("--out", type=Path, default=Path("mica-private.json"))
    export.add_argument("--port", type=tcp_port, default=8765)
    usb = commands.add_parser("provision", help="send Wi-Fi and bridge settings to the watch over USB")
    usb.add_argument("--serial", required=True)
    usb.add_argument("--ssid")
    usb.add_argument("--port", type=tcp_port, default=8765)
    check_cmd = commands.add_parser("check", help="authenticate the bridge with your OpenClaw Gateway")
    check_cmd.add_argument("--catalog",action="store_true",help="list gateway-relay models and voices without secrets")
    check_cmd.add_argument("--agent",action="store_true",help="pair for native agent chat instead of Realtime Talk")
    serve_cmd = commands.add_parser("serve", help="accept authenticated micaOS calls")
    for subcommand in (check_cmd, serve_cmd):
        subcommand.add_argument("--gateway-url", default="ws://127.0.0.1:18789")
    serve_cmd.add_argument("--session", default="agent:main:mica", help="OpenClaw session key")
    serve_cmd.add_argument("--provider", help="override the Gateway's configured realtime provider")
    serve_cmd.add_argument("--talk-model",help="OpenClaw Realtime model")
    serve_cmd.add_argument("--talk-voice",help="OpenClaw Realtime voice ID")
    serve_cmd.add_argument("--brain",choices=["agent-consult","none"],default="agent-consult")
    serve_cmd.add_argument("--silence-ms",help="end of speech interval, 200–2000 ms")
    serve_cmd.add_argument("--vad-threshold",help="speech sensitivity threshold, 0.05–1")
    serve_cmd.add_argument("--pipeline", type=Path, help="JSON profile for local STT, selected chat model and local TTS instead of Gateway Talk")
    serve_cmd.add_argument("--pocket",action="store_true",help="also accept a client authorized by the local Pocket panel")
    serve_cmd.add_argument("--bind", default="0.0.0.0")
    serve_cmd.add_argument("--port", type=tcp_port, default=8765)
    options = parser.parse_args()
    try:
        if options.command == "init":
            initialize(options.state, options.host)
        elif options.command == "export":
            export_link(options.state, options.out, options.port)
        elif options.command == "provision":
            provision(options.state, options)
        elif options.command == "check":
            asyncio.run(check(options.state, options))
        else:
            asyncio.run(serve(options.state, options))
    except KeyboardInterrupt:
        return 0
    except (OSError, ValueError, BridgeError, TimeoutError, WebSocketException) as exc:
        detail = str(exc) if isinstance(exc, (ValueError, BridgeError, FileNotFoundError)) else type(exc).__name__
        print(f"micaOS bridge: {detail}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
