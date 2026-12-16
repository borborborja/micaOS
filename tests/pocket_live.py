#!/usr/bin/env python3
"""Native Pocket TLS: per-profile CA, one-use invitation, local STT and chat.
Only a disposable Android emulator or the local Mac. No user's phone, real
calendar, microphone, shared Gateway identity or external model provider.
"""
import argparse
import asyncio
import json
import os
from pathlib import Path
import re
import ssl
import base64
import tempfile
from types import SimpleNamespace
import wave

from openclaw_live import bridge, free_port
from voice_live import native
import pocket_link


async def run(root,profile,binary,client,emulator,agent=None):
    if not binary:
        raise ValueError("Build the self-contained bridge and pass --binary")
    if client=="android" and not re.fullmatch("emulator-[0-9]+",emulator or ""):
        raise ValueError("Pass a disposable Android emulator serial")
    host=(root/"host").read_text()
    port=free_port()
    session=agent.session if agent else ""
    options=SimpleNamespace(pipeline=profile,port=port,pocket=True,session=session,
                            gateway_url=agent.gateway_url if agent else None)
    if agent:
        assert agent.gateway_url.startswith("ws://127.0.0.1:")
    engine="agent" if agent else "local"
    model=json.loads(profile.read_text()).get("model","")
    params=dict(host=host,port=port,engine=engine,session=session,model=model)
    invite=pocket_link.issue(root,params,bridge.write_secret)
    replace=root.parent/"other"
    bridge.initialize(replace,host)
    alternate=ssl.PEM_cert_to_DER_cert((replace/"ca.pem").read_text())
    fixtures=root/"fixtures"
    fixtures.mkdir(mode=0o700)
    for name,obj in [("invitation",invite),("wrong",dict(invite,anchor=base64.b64encode(alternate).decode()))]:
        (fixtures/(name+".json")).write_text(json.dumps(obj))
    sample=root/"request.wav"
    speaker=await asyncio.create_subprocess_exec("/usr/bin/say","-v","Montse","--file-format=WAVE","--data-format=LEI16@16000",
                                                 "-o",str(sample),"Quina bateria em queda?")
    assert await speaker.wait()==0
    with wave.open(str(sample),"rb") as wav:
        assert (wav.getframerate(),wav.getsampwidth(),wav.getnchannels())==(16000,2,1)
        (fixtures/"spoken.pcm").write_bytes(wav.readframes(wav.getnframes()))
    if client=="android-ble":
        for name,words in [("battery","Quina bateria em queda?"),
                           ("sum","Bon dia! Quin és el resultat de dos més dos? Respon en català.")]:
            speaker=await asyncio.create_subprocess_exec("/usr/bin/say","-v","Montse","--file-format=WAVE",
                                                         "--data-format=LEI16@24000","-o",str(sample),words)
            assert await speaker.wait()==0
            with wave.open(str(sample),"rb") as wav:
                assert (wav.getframerate(),wav.getsampwidth(),wav.getnchannels())==(24000,2,1)
                (fixtures/(name+".pcm")).write_bytes(wav.readframes(wav.getnframes()))
    ready=asyncio.Event()
    worker=asyncio.create_task(native(root,options,binary,ready))
    try:
        await asyncio.wait_for(ready.wait(),25)
        if client=="apple":
            binary_test=root/"pocket"
            compiler=await asyncio.create_subprocess_exec("xcrun","swiftc","-parse-as-library","-swift-version","5",
                "-target","arm64-apple-macos14.0","companion/apple/PocketRelay.swift","tests/apple/RelayCheck.swift","-o",str(binary_test))
            assert await compiler.wait()==0
            cli=[str(binary_test),str(fixtures)]
        elif client=="android-ble":
            cli=["tools/check_android_ble.sh"]
        else:
            cli=["tools/check_android.sh",emulator]
        proc=await asyncio.create_subprocess_exec(*cli,env={**os.environ,"MICA_TEST_POCKET":str(fixtures)})
        try:
            assert await asyncio.wait_for(proc.wait(),420 if client=='android-ble' else 220)==0
        except asyncio.TimeoutError:
            proc.kill()
            await proc.wait()
            raise
        assert pocket_link.status(root)=="active"
        print(f"Pocket {client} · real TLS, one-use pairing, rejection of other CA, Whisper and {engine} chat OK")
    finally:
        pocket_link.revoke(root)
        worker.cancel()
        await asyncio.gather(worker,return_exceptions=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",required=True,choices=["apple","android","android-ble"])
    parser.add_argument("--binary",type=Path,required=True)
    parser.add_argument("--emulator")
    parser.add_argument("--whisper",type=Path,required=True)
    parser.add_argument("--model",default="qwen3:4b-instruct")
    parser.add_argument("--ollama",type=int,default=11434)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mica-pocket-") as workdir:
        home=Path(workdir)/"state"
        bridge.initialize(home,"10.0.2.2" if args.client.startswith("android") else "127.0.0.1")
        profile=home/"local.json"
        profile.write_text(json.dumps(dict(provider="local",model=args.model,whisper=str(args.whisper.resolve()),tts="none",
            url=f"http://127.0.0.1:{args.ollama}/v1/chat/completions")))
        asyncio.run(run(home,profile,args.binary,args.client,args.emulator))
