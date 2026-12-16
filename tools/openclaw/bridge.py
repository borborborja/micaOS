#!/usr/bin/env python3
"""TLS audio transport between HaloWatch and a paired OpenClaw Gateway device."""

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
from getpass import getpass
from pathlib import Path
from urllib.parse import urlsplit

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, ed25519
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID
from websockets.asyncio.client import connect
from websockets.exceptions import WebSocketException

RATE = 24000
MAX_FRAME = 2048
AUDIO_BYTES = 1920  # 40 ms of signed 16-bit mono PCM
SCOPES = ["operator.talk"]
TLS_PROTOCOL = b"1"


class BridgeError(Exception):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status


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


def initialize(state, host):
    host = host_name(host)
    for name in ("device.pem", "ca.pem", "server.pem", "server-key.pem", "watch-token", "host"):
        if (state / name).exists():
            raise ValueError(f"{state} already contains bridge settings")
    state.mkdir(parents=True, mode=0o700, exist_ok=True)
    ca_key, server_key = (ec.generate_private_key(ec.SECP256R1()) for _ in range(2))
    ca_name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "HaloWatch local CA")])
    server_name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, host)])

    def certificate(name, key):
        # The watch has no battery-backed wall clock. Its boot time starts in 2026.
        return (x509.CertificateBuilder().subject_name(name).public_key(key.public_key())
                .issuer_name(ca_name).serial_number(x509.random_serial_number())
                .not_valid_before(dt.datetime(2020, 1, 1, tzinfo=dt.timezone.utc))
                .not_valid_after(dt.datetime(2045, 1, 1, tzinfo=dt.timezone.utc)))

    ca = (certificate(ca_name, ca_key)
          .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
          .add_extension(x509.SubjectKeyIdentifier.from_public_key(ca_key.public_key()), critical=False)
          .add_extension(x509.KeyUsage(False, False, False, False, False, True, True, False, False),
                         critical=True)
          .sign(ca_key, hashes.SHA256()))
    alternative_names = [x509.DNSName(host)]
    with contextlib.suppress(ValueError):
        alternative_names.append(x509.IPAddress(ipaddress.IPv4Address(host)))
    server = (certificate(server_name, server_key)
              .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
              .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(ca_key.public_key()), critical=False)
              .add_extension(x509.SubjectAlternativeName(alternative_names), critical=False)
              .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), critical=False)
              .sign(ca_key, hashes.SHA256()))
    write_secret(state / "device.pem", private_pem(ed25519.Ed25519PrivateKey.generate()))
    write_secret(state / "ca.pem", cert_pem(ca))
    write_secret(state / "server.pem", cert_pem(server))
    write_secret(state / "server-key.pem", private_pem(server_key))
    write_secret(state / "watch-token", secrets.token_urlsafe(32).encode("ascii"))
    write_secret(state / "host", host.encode("ascii"))
    print(f"Created HaloWatch bridge identity for {host} in {state}")


def encode64(data):
    return base64.urlsafe_b64encode(data).decode("ascii").rstrip("=")


def gateway_url(url):
    parsed = urlsplit(url)
    local = parsed.hostname in ("localhost", "127.0.0.1", "::1")
    if (not parsed.hostname or parsed.username or parsed.password or parsed.fragment
            or (parsed.scheme != "wss" and not (local and parsed.scheme == "ws"))):
        raise ValueError("Use wss:// for a remote Gateway or ws:// for a loopback Gateway")
    return url


