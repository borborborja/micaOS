#!/usr/bin/env python3
"""Real local OpenClaw agent chat + locally dictated, synthesized and verified voice.
No shared OpenClaw state, real cloud credentials, channel delivery or external tools.
The Ollama instance must already contain the specified local model.
"""
import argparse
import asyncio
import contextlib
import json
import os
from pathlib import Path
import secrets
import signal
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

from openclaw_live import bridge, wait_server, free_port
import voice_live


async def run(root,args,exercise=None):
    port=free_port()
    directory=root/"bridge"
    bridge.initialize(directory,"10.0.2.2" if getattr(args,"pocket",None) in ("android","android-ble") else "127.0.0.1")
    workspace,home,state,logs=(root/p for p in ("workspace","home","state","logs"))
    for d in (workspace,home,state,logs):d.mkdir(mode=0o700)
    token=secrets.token_urlsafe(34)
    config=state/"openclaw.json"
    gateway_url=f"ws://127.0.0.1:{port}"
    settings={
        "gateway":{"port":port,"mode":"local","bind":"loopback","controlUi":{"enabled":False},"auth":{"mode":"token"}},
        "agents":{"defaults":{"workspace":str(workspace),"skipBootstrap":True,"model":{"primary":"ollama/"+args.model},
                              "heartbeat":{"every":"0m"},"thinkingDefault":"off"}},
        "tools":{"deny":["*"]},
        "models":{"providers":{"ollama":{"api":"ollama","baseUrl":"http://127.0.0.1:"+str(args.ollama),
                                         "apiKey":"test-local","models":[{"id":args.model,"name":"Offline test model",
                                                                       "contextWindow":32768,"maxTokens":512}]}}},
        "logging":{"file":str(logs/"gateway.log"),"level":"info"},
    }
    config.write_text(json.dumps(settings))
    env={"PATH":os.environ["PATH"],"HOME":str(home),"OPENCLAW_HOME":str(home),"OPENCLAW_STATE_DIR":str(state),
         "OPENCLAW_CONFIG_PATH":str(config),"OPENCLAW_NO_RESPAWN":"1","OPENCLAW_GATEWAY_TOKEN":token,
         "OPENCLAW_SKIP_CHANNELS":"1","OPENCLAW_SKIP_CRON":"1","OPENCLAW_DISABLE_BONJOUR":"1",
         "OPENCLAW_SKIP_BROWSER_CONTROL_SERVER":"1","OPENCLAW_SKIP_GMAIL_WATCHER":"1","TMPDIR":str(root)}
    async def cli(*command):
        return await asyncio.create_subprocess_exec("openclaw",*command,env=env,cwd=home,
                   stdout=asyncio.subprocess.PIPE,stderr=asyncio.subprocess.STDOUT,start_new_session=True)
    gateway=await cli("gateway","run","--bind","loopback","--port",str(port),"--tailscale","off")
    output=asyncio.create_task(gateway.stdout.read())
    options=SimpleNamespace(gateway_url=gateway_url,agent=True,session="agent:main:mica-lab")
    profile=root/"speech.json"
    profile.write_text(json.dumps({"provider":"agent","whisper":str(args.whisper.resolve()),
                                   "tts":"say","voice":"Montse",
                                   "instructions":"Respon només amb una frase molt curta en català. Escriu els nombres en lletres."}))
    failure=True
    try:
        await wait_server(gateway,port)
        with patch.dict(os.environ,{"OPENCLAW_GATEWAY_TOKEN":token}):
            try:
                await bridge.check(directory,options)
            except bridge.BridgeError as err:
                if err.status!=b"P":raise
                approval=await cli("devices","approve","--latest","--url",gateway_url)
                await approval.communicate()
                if approval.returncode:raise RuntimeError("Approval on the disposable test gateway failed") from err
                await bridge.check(directory,options)
        assert (directory/"device-token").exists(), "Expected an independent device identity"
        with patch.dict(os.environ,{"OPENCLAW_GATEWAY_TOKEN":""}):
            if exercise:
                await exercise(directory,options)
            elif getattr(args,"pocket",None):
                import pocket_live
                await pocket_live.run(directory,profile,args.binary,args.pocket,args.emulator,options)
            else:
                await voice_live.run(directory,profile,args.out,options,args.firmware,args.binary)
        failure=False
    finally:
        if gateway.returncode is None:
            with contextlib.suppress(ProcessLookupError):os.killpg(gateway.pid,signal.SIGTERM)
            try:await asyncio.wait_for(gateway.wait(),8)
            except asyncio.TimeoutError:
                with contextlib.suppress(ProcessLookupError):os.killpg(gateway.pid,signal.SIGKILL)
                await gateway.wait()
        log=(await output).decode(errors="replace").replace(token,"<redacted>")
        if failure:print("Lab Gateway log",log[-1800:])
        elif not exercise:print("OpenClaw chat.send + Ollama · local voice via a paired gateway OK")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--whisper",type=Path,required=True)
    parser.add_argument("--model",default="qwen3:4b-instruct")
    parser.add_argument("--ollama",type=int,default=11434)
    parser.add_argument("--pocket",choices=("android","apple","android-ble"))
    parser.add_argument("--emulator",help="Disposable Android emulator serial for --pocket android.")
    parser.add_argument("--out",type=Path)
    parser.add_argument("--firmware",action="store_true")
    parser.add_argument("--binary",type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mica-agent-") as tmp:
        asyncio.run(run(Path(tmp).resolve(),args))
