#!/usr/bin/env python3
"""Exercise the ESP-IDF upload, TLS, NVS and LittleFS on both boots of one test image."""
import asyncio
from hashlib import md5, sha256
import io
from pathlib import Path
import re
import secrets
import ssl
import struct
import sys
import tempfile
import threading
import time
import wave
from wsgiref.simple_server import make_server

from cryptography import x509
from cryptography.hazmat.primitives import serialization
from check import ROOT, Quiet, collection

sys.path.insert(0, str(ROOT / "tests/net"))
sys.path.insert(0, str(ROOT / "tests/qemu"))
sys.path.insert(0, str(ROOT / "tools/openclaw"))
from bridge import new_authority
from opaque_tcp import tunnel
from smoke import Machine, QEMU, image


def trust_bundle(pem):
    # ESP-IDF 5.5.5 bundle with a single offset, distinguished name and SPKI.
    cert = x509.load_pem_x509_certificate(pem)
    key = cert.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
    name = cert.subject.public_bytes()
    return struct.pack("<IHH", 4, len(name), len(key)) + name + key


def small_volume(output):
    """Limit the LittleFS partition in a disposable guest only, keeping the 96 KiB reserve."""
    # The ESP partition table consists of 32-byte entries and a final
    # format-mandated MD5 record. Keep the offset and every other entry.
    output.seek(0x8000)
    table = bytearray(output.read(0x1000))
    entries = range(0, len(table), 32)
    end, = [i for i in entries if table[i:i+2] == b"\xeb\xeb"]
    pos, = [i for i in entries if table[i+12:i+28].rstrip(b"\0") == b"recordings"]
    assert pos < end and table[end+16:end+32] == md5(table[:end], usedforsecurity=False).digest()
    assert struct.unpack_from("<II", table, pos+4) == (0x1010000, 0xFE0000)
    struct.pack_into("<I", table, pos+8, 35 * 4096)
    table[end+16:end+32] = md5(table[:end], usedforsecurity=False).digest()
    output.seek(0x8000)
    output.write(table)


