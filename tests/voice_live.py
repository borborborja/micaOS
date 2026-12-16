#!/usr/bin/env python3
"""Exercise the local voice profile through TLS. No microphone or remote API."""
import asyncio
import argparse
import contextlib
import os
import json
import signal
import re
from pathlib import Path
import socket
import ssl
import sys
import tempfile
from types import SimpleNamespace
import wave
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools/openclaw"))
import assistant
import bridge


async def native(root,options,exe,ready):
    argv=[str(exe),"--worker","--state",str(root),"serve","--bind","127.0.0.1",
          "--port",str(options.port)]
    if getattr(options,"pipeline",None):argv+=["--pipeline",str(options.pipeline.resolve())]
    else:
        import realtime
        for key in realtime.FIELDS:
            if value:=getattr(options,key,None):argv.extend(["--"+key.replace("_","-"),value])
    if getattr(options,"pocket",False):argv.append("--pocket")
    if getattr(options,"gateway_url",None):
        argv.extend(["--gateway-url",options.gateway_url,"--session",options.session])
    # Deliberately omit the Homebrew, Ollama, Python and OpenClaw paths.
    env={"PATH":"/usr/bin:/bin:/usr/sbin:/sbin","HOME":str(root),"TMPDIR":str(root)}
    process=await asyncio.create_subprocess_exec(*argv,env=env,stdout=asyncio.subprocess.PIPE,
                      stderr=asyncio.subprocess.STDOUT,start_new_session=True)
    try:
        async for line in process.stdout:
            if b"bridge is listening" in line:ready.set()
            if b"call ended:" in line:print(line.decode().strip())
        raise RuntimeError("Bundled voice worker stopped")
    finally:
        if process.returncode is None:
            with contextlib.suppress(ProcessLookupError):os.killpg(process.pid,signal.SIGINT)
            try:await asyncio.wait_for(process.communicate(),6)
            except asyncio.TimeoutError:
                with contextlib.suppress(ProcessLookupError):os.killpg(process.pid,signal.SIGKILL)
                await process.communicate()
        # Drain and close the transport before asyncio.run destroys the loop.
        if process.stdout is not None and not process.stdout.at_eof():
            await process.stdout.read()


