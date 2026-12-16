#!/usr/bin/env python3
"""Exercise real C++ watch framing, mbedTLS and playback without an ESP32."""
import asyncio
import contextlib
import os
from pathlib import Path
import ssl
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/openclaw"))
import bridge


async def run(root):
    bridge.initialize(root,"127.0.0.1")
    bridge.initialize(root/"other","127.0.0.1")
    (root/"wrong.pem").write_bytes((root/"other"/"ca.pem").read_bytes())
    pcm=b"\x22\x01"*6117
    speech=b"\x0c\x53"*24000+b"\x15\x00"*12000
    answer="Ara són les cinc. " * 120
    (root/"mic.pcm").write_bytes(pcm)
    tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(root/"server.pem",root/"server-key.pem")
    nonce=(root/"watch-token").read_bytes()
    jobs=[]
    errors=[]

    async def exchange(reader,writer,mode):
        frame=lambda:bridge.read_frame(reader)
        async def send(kind,payload=b""):
            await bridge.send_frame(writer,kind,payload)
        kind,credentials=await frame()
        assert kind==b"L"
        if mode=="auth":
            assert nonce not in credentials
            await send(b"E",b"A")
            return
        assert credentials==(b"3\n"+nonce+b"\nca\ntext" if mode=="text" else b"2\n"+nonce+b"\nca")
        if mode=="invalid":
            writer.write(b"A\x08\x01")
            await writer.drain()
            return
        await send(b"R")
        assert await frame()==(b"P",b"")
        data=b""
        while True:
            kind,body=await frame()
            if kind==b"F":break
            assert kind==b"M" and len(body)<=1920 and not len(body)%2
            data+=body
        assert data==pcm,(len(data),len(pcm))
        await send(b"W",b"A")
        if mode=="cancel":
            assert await frame()==(b"I",b"")
            await send(b"X")
        else:
            await send(b"W",b"?aa110042p") # cannot read before a transcript
            await send(b"U","Quina bateria em queda?".encode())
            await send(b"W",b"?aa110043p")
            assert await frame()==(b"K",b"aa110043Bateria al 61 per cent.")
            await send(b"W",b"?aa110044c") # limited to one reply per turn
            await send(b"W",b"T")
            await bridge.long_answer(writer,answer)
            await send(b"A",bridge.caption(answer))
            if mode=="text":
                await send(b"V",speech[:1920])  # Defensive drop if a mismatched bridge sends audio anyway.
            for pos in range(0,len(speech) if mode!="text" else 0,1920):
                await send(b"V",speech[pos:pos+1920])
                await asyncio.sleep(.035)
        await send(b"D")
        while True:
            kind,body=await frame()
            if kind==b"C":break
            assert kind==b"H" and not body

    async def dispatch(reader,writer):
        try:
            jobs.append(mode)
            await asyncio.wait_for(exchange(reader,writer,mode),10)
        except Exception as exc:
            errors.append(exc)
        finally:
            writer.close()
            with contextlib.suppress(OSError):await writer.wait_closed()

    async with await asyncio.start_server(dispatch,"127.0.0.1",0,ssl=tls) as server:
        port=str(server.sockets[0].getsockname()[1])
        for mode in ("host","issuer","auth","invalid","cancel","text","ptt"):
            proc=await asyncio.create_subprocess_exec("build/terminal",str(root),port,mode)
            try:
                status=await asyncio.wait_for(proc.wait(),15)
            except asyncio.TimeoutError:
                proc.kill()
                await proc.wait()
                raise
            if errors:raise errors[0]
            assert status==0,(mode,status)
    assert jobs==["auth","invalid","cancel","text","ptt"]
    assert speech==(root/"speaker.pcm").read_bytes()
    reply=(root/"reply.txt").read_text()
    assert reply.endswith("…") and 1836<=len(reply.encode())<=1840
    print("Watch C++ · hostname, CA, watch auth, payload limit, interruption, exact mono samples and text OK")


if __name__=="__main__":
    with tempfile.TemporaryDirectory() as path:asyncio.run(run(Path(path)))
