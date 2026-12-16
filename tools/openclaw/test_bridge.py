"""Exercise the HaloWatch bridge through real TLS and an in-process OpenClaw protocol peer."""

import asyncio
import base64
import hashlib
import json
import os
import socket
import ssl
import struct
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path
from types import SimpleNamespace

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
from websockets.asyncio.server import serve
from websockets.exceptions import ConnectionClosedOK

import bridge

pcm = struct.pack("<960h", *([3842] * 960))
observed = []
mode = "ok"

def unb64(value):
    return base64.urlsafe_b64decode(value + "=" * (-len(value) % 4))

async def mock_gateway(peer):
    challenge = {"nonce": "test-nonce", "ts": 1234567899876}
    await peer.send(json.dumps({"type": "event", "event": "connect.challenge", "payload": challenge}))
    while True:
        try:
            req = json.loads(await peer.recv())
        except ConnectionClosedOK:
            return
        method, params = req["method"], req["params"]
        observed.append(method)
        async def ok(payload):
            await peer.send(json.dumps({"type": "res", "id": req["id"], "ok": True, "payload": payload}))
        async def event(**payload):
            await peer.send(json.dumps({"type": "event", "event": "talk.event", "payload": {"relaySessionId": "voice-session-test", **payload}}))
        if method == "connect":
            client, device = params['client'], params['device']
            raw_key = unb64(device['publicKey'])
            assert hashlib.sha256(raw_key).hexdigest() == device['id']
            assert params["scopes"] == ["operator.talk","operator.read"]
            token = params['auth'].get('deviceToken') or params['auth']['token']
            signed = "|".join(("v3", device['id'], client['id'], client['mode'], params['role'],
                               "operator.talk,operator.read", str(challenge['ts']), token, challenge['nonce'],
                               client['platform'], client['deviceFamily']))
            Ed25519PublicKey.from_public_bytes(raw_key).verify(unb64(device['signature']), signed.encode())
            if mode == "pair":
                await peer.send(json.dumps({"type": "res", "id": req["id"], "ok": False,
                                             "error": {"code": "NOT_PAIRED", "details": {"code": "PAIRING_REQUIRED"}}}))
                return
            assert token in ('initial-test-token', 'issued-device-token')
            await ok({"type": "hello-ok", "auth": {"deviceToken": "issued-device-token"}, "features": {
                "methods": ["talk.session.create", "talk.session.close", "talk.session.appendAudio", "talk.session.acknowledgeMark"],
                "capabilities": ["talk-session-close-disposition"],
            }})
        elif method == "talk.session.create":
            assert params['language'] == 'ca' and params['brain'] == 'agent-consult'
            assert params['mode'] == 'realtime' and params['transport'] == 'gateway-relay'
            if mode == "provider":
                await peer.send(json.dumps({"type": "res", "id": req["id"], "ok": False,
                                             "error": {"code": "UNAVAILABLE"}}))
                continue
            await event(type="ready", talkEvent={"type": "session.ready"})
            await ok({"sessionId": "voice-session-test", "audio": {"inputEncoding": "pcm16",
                      "outputEncoding": "pcm16", "inputSampleRateHz": 24000, "outputSampleRateHz": 24000}})
        elif method == "talk.session.appendAudio":
            assert params['sessionId'] == 'voice-session-test'
            assert base64.b64decode(params['audioBase64']) == pcm
            await ok({"ok": True})
            if mode == "disconnect":
                return
            await event(type="transcript", role="user", text="Bon dia!", final=True)
            await event(type="responseStarted")
            await event(type="transcript", role="assistant", text="Hola!", final=True)
            await event(type="audio", audioBase64=base64.b64encode(pcm * 2).decode())
            await event(type="mark", markName="mark-1")
            await event(type="audioDone")
        elif method == "talk.session.acknowledgeMark":
            assert params["markName"] == "mark-1"
            await ok({"ok": True})
            await asyncio.sleep(.2)
            await event(type="clear")
        elif method == "talk.session.close":
            assert params["disposition"] == "detach"
            await ok({"ok": True})
            return