async def run(root, reserve):
    folder = root / "files"
    notes = folder / "Notes"
    notes.mkdir(parents=True)
    secret = secrets.token_hex(18)
    dav = collection(folder, secret)
    requests = []
    captured = {}
    fault = False

    def serve(env, start_response):
        nonlocal fault
        name = env["PATH_INFO"]
        method = env["REQUEST_METHOD"]
        assert name.startswith("/Notes/Mica-") and method in ("GET", "PUT")
        requests.append((method, name))
        if method == "PUT":
            assert env["HTTP_IF_NONE_MATCH"] == "*"
            length = int(env["CONTENT_LENGTH"])
            assert 0 < length < 200000
            data = env["wsgi.input"].read(length)
            assert len(data) == length
            env["wsgi.input"] = io.BytesIO(data)
        # One corrupted read of a successfully stored Ogg. The device must
        # detect a same-length mismatch, retain its original and then retry
        # without sending another PUT for either the audio or the markers.
        remote = notes / Path(name).name
        if not fault and method == "GET" and name.endswith(".ogg") and remote.is_file():
            fault = True
            content = bytearray(remote.read_bytes())
            content[-1] ^= 1
            start_response("200 OK", [("Content-Type", "audio/ogg"), ("Content-Length", str(len(content)))])
            return [bytes(content)]
        return dav(env, start_response)

    new_authority(root, "127.0.0.1")
    ca = trust_bundle((root / "ca.pem").read_bytes())
    policy = b"MAB1000000002d\n\nhttps://127.0.0.1:8123/Notes/\nlab\n" + secret.encode()
    sim = QEMU / "test-firmware"
    path = root / "flash.bin"
    image(path, sim)
    with path.open("r+b") as output:
        if reserve:
            small_volume(output)
        output.seek(0x910000)
        output.write(b"MICADAV1" + struct.pack("<II", int(time.time()), len(policy)) + policy)
        output.seek(0x910000 + 2044)
        output.write(struct.pack("<I", reserve))
        output.write(struct.pack("<I", len(ca)) + ca)

    with make_server("127.0.0.1", 0, serve, handler_class=Quiet) as web:
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(root / "server.pem", root / "server-key.pem")
        web.socket = tls.wrap_socket(web.socket, server_side=True)
        thread = threading.Thread(target=web.serve_forever, daemon=True)
        thread.start()
        socket_path = root / "opaque.sock"
        server = await asyncio.start_unix_server(lambda r, w: tunnel(r, w, web.server_port), path=socket_path)
        try:
            async with server:
                for stereo in range(2):
                    with Machine(path, sim, uart1=socket_path) as vm:
                        try:
                            def passed():
                                if "GDMA buffer" in vm.err.read_text(errors="replace"):
                                    raise RuntimeError("The ESP32-S3 QEMU build needs tests/qemu/esp32s3-gdma.patch")
                                return "MICA DAV PASS" in vm.trace()
                            await asyncio.to_thread(vm.wait, passed, 240)
                            trace = vm.trace()
                            assert f"stress reserve KiB={reserve}" in trace
                            assert secret not in trace and f"stereo={stereo} high={1+stereo}" in trace
                            assert ("bad readback kept source" in trace) == (stereo == 0)
                            frames, = re.findall(r"MICA DAV finalized frames=(\d+)", trace)
                            captured[stereo] = int(frames)
                            assert trace.count("MICA DAV worker") == 2-stereo
                            if reserve and stereo:
                                assert "MICA DAV recorder full, original intact" in trace
                                assert re.search(r"MICA DAV finalized frames=\d+ marks=0 free=0\b", trace)
                                assert re.search(r"MICA DAV PASS stereo=1 high=2 free=32768\b", trace)
                            for stack, low in re.findall(r"stack=(\d+) internal=\d+ low=(\d+)", trace):
                                assert int(stack) > 1024 and int(low) > 4096
                        finally:
                            print("\n".join(line for line in vm.trace().splitlines() if "MICA DAV" in line), flush=True)
        finally:
            await asyncio.to_thread(web.shutdown)
            thread.join()
    assert fault and len(requests) == 11, requests
    assert len(list(notes.iterdir())) == 3
    for ext, ident in [("ogg", "001"), ("wav", "002")]:
        sound, = notes.glob("*." + ext)
        audio = sound.read_bytes()
        times = sound.with_suffix(".marks.txt")
        if ext == "ogg":
            markers = times.read_bytes()
            assert audio.startswith(b"OggS") and b"OpusHead" in audio
            # The last Opus granule position uses 48 kHz. The mic uses 24 kHz.
            last = audio.rindex(b"OggS")
            assert struct.unpack_from("<Q", audio, last + 6)[0] == 2 * captured[0]
            assert re.fullmatch(rb"\d+\n", markers) and int(markers) >= 200
        else:
            assert not times.exists()
            markers = b""
            with wave.open(str(sound), "rb") as wav:
                assert wav.getnchannels() == 2 and wav.getframerate() == 24000
                assert wav.getnframes() == captured[1] >= 7680
                assert len(wav.readframes(captured[1])) == captured[1] * 4
        digest = sha256(sha256(markers).digest() + sha256(audio).digest()).hexdigest()
        assert sound.name.endswith("-R" + ident + "-" + digest + "." + ext)
        assert requests.count(("PUT", "/Notes/" + sound.name)) == 1
    print("Xtensa ↔ WsgiDAV · ESP-IDF TLS, mark, failed verification, retry, reclamation, NVS, LittleFS rollback guard and stereo after cold reboot OK")


if __name__ == "__main__":
    for pressure in (0, 40):
        with tempfile.TemporaryDirectory(prefix="mica-dav-") as directory:
            asyncio.run(run(Path(directory), pressure))
