"""Mutual TLS and phone framing against the same mbedTLS server as the watch."""
import contextlib
import os
from pathlib import Path
import socket
import ssl
import struct
import subprocess
import sys
import tempfile


def identity(path, name):
    key, cert = path / (name + ".key"), path / (name + ".pem")
    subprocess.run(["openssl", "req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
                    "-sha256", "-nodes", "-x509", "-days", "1", "-subj", "/CN=Mica Pocket",
                    "-keyout", key, "-out", cert], check=True, stderr=subprocess.PIPE)
    return cert, key


@contextlib.contextmanager
def watch(binary, client, port=0):
    with subprocess.Popen([binary, "--fixture", str(port)], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            proc.stdin.write(struct.pack("!H", len(client)) + client)
            proc.stdin.flush()
            number, n = struct.unpack("!HH", proc.stdout.read(4))
            leaf = proc.stdout.read(n)
            assert len(leaf) == n and n > 0

            def press(value):
                proc.stdin.write(value)
                proc.stdin.flush()

            yield number, leaf, press
        finally:
            if proc.poll() is None:
                proc.stdin.close()
                try:
                    proc.wait(12)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    raise
            assert proc.returncode == 0, proc.returncode


def exact(stream, n):
    result = b""
    while len(result) < n:
        part = stream.recv(n - len(result))
        if not part:
            raise EOFError()
        result += part
    return result


def frame(stream):
    kind, length = exact(stream, 2)
    return bytes([kind]), exact(stream, length)


def wait(stream, kind, prefix=b""):
    for _ in range(60):
        event, body = frame(stream)
        if event == kind and body.startswith(prefix):
            return body
        assert event == b"N", (event, body)
    raise AssertionError("excess notifications")


def check(binary):
    with tempfile.TemporaryDirectory() as root:
        good, other = (identity(Path(root), n) for n in ("phone", "other"))
        der = ssl.PEM_cert_to_DER_cert(good[0].read_text())
        with watch(binary, der) as (port, server, press):
            def connect(client, correct_server=True):
                ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
                ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
                ctx.load_verify_locations(cadata=ssl.DER_cert_to_PEM_cert(server if correct_server else der))
                if client:
                    ctx.load_cert_chain(*client)
                sock = socket.create_connection(("127.0.0.1", port), timeout=5)
                try:
                    return ctx.wrap_socket(sock, server_hostname="Mica")
                except BaseException:
                    sock.close()
                    raise

            for who, match in [(None, True), (other, True), (good, False)]:
                try:
                    with connect(who, match) as tls:
                        frame(tls)
                except (OSError, EOFError):
                    continue
                raise AssertionError("unauthorized endpoint accepted")
            with connect(good) as tls:
                assert frame(tls) == (b"R", b"\x00")
                tls.sendall(b"W\x02H?")  # command before claiming a route
                try:
                    frame(tls)
                except (OSError, EOFError):
                    pass
                else:
                    raise AssertionError("missing grant accepted")
            with connect(good) as tls:
                assert frame(tls) == (b"R", b"\x00")
                tls.sendall(b"G\x00")
                assert frame(tls) == (b"G", b"\x00")

                def send(p, ok=True):
                    data = b"W" + bytes([len(p)]) + p
                    tls.sendall(data[:1])
                    tls.sendall(data[1:])
                    result = wait(tls, b"A")
                    assert (result == b"\x00") == ok, (p, result)

                send(b"T1780000000")
                send(b"&?")
                status = wait(tls, b"N", b"&S")
                assert status[2] == 178 and status[3] & 7 == 7
                send(b"H1432:Lluna")
                assert wait(tls, b"N", b"H") == b"H1432:Lluna"
                send(b"v1")
                send(b"Y0", False)
                press(b"l")
                wait(tls, b"N", b"S111")
                send(b"^P")
                send(b"T1780000001", False)
                send(b"&-", False)
                send(b"S?")
                wait(tls, b"N", b"S111")
                press(b"f")
                assert wait(tls, b"N", b"&S")[9] == 100
                tls.sendall(b"P\x00")
                assert wait(tls, b"P") == b"\x00"
                press(b"-")
                try:
                    while True:
                        frame(tls)
                except (EOFError, ConnectionResetError, ssl.SSLError):
                    pass
    print("Pocket mTLS · both pins, single owner, fragmented frames, lock, heartbeat, full charge and USB removal OK")


if __name__ == "__main__":
    check(os.path.abspath(sys.argv[1]))