async def until(reader, desired):
    while True:
        kind, data = await asyncio.wait_for(bridge.read_frame(reader), 5)
        if kind in desired:
            return kind, data

def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]

async def test(state):
    global mode
    bridge.initialize(state, '127.0.0.1')
    tls = ssl.create_default_context(cafile=str(state / "ca.pem"))
    token = (state / "watch-token").read_bytes()
    port = free_port()
    async with serve(mock_gateway, "127.0.0.1", 0) as gateway:
        gw_port = gateway.sockets[0].getsockname()[1]
        options = SimpleNamespace(gateway_url=f"ws://127.0.0.1:{gw_port}", bind="127.0.0.1", port=port,
                                  provider=None, session="agent:main:halowatch")
        task = asyncio.create_task(bridge.serve(state, options))
        await asyncio.sleep(.1)

        async def login(auth=token):
            reader, writer = await asyncio.open_connection("127.0.0.1", port, ssl=tls)
            await bridge.send_frame(writer, b"L", b"1\n" + auth + b"\nca")
            return reader, writer
        reader, writer = await login(b"wrong")
        assert await until(reader, b"E") == (b"E", b"A")
        writer.close()
        await writer.wait_closed()
        mode = "pair"
        reader, writer = await login()
        assert await until(reader, b"E") == (b"E", b"P")
        writer.close()
        await writer.wait_closed()
        mode = "provider"
        reader, writer = await login()
        assert await until(reader, b"E") == (b"E", b"T")
        writer.close()
        await writer.wait_closed()
        assert (state / "device-token").read_text() == "issued-device-token"
        assert (state / "gateway-origin").read_text() == options.gateway_url
        try:
            await bridge.Gateway(None, state, "ca", "wss://another.invalid").open()
        except bridge.BridgeError as exc:
            assert exc.status == b"P"
        else:
            raise AssertionError("Gateway mismatch should not use the saved device token")
        del os.environ["OPENCLAW_GATEWAY_TOKEN"]
        mode = "ok"
        reader, writer = await login()
        assert await until(reader, b"R") == (b"R", b"")
        busy_reader, busy_writer = await login()
        assert await until(busy_reader, b"E") == (b"E", b"B")
        busy_writer.close()
        await busy_writer.wait_closed()
        await bridge.send_frame(writer, b"M", pcm)
        assert await until(reader, b"U") == (b"U", b"Bon dia!")
        assert await until(reader, b"W") == (b"W", b"")
        assert await until(reader, b"A") == (b"A", b"Hola!")
        assert await until(reader, b"V") == (b"V", pcm)
        assert await until(reader, b"V") == (b"V", pcm)
        assert await until(reader, b"D") == (b"D", b"")
        assert await until(reader, b"X") == (b"X", b"")
        await bridge.send_frame(writer, b"C")
        assert await asyncio.wait_for(reader.read(), 5) == b""
        writer.close()
        await writer.wait_closed()
        assert "talk.session.close" in observed and "talk.session.acknowledgeMark" in observed
        mode = "disconnect"
        reader, writer = await login()
        assert await until(reader, b"R") == (b"R", b"")
        await bridge.send_frame(writer, b"M", pcm)
        assert await until(reader, b"E") == (b"E", b"G")
        writer.close()
        await writer.wait_closed()
        task.cancel()
        await asyncio.gather(task, return_exceptions=True)

class BridgeProtocolTest(unittest.IsolatedAsyncioTestCase):
    async def test_duplex_session(self):
        with tempfile.TemporaryDirectory() as state, patch.dict(os.environ, {
            "OPENCLAW_GATEWAY_TOKEN": "initial-test-token",
        }):
            await test(Path(state))


if __name__ == "__main__":
    unittest.main()
