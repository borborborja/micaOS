#!/usr/bin/env python3
"""Exercise the watch repository over real TLS. No host BLE, USB or external network."""
import asyncio
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import re
import ssl
import struct
import tempfile
import threading
import time
from pathlib import Path

from online import authority, new_authority, tunnel
from smoke import Machine, QEMU, QemuHostCrash, ROOT, image


async def run(root):
    folder=ROOT/"catalogue"
    index=(folder/"index.micarepo").read_bytes()
    digest=index.splitlines()[1].decode().split("|")[5]
    face=(folder/"data"/(digest+".bin")).read_bytes()
    requests=[]
    cancelled=threading.Event()
    class Server(BaseHTTPRequestHandler):
        protocol_version="HTTP/1.1"
        def log_message(self,*args):pass
        def do_GET(self):
            n=len(requests)+1
            requests.append(self.path)
            expected=("0"+digest[1:]) if n==8 else digest
            assert self.path==("/team/index.micarepo" if n<=5 else f"/team/data/{expected}.bin")
            assert self.headers["Accept-Encoding"]=="identity"
            assert "Cookie" not in self.headers and "Authorization" not in self.headers
            if n==1:
                self.send_response(302)
                self.send_header("Location","/do-not-follow")
                self.send_header("Content-Length","0")
                self.end_headers();return
            self.send_response(200)
            self.send_header("Content-Type","application/octet-stream")
            self.send_header("Connection","close")
            data=index if n<=5 else face
            if n==2:data=b"MICA-REPO|1|Empty\n"
            if n==7:data=face[:-1]+bytes([face[-1]^1])
            if n==10:
                # The guest cancels a real transfer after reporting progress.
                # Hold the last bytes until then so both CPUs see the same case.
                self.send_header("Content-Length",str(len(data)))
                self.end_headers()
                self.wfile.write(data[:4096])
                cancelled.wait(15)
                return
            if n in (5,9,11):
                self.send_header("Transfer-Encoding","chunked")
                self.end_headers()
                for offset in range(0,len(data),411):
                    part=data[offset:offset+411]
                    self.wfile.write(f"{len(part):x}\r\n".encode()+part+b"\r\n")
                self.wfile.write(b"0\r\n\r\n")
            else:
                self.send_header("Content-Length",str(20481 if n==3 else len(data)))
                self.end_headers()
                if n!=3:self.wfile.write(data[:900] if n==6 else data)
    new_authority(root,"127.0.0.1")
    ca=authority((root/"ca.pem").read_bytes())
    sim=QEMU/"test-firmware"
    path=root/"flash.bin"
    image(path,sim)
    with path.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MICAREP1"+struct.pack("<I",int(time.time())))
        output.seek(0x910000+2048)
        output.write(struct.pack("<I",len(ca))+ca)
    with ThreadingHTTPServer(("127.0.0.1",0),Server) as web:
        tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(root/"server.pem",root/"server-key.pem")
        web.socket=tls.wrap_socket(web.socket,server_side=True)
        thread=threading.Thread(target=web.serve_forever,daemon=True)
        thread.start()
        socket=root/"repo.sock"
        server=await asyncio.start_unix_server(lambda r,w:tunnel(r,w,web.server_port),path=socket)
        try:
            async with server:
                # Keep the guest timers independent of host scheduling while the
                # flash writer and the HTTPS worker contend on the two cores.
                with Machine(path,sim,deterministic=True,uart1=socket) as vm:
                    try:
                        # TLS, flash and the UI all share an emulated CPU. Bound
                        # each phase separately so a slow runner can progress
                        # while a stuck transfer is still detected promptly.
                        for step in range(10):
                            marker=f"MICA REPO step={step} phase="
                            await asyncio.to_thread(vm.wait,lambda:marker in vm.trace(),90)
                        await asyncio.to_thread(vm.wait,lambda:"MICA REPO cancelled in flight at " in vm.trace(),90)
                        assert len(requests)==10,requests
                        cancelled.set()
                        await asyncio.to_thread(vm.wait,lambda:"MICA REPO installed and selected" in vm.trace(),120)
                        vm.request("stop")
                        assert len(requests)==11,requests
                        cases=re.findall(r"MICA REPO stack=(\d+) low=(\d+)",vm.trace())
                        assert len(cases)==11 and all(int(stack)>1024 and int(low)>4096 for stack,low in cases),cases
                    finally:
                        print("\n".join(line for line in vm.trace().splitlines() if "MICA " in line)[-1750:],flush=True)
        finally:
            cancelled.set()
            await asyncio.to_thread(web.shutdown)
            thread.join()
    with Machine(path,sim,deterministic=True) as vm:
        vm.wait(lambda:"MICA REPO cold boot, detached and uninstalled offline" in vm.trace(),90)
    print("MICA REPO PASS · TLS, chunked, redirect, damaged, SHA-256, consent, activation, cold boot, removal",flush=True)


if __name__=="__main__":
    if not __debug__:raise SystemExit("Assertions required")
    for attempt in range(2):
        try:
            with tempfile.TemporaryDirectory() as work:
                asyncio.run(run(Path(work)))
            break
        except QemuHostCrash:
            if attempt:raise
            print("QEMU host crashed. Repeating on fresh flash.",flush=True)