async def run(root, profile, sample, agent=None, firmware=False, binary=None, note=None, fact=False):
    model=assistant.Pipeline(profile)
    if note or fact:
        assert firmware and not agent and not (note and fact)
        # Use a commands-only worker. A positive result must come from the
        # approved transcript, not the LLM or the conversation history.
        profile=root/"only-commands.json"
        profile.write_text(json.dumps(dict(provider="commands",whisper=str(model.whisper),tts="say")))
        model=assistant.Pipeline(profile)
        if binary:
            assistant.helper=lambda name: str(binary.resolve().parent/name)
    if note:
        from notes import Notes
        body=await model.transcribe(note,"ca",progress=lambda done,total:None)
        assert "biblioteca" in body.lower(),body
        Notes(root).save(dict(id="",rev=0,title="Reunió de divendres",body=body,tags="",enabled=True))
    elif not fact and model.provider not in ("local","apple") and not (agent and model.provider=="agent" and agent.gateway_url.startswith("ws://127.0.0.1:")):
        raise ValueError("This test accepts local engines only")
    model.check()
    prompt="Busca a les meves notes la biblioteca." if note else "Bon dia! Quin és el resultat de dos més dos? Respon en català."
    expected=r"\bbiblioteca\b" if note else r"\b(?:4|quatre)\b"
    if fact:
        prompt="Quina bateria em queda?"
        expected=r"\b(?:61|seixanta[- ](?:i[- ])?(?:un|u))\b"
    pcm=await model.speak(prompt,"ca")
    if note or fact:print("Spoken request",await model.transcribe(pcm,"ca",live=True))
    assert len(pcm)>24000
    if not agent:bridge.initialize(root,"127.0.0.1")
    tls=ssl.create_default_context(cafile=str(root/"ca.pem"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1",0))
        port=sock.getsockname()[1]
    options=SimpleNamespace(pipeline=profile,bind="127.0.0.1",port=port)
    if agent:
        options.gateway_url=agent.gateway_url;options.session=agent.session
    ready=asyncio.Event()
    server=asyncio.create_task(native(root,options,binary,ready) if binary else bridge.serve(root,options))
    try:
        if binary:
            await asyncio.wait_for(ready.wait(),20)
        else:
            await asyncio.sleep(.2)
        if firmware:
            # Audio peripherals are the only simulated part of this conversation.
            (root/"mic.pcm").write_bytes(pcm)
            proc=await asyncio.create_subprocess_exec("build/terminal",str(root),str(port),"ptt")
            try:
                status=await asyncio.wait_for(proc.wait(),120)
            except asyncio.TimeoutError:
                proc.kill()
                await proc.wait()
                raise
            assert status==0,status
            received=(root/"speaker.pcm").read_bytes()
            answer=(root/"reply.txt").read_text()
            print("Watch text",answer)
            assert len(received)>9000 and re.search(expected,answer.lower())
            wav=sample or root/"playback.wav"
            with wave.open(str(wav),"wb") as file:
                file.setparams((1,2,24000,0,"NONE","not compressed"))
                file.writeframes(received)
            verified=await model.transcribe(wav,"ca")
            print("Verification",verified)
            assert re.search(expected,verified.lower()),"TTS round trip did not preserve the answer"
            return
        r,w=await asyncio.open_connection("127.0.0.1",port,ssl=tls)
        try:
            await bridge.send_frame(w,b"L",b"2\n"+(root/"watch-token").read_bytes()+b"\nca")
            while True:
                k,d=await asyncio.wait_for(bridge.read_frame(r),5)
                if k==b"R":break
                assert k==b"H"
            await bridge.send_frame(w,b"P")
            for offset in range(0,len(pcm),1920):
                await bridge.send_frame(w,b"M",pcm[offset:offset+1920])
            await bridge.send_frame(w,b"F")
            sent=False; answer=""; full=""; stages=[]
            received=bytearray()
            for _ in range(1700):
                k,d=await asyncio.wait_for(bridge.read_frame(r),12)
                if k==b"H":await bridge.send_frame(w,b"H")
                if k==b"E":raise RuntimeError("Pipeline error "+repr(d))
                if k==b"W":stages.append(d)
                if k==b"Z":full=d.decode()
                if k==b"U":print("Question",d.decode());sent=True
                if k==b"A":
                    answer=d.decode();print("Response",answer)
                if k==b"V":
                    if not received:assert re.search(expected,answer.lower()), "Wrong result from the local model"
                    assert len(d)<=1920 and not len(d)%2
                    received.extend(d)
                if k==b"D":break
            await bridge.send_frame(w,b"C")
            await asyncio.wait_for(r.read(),5)
            assert sent and len(received)>9000 and full.startswith("=") and b"S" in stages
            if agent:assert b"A" in stages
            print(f"Spoken reply {len(received)/48000:.2f} seconds")
            if sample:
                with wave.open(str(sample),"wb") as file:
                    file.setparams((1,2,24000,0,"NONE","not compressed"))
                    file.writeframes(received)
                verified=await model.transcribe(sample,"ca")
                print("Verification",verified)
                assert re.search(expected,verified.lower()), "TTS round trip did not preserve the answer"
        finally:
            w.close()
            with contextlib.suppress(OSError):await w.wait_closed()
    finally:
        server.cancel()
        await asyncio.gather(server,return_exceptions=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile",type=Path)
    parser.add_argument("--out",type=Path)
    parser.add_argument("--note",type=Path,help="Local voice search of a synthetic Catalan memo containing biblioteca.")
    parser.add_argument("--fact",action="store_true",help="Query the actual C++ worker's synthetic 61 percent charge.")
    parser.add_argument("--firmware",action="store_true")
    parser.add_argument("--binary",type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as path:asyncio.run(run(Path(path),args.profile,args.out,firmware=args.firmware,binary=args.binary,note=args.note,fact=args.fact))