class Gateway:
    def __init__(self, ws, state, locale):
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
        signed = "|".join(("v3", device_id, "gateway-client", "backend", "operator",
                           ",".join(SCOPES), str(signed_at), stored or token, nonce,
                           platform, "halowatch"))
        await self.ws.send(json.dumps({
            "type": "req", "id": "connect", "method": "connect", "params": {
                "minProtocol": 3, "maxProtocol": 4, "role": "operator", "scopes": SCOPES,
                "client": {"id": "gateway-client", "mode": "backend", "version": "1.0",
                           "platform": platform, "deviceFamily": "halowatch",
                           "displayName": "HaloWatch voice bridge"},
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
                raise BridgeError(b"P", f"Approve HaloWatch voice bridge for device {device_id}")
            raise BridgeError(b"G", f"Gateway rejected HaloWatch authentication ({reason})")
        hello = reply["payload"]
        if hello.get("type") != "hello-ok":
            raise BridgeError(b"G", "Gateway returned an unsupported handshake")
        approved = (hello.get("auth") or {}).get("deviceToken")
        if approved and approved != stored:
            write_secret(path, approved.encode("utf-8"))
        features = hello.get("features") or {}
        self.methods = features.get("methods") or []
        self.capabilities = features.get("capabilities") or []
        if not {"talk.session.create", "talk.session.appendAudio", "talk.session.close"}.issubset(self.methods):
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
                elif message.get("event") == "talk.event":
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
            code = (response.get("error") or {}).get("code", "unknown")
            raise BridgeError(b"T", f"Gateway rejected {method} ({code})")
        return response.get("payload") or {}

    async def stop(self):
        if self.receiver:
            self.receiver.cancel()
            await asyncio.gather(self.receiver, return_exceptions=True)


async def read_frame(reader):
    kind, length = struct.unpack("!cH", await reader.readexactly(3))
    if length > MAX_FRAME:
        raise BridgeError(b"G", "Watch sent an oversized frame")
    return kind, await reader.readexactly(length)


async def send_frame(writer, kind, payload=b""):
    writer.write(struct.pack("!cH", kind, len(payload)) + payload)
    await asyncio.wait_for(writer.drain(), 5)


class Playback:
    def __init__(self, gateway, writer, session_id):
        self.gateway = gateway
        self.writer = writer
        self.session_id = session_id
        self.queue = asyncio.Queue(maxsize=512)
        self.generation = 0
        self.sent_until = 0.0

    def add(self, kind, data=b""):
        try:
            self.queue.put_nowait((kind, data, self.generation))
        except asyncio.QueueFull as exc:
            raise BridgeError(b"T", "Gateway delivered more than 20 seconds of queued speech") from exc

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


async def watch_audio(reader, gateway, session_id):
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
            if kind != b"H":
                if kind != b"M" or not data or len(data) % 2:
                    raise BridgeError(b"G", "Watch sent an invalid microphone frame")
                requests.add(asyncio.create_task(gateway.rpc("talk.session.appendAudio", {
                    "sessionId": session_id, "audioBase64": base64.b64encode(data).decode("ascii"),
                    "timestamp": round((loop.time() - started) * 1000),
                })))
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


async def gateway_events(gateway, writer, playback, session_id, ready):
    last_text = {"user": "", "assistant": ""}
    while True:
        event = await gateway.events.get()
        if event.get("relaySessionId") != session_id:
            continue
        legacy = event.get("type")
        unified = event.get("talkEvent") or {}
        kind = unified.get("type")
        if legacy == "ready" or kind == "session.ready":
            await send_frame(writer, b"R")
            ready.set()
        elif legacy == "close" or kind == "session.closed":
            await send_frame(writer, b"Q")
            return
        elif legacy == "error" or kind == "session.error":
            raise BridgeError(b"T", "OpenClaw Realtime Talk reported a provider error")
        elif legacy == "clear":
            await playback.clear()
        elif legacy == "audio":
            payload = base64.b64decode(event["audioBase64"], validate=True)
            if len(payload) % 2 or len(payload) > RATE * 2:
                raise BridgeError(b"T", "Gateway sent invalid PCM audio")
            for start in range(0, len(payload), AUDIO_BYTES):
                playback.add(b"V", payload[start:start + AUDIO_BYTES])
        elif legacy == "mark" and "talk.session.acknowledgeMark" in gateway.methods:
            playback.add(b"K", event["markName"])
        elif legacy == "audioDone" or kind == "turn.ended":
            last_text = {"user": "", "assistant": ""}
            playback.add(b"D")
        elif legacy in ("responseStarted", "toolCall", "toolProgress"):
            await send_frame(writer, b"W")
        elif legacy == "transcript":
            role = event.get("role")
            text = event.get("text")
            if role in last_text and isinstance(text, str):
                if not event.get("final") and not text.startswith(last_text[role]):
                    text = last_text[role] + text
                last_text[role] = "" if event.get("final") else text[-150:]
                short = " ".join(text.split())[-140:].encode("utf-8")[-150:]
                short = short.decode("utf-8", errors="ignore").encode("utf-8")
                await send_frame(writer, b"U" if role == "user" else b"A", short)
                if role == "user" and event.get("final"):
                    await send_frame(writer, b"W")


async def relay(gateway, reader, writer, options, lang):
    params = {"mode": "realtime", "transport": "gateway-relay", "brain": "agent-consult",
              "sessionKey": options.session, "language": lang}
    if options.provider:
        params["provider"] = options.provider
    created = await gateway.rpc("talk.session.create", params, timeout=22)
    audio = created.get("audio") or {}
    session_id = created.get("sessionId")
    if not session_id:
        raise BridgeError(b"T", "Gateway did not return a Talk session ID")
    tasks = set()
    try:
        if (audio.get("inputEncoding"), audio.get("inputSampleRateHz"),
                audio.get("outputEncoding"), audio.get("outputSampleRateHz")) != ("pcm16", RATE, "pcm16", RATE):
            raise BridgeError(b"T", "Gateway did not negotiate 24 kHz mono PCM")
        playback = Playback(gateway, writer, session_id)
        ready = asyncio.Event()
        ready_task = asyncio.create_task(asyncio.wait_for(ready.wait(), 18))
        tasks = {ready_task, asyncio.create_task(gateway_events(gateway, writer, playback, session_id, ready)),
                 asyncio.create_task(playback.play()), asyncio.create_task(watch_audio(reader, gateway, session_id))}
        done, _ = await asyncio.wait(tasks | {gateway.receiver}, return_when=asyncio.FIRST_COMPLETED)
        for task in done:
            task.result()
        if done == {ready_task}:
            tasks.remove(ready_task)
            done, _ = await asyncio.wait(tasks | {gateway.receiver}, return_when=asyncio.FIRST_COMPLETED)
            for task in done:
                task.result()
        if gateway.receiver in done:
            raise BridgeError(b"G", "OpenClaw disconnected the voice bridge")
    finally:
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)
        if not gateway.receiver.done():
            end = {"sessionId": session_id}
            if "talk-session-close-disposition" in gateway.capabilities:
                end["disposition"] = "detach"
            with contextlib.suppress(BridgeError, WebSocketException, OSError, TimeoutError,
                                     asyncio.CancelledError):
                await gateway.rpc("talk.session.close", end, timeout=3)


def connect_gateway(url):
    return connect(gateway_url(url), proxy=None, open_timeout=8, close_timeout=2, max_size=2**20)


async def serve(state, options):
    url = gateway_url(options.gateway_url)
    token = (state / "watch-token").read_bytes().strip()
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(state / "server.pem", state / "server-key.pem")
    call_lock = asyncio.Lock()

    async def client(reader, writer):
        authenticated = False
        pulse = None
        try:
            kind, packet = await asyncio.wait_for(read_frame(reader), 5)
            version, separator, credentials = packet.partition(b"\n")
            received, separator2, language = credentials.partition(b"\n")
            if (kind != b"L" or not separator or not separator2 or version != TLS_PROTOCOL
                    or not hmac.compare_digest(token, received) or language not in (b"ca", b"es", b"en")):
                await send_frame(writer, b"E", b"A")
                return
            authenticated = True
            if call_lock.locked():
                raise BridgeError(b"B", "HaloWatch voice bridge is already in a call")
            async with call_lock:
                pulse = asyncio.create_task(heartbeats(writer))
                lang = language.decode("ascii")
                async with connect_gateway(url) as ws:
                    gateway = Gateway(ws, state, lang)
                    try:
                        await gateway.open()
                        await relay(gateway, reader, writer, options, lang)
                    finally:
                        await gateway.stop()
        except (BridgeError, OSError, ValueError, TimeoutError, WebSocketException) as exc:
            if authenticated:
                status = exc.status if isinstance(exc, BridgeError) else b"G"
                detail = str(exc) if isinstance(exc, BridgeError) else type(exc).__name__
                print(f"HaloWatch call ended: {detail}", file=sys.stderr, flush=True)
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
    print(f"HaloWatch voice bridge is listening on {options.bind}:{options.port}", flush=True)
    async with server:
        await server.serve_forever()


async def check(state, options):
    async with connect_gateway(options.gateway_url) as ws:
        gateway = Gateway(ws, state, "en")
        try:
            await gateway.open()
            print("OpenClaw authenticated and Realtime Talk relay methods are available.")
            if not (state / "device-token").exists():
                print("The Gateway used the shared token. Keep OPENCLAW_GATEWAY_TOKEN set when serving.")
        finally:
            await gateway.stop()


def provision(state, options):
    import serial

    host = host_name((state / "host").read_text().strip())
    ssid = (options.ssid or input("Wi-Fi network name: ")).encode("utf-8")
    password = getpass("Wi-Fi password, or Enter for an open network: ").encode("utf-8")
    if not 1 <= len(ssid) <= 32 or len(password) > 64 or b"\x00" in ssid + password:
        raise ValueError("Invalid Wi-Fi SSID or password length")
    fields = [ssid, password, host.encode("ascii"), str(options.port).encode("ascii"),
              (state / "watch-token").read_bytes().strip(), (state / "ca.pem").read_bytes()]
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
    print("Wi-Fi and HaloWatch bridge credentials saved over USB.")


def tcp_port(value):
    port = int(value)
    if not 1 <= port <= 65535:
        raise argparse.ArgumentTypeError("TCP port must be in the range 1–65535")
    return port


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--state", type=Path, default=Path.home() / ".halowatch-openclaw")
    commands = parser.add_subparsers(dest="command", required=True)
    setup = commands.add_parser("init", help="create a per-bridge device identity and TLS certificate")
    setup.add_argument("--host", required=True, help="hostname or IPv4 address reachable from the watch")
    usb = commands.add_parser("provision", help="send Wi-Fi and bridge settings to the watch over USB")
    usb.add_argument("--serial", required=True)
    usb.add_argument("--ssid")
    usb.add_argument("--port", type=tcp_port, default=8765)
    check_cmd = commands.add_parser("check", help="authenticate the bridge with your OpenClaw Gateway")
    serve_cmd = commands.add_parser("serve", help="accept authenticated HaloWatch calls")
    for subcommand in (check_cmd, serve_cmd):
        subcommand.add_argument("--gateway-url", default="ws://127.0.0.1:18789")
    serve_cmd.add_argument("--session", default="agent:main:halowatch", help="OpenClaw session key")
    serve_cmd.add_argument("--provider", help="override the Gateway's configured realtime provider")
    serve_cmd.add_argument("--bind", default="0.0.0.0")
    serve_cmd.add_argument("--port", type=tcp_port, default=8765)
    options = parser.parse_args()
    try:
        if options.command == "init":
            initialize(options.state, options.host)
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
        print(f"HaloWatch bridge: {detail}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
