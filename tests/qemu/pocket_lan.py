"""Exercise the actual S3 key-generation task, BLE enrollment and NVS.
No radio, host network, real bond or user key is used in this test."""
import hashlib
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
from smoke import Machine, QEMU, image


def run(folder):
    sim = QEMU / "test-firmware"
    flash = folder / "dock.bin"
    image(flash, sim)
    with flash.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MBKBLE01")
    client = subprocess.run([
        "openssl", "req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
        "-sha256", "-nodes", "-x509", "-days", "1", "-subj", "/CN=Mica Pocket",
        "-keyout", str(folder / "phone.key"), "-outform", "DER",
    ], check=True, capture_output=True).stdout
    assert 0 < len(client) <= 512
    for boot in range(2):
        path = folder / f"radio{boot}.sock"
        with socket.socket(socket.AF_UNIX) as listener:
            listener.bind(str(path))
            listener.listen(1)
            listener.settimeout(30)
            with Machine(flash, sim, deterministic=True, uart1=path) as vm:
                vm.wait(lambda: "MICA USB READY" in vm.trace(), seconds=90)
                peer, _ = listener.accept()
                with peer, peer.makefile("rb") as stream:
                    peer.settimeout(25)
                    def reply(prefix):
                        for _ in range(64):
                            raw = stream.readline(372).strip()
                            assert raw, "Guest disconnected"
                            if raw.startswith(prefix):
                                return raw
                        raise AssertionError("Missing GATT response")

                    def send(data):
                        peer.sendall(data + b"\n")
                        assert reply(b"A") == b"A0"

                    def write(data):
                        send(b"W" + data.hex().encode())

                    def report(kind):
                        return bytes.fromhex(reply(b"N" + kind.hex().encode())[1:].decode())

                    try:
                        send(b"bond")
                        write(b"&?")
                        status = report(b"&S")
                        if boot:
                            assert status[2] == 128 + 55
                            write(b"&=" + bytes([50]))
                            assert report(b"&S")[2] == 50
                            print("MICA POCKET LAN PASS persisted threshold and opt-out on S3")
                            continue
                        assert status[2] == 50 and not status[3] & 2
                        for at in range(0, len(client), 165):
                            write(b"&+" + struct.pack("<BHH", 55, len(client), at) + client[at:at+165])
                        keys = report(b"&K")
                        assert len(keys) == 98 and keys[2:34] == hashlib.sha256(client).digest()
                        assert any(keys[34:66]) and any(keys[66:98])
                        status = report(b"&S")
                        assert status[2] == 128 + 55 and status[3] & 2
                        print("MICA POCKET LAN PASS S3 BLE provisioning, mbedTLS identity, NVS")
                    except BaseException:
                        print(vm.trace()[-1200:])
                        raise


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as root:
        run(Path(root))
