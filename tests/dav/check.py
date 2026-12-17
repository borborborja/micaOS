"""Exercise the production WebDAV uploader against an isolated TLS collection.
No credentials, requests or certificates from the user's system are needed.
"""
from pathlib import Path
from wsgiref.simple_server import make_server, WSGIRequestHandler
from wsgidav.wsgidav_app import WsgiDAVApp
import hashlib
import io
import os
import ssl
import subprocess
import tempfile
import threading
import wave

ROOT = Path(__file__).resolve().parents[2]


class Quiet(WSGIRequestHandler):
    def log_message(self, *args):
        pass


def collection(folder, secret):
    return WsgiDAVApp({
        "provider_mapping": {"/": str(folder)},
        "http_authenticator": {"accept_basic": True, "accept_digest": False, "default_to_digest": False},
        "simple_dc": {"user_mapping": {"*": {"lab": {"password": secret}}}},
        "logging": {"enable": False}, "verbose": 0,
    })


def run(root):
    folder = root / "files"
    notes = folder / "Mica Àudio"
    notes.mkdir(parents=True)
    config_path = root / "test.cnf"
    config_path.write_text("[req]\ndistinguished_name=dn\nx509_extensions=ext\n[dn]\n[ext]\n"
                           "subjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:TRUE\n"
                           "keyUsage=critical,keyCertSign,digitalSignature,keyEncipherment\nsubjectKeyIdentifier=hash\n")
    ca = root / "ca.pem"
    key = root / "key.pem"
    subprocess.run(["openssl", "req", "-newkey", "rsa:2048", "-nodes", "-x509", "-days", "1",
                    "-subj", "/CN=dav-test", "-config", str(config_path),
                    "-keyout", str(key), "-out", str(ca)], check=True, capture_output=True)
    secret = "local-webdav-fixture"
    dav = collection(folder, secret)
    requests = []

    def fixture(env, start_response):
        method = env["REQUEST_METHOD"]
        path = env["PATH_INFO"]
        requests.append((method, path))
        assert method in {"GET", "PUT"}
        if method == "PUT":
            assert env["HTTP_IF_NONE_MATCH"] == "*"
            size = int(env["CONTENT_LENGTH"])
            assert 0 < size <= 20000000
            env["wsgi.input"] = io.BytesIO(env["wsgi.input"].read(size))
            assert env["CONTENT_TYPE"] == ("audio/ogg" if path.endswith(".ogg") else
                                           "audio/wav" if path.endswith(".wav") else "text/plain")
        if path.startswith("/redirect/"):
            start_response("307 Temporary Redirect", [("Location", "/elsewhere/")])
            return []
        return dav(env, start_response)

    with make_server("127.0.0.1", 0, fixture, handler_class=Quiet) as server:
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(str(ca), str(key))
        server.socket = tls.wrap_socket(server.socket, server_side=True)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        base = f"https://127.0.0.1:{server.server_port}"
        ogg = ROOT / "build" / "test.ogg"
        stereo = root / "stereo.wav"
        with wave.open(str(stereo), "wb") as w:
            w.setparams((2, 2, 24000, 0, "NONE", "NONE"))
            w.writeframes(b"\x10\x01\x33\x02" * 80000)

        def transfer(file=ogg, path="/Mica%20%C3%80udio/", password=secret, expected=0, drop=False, trust=True):
            flags = dict(os.environ, MICA_TEST_CA=str(ca if trust else root / "missing.pem"))
            if drop:
                flags["MICA_DROP_DAV"] = "1"
            kind = "4" if file == stereo else "2"
            result = subprocess.run([str(ROOT / "build/dav-copy"), base + path, password, kind,
                                     str(file), str(expected)], env=flags, text=True, stdout=subprocess.PIPE,
                                    check=True, timeout=30)
            sha = lambda data: hashlib.sha256(data).digest()
            proof = sha(sha(b"" if kind == "4" else b"250\n2200\n") + sha(file.read_bytes())).hex()
            assert result.stdout.strip() == ("0" * 64 if expected else proof)
            return proof

        try:
            transfer(trust=False, expected=6)
            assert not requests
            transfer(password="wrong", expected=7)
            transfer(path="/missing/", expected=8)
            transfer(path="/redirect/", expected=9)
            assert not any(path.startswith("/elsewhere") for _, path in requests)
            assert not list(notes.iterdir())
            proof = transfer()
            audio = notes / f"Mica-1780000000-R214-{proof}.ogg"
            markers = audio.with_suffix(".marks.txt")
            assert audio.read_bytes() == ogg.read_bytes()
            assert markers.read_bytes() == b"250\n2200\n"
            assert len(list(notes.iterdir())) == 2
            requests.clear()
            transfer()
            assert [method for method, _ in requests] == ["GET", "GET"]
            markers.write_bytes(b"250\n2300\n")
            transfer(expected=10)
            assert markers.read_bytes() == b"250\n2300\n"
            markers.write_bytes(b"250\n2200\n")
            audio.write_bytes(ogg.read_bytes()[:-1])
            transfer(expected=10)
            assert audio.read_bytes() == ogg.read_bytes()[:-1]
            transfer(stereo, drop=True, expected=14)
            assert not list(notes.glob("*.wav"))
            proof = transfer(stereo)
            assert (notes / f"Mica-1780000000-R214-{proof}.wav").read_bytes() == stereo.read_bytes()
            assert not list(notes.glob("*R214-" + proof + ".marks.txt"))
            # A stereo clip can use nearly the entire 15.875 MiB volume.
            # Reuse the ID with new audio, then simulate losing the receipt.
            requests.clear()
            with wave.open(str(stereo), "wb") as w:
                w.setparams((2, 2, 24000, 0, "NONE", "NONE"))
                for i in range(250):
                    w.writeframesraw(bytes([i, 1, 0x33, 2]) * 16320)
            large = transfer(stereo)
            assert large != proof and stereo.stat().st_size == 16320044
            assert (notes / f"Mica-1780000000-R214-{large}.wav").read_bytes() == stereo.read_bytes()
            assert transfer(stereo) == large
            assert [method for method, _ in requests] == ["GET", "PUT", "GET", "GET"]
            assert len(list(notes.glob("*.wav"))) == 2
            print("WebDAV · WsgiDAV TLS, Ogg, WAV up to 16320044 bytes, marks, SHA-256, 401, missing folder, TLS trust, "
                  "redirect refusal, retry, partial write, same-length corruption and truncation OK")
        finally:
            server.shutdown()
            thread.join()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="mica-dav-") as work:
        run(Path(work))
