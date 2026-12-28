#!/usr/bin/env python3
"""Watch -> HTTPS -> inactive partition -> approval -> real image -> power cut."""
import asyncio
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import re
import ssl
import struct
import sys
import tempfile
import threading
import time
from pathlib import Path

from cryptography import x509
from cryptography.hazmat.primitives import serialization
from smoke import APP, BUILD, Machine, QEMU, QemuHostCrash, ROOT, image, symbols

sys.path.insert(0,str(ROOT/"tests/net"))
sys.path.insert(0,str(ROOT/"tools/openclaw"))
from bridge import new_authority
from opaque_tcp import tunnel

def authority(pem):
    cert=x509.load_pem_x509_certificate(pem)
    key=cert.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)
    name=cert.subject.public_bytes()
    return struct.pack("<IHH",4,len(name),len(key))+name+key

async def run(root):
    blob=(BUILD/"installer/latest.mica").read_bytes()
    app=(BUILD/"firmware"/(APP+".bin")).read_bytes()
    assert blob[132:]==app and blob[16:48]==hashlib.sha256(app).digest()
    fingerprint=blob[16:24].hex()
    attempts=[]
    class Latest(BaseHTTPRequestHandler):
        def log_message(self,*args):pass
        def do_GET(self):
            n=len(attempts)+1
            r=self.headers.get("Range","")
            assert self.path=="/latest.mica" and r==("" if n in (8,10,12,14,16) else "bytes=0-131")
            assert "Cookie" not in self.headers and "Authorization" not in self.headers
            attempts.append(n)
            print("GET",n,r or "whole",flush=True)
            data=blob[:132] if r else blob
            if n==1:
                self.send_error(404);return
            if n==4:
                self.send_response(302)
                self.send_header("Location","/do-not-follow")
                self.send_header("Content-Length","0")
                self.end_headers();return
            if n==12:data=blob[:-1]+bytes([blob[-1]^1]) # correct envelope, incorrect body
            if n in (3,8):
                data=data[:60]+bytes([data[60]^1])+data[61:132]
            # Exercise servers which ignore Range without having to send
            # 2.7 MB into the UART after the watch closes the connection.
            fallback=n==2
            self.send_response(206 if r and not fallback else 200)
            self.send_header("Content-Type","application/octet-stream")
            self.send_header("Content-Length",str(132 if r and not fallback else len(blob)))
            self.send_header("Connection","close")
            if r and not fallback:self.send_header("Content-Range",f"bytes 0-131/{len(blob)+(n==5)}")
            self.end_headers()
            self.wfile.write(data[:4096] if n==10 else data)
    new_authority(root,"127.0.0.1")
    ca=authority((root/"ca.pem").read_bytes())
    sim=QEMU/"test-firmware"
    path=root/"flash.bin"
    image(path,sim)
    with path.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MICAOTA1"+struct.pack("<I",int(time.time())))
        output.seek(0x910000+2048)
        output.write(struct.pack("<I",len(ca))+ca)
    with ThreadingHTTPServer(("127.0.0.1",0),Latest) as web:
        tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(root/"server.pem",root/"server-key.pem")
        web.socket=tls.wrap_socket(web.socket,server_side=True)
        thread=threading.Thread(target=web.serve_forever,daemon=True)
        thread.start()
        socket=root/"ota.sock"
        server=await asyncio.start_unix_server(lambda r,w:tunnel(r,w,web.server_port),path=socket)
        try:
            async with server:
                release=symbols(BUILD/"firmware")
                # The ESP32-S3 guest can bring down QEMU's multi-threaded
                # TCG before the first GET. Use the same instruction-counted
                # clock as the boot/rollback suite, keeping both guest cores.
                with Machine(path,sim,deterministic=True,uart1=socket) as vm:
                    async def until(text,seconds):
                        await asyncio.to_thread(vm.wait,lambda:text in vm.trace(),seconds)
                    try:
                        await until("MICA OTA NET interruption left app0 selected",150)
                        await until("MICA OTA NET payload tamper detected before boot selection",370)
                        await until("MICA OTA NET verified, cancellation kept app0",370)
                        with path.open("rb") as f:
                            f.seek(0x490000)
                            assert f.read(len(app))==app
                        await until(f"MICA OTA NET approve {fingerprint} size={len(app)}",370)
                        assert len(attempts)==16
                        cases=re.findall(r"phase=\d+ stack=(\d+) low=(\d+)",vm.trace())
                        assert len(cases)==16 and all(int(stack)>1024 and int(low)>4096 for stack,low in cases),cases
                        await asyncio.to_thread(vm.wait,lambda:vm.trace().count("SPI_FLASH_BOOT")>=2,45)
                        vm.sym=release
                        await asyncio.to_thread(vm.wait,lambda:vm.read("rtc_stage")>=2 and vm.read("Mica::otaPending")&255==1,45)
                        vm.request("stop")
                        print("Verified byte-identical app1 and unmodified release boot. Cutting power before validation.")
                    finally:
                        print("\n".join(line for line in vm.trace().splitlines() if "MICA " in line)[-2300:],flush=True)
        finally:
            await asyncio.to_thread(web.shutdown)
            thread.join()
    with Machine(path,sim,deterministic=True) as vm:
        vm.wait(lambda:"MICA OTA NET rollback retains settings" in vm.trace())
    print("MICA OTA NET PASS · TLS, ranges, incomplete and corrupted files, cancellation, approval, restart and rollback",flush=True)

def run_with_fresh_flash():
    with tempfile.TemporaryDirectory() as work:
        asyncio.run(run(Path(work)))


if __name__=="__main__":
    if not __debug__:raise SystemExit("Assertions required")
    try:
        try:
            run_with_fresh_flash()
        except QemuHostCrash as failure:
            print(f"{failure}\nQEMU crashed on the host. Retrying once with a fresh flash image.", flush=True)
            run_with_fresh_flash()
    except QemuHostCrash as failure:
        print(failure, file=sys.stderr)
        sys.exit(75)
