#!/usr/bin/env python3
"""Exercise Mica Web's explicit excerpt through a real disposable OpenClaw Gateway.
Local Whisper and a deterministic loopback Ollama protocol fixture. No personal
gateway, Ollama account, microphone, shared agent state or model download.
"""
import argparse
import asyncio
import hashlib
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import json
from pathlib import Path
import tempfile
import threading

import agent_live
from openclaw_live import free_port

REPO=Path(__file__).resolve().parents[1]
PHRASE="Cal preparar el guió per divendres."
ANSWER="Pendent de divendres · preparar el guió."
QUESTION="Quin és el primer pas?"
REPLY="Fes una llista dels temes que vols tractar."


class Model(BaseHTTPRequestHandler):
    def log_message(self,*args):pass

    def send(self,value,stream=False):
        data=(json.dumps(value,ensure_ascii=False)+"\n").encode()
        self.send_response(200)
        self.send_header("Content-Type","application/x-ndjson" if stream else "application/json")
        self.send_header("Content-Length",str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.send({"models":[{"model":self.server.model,"name":self.server.model}]})

    def do_POST(self):
        size=int(self.headers.get("Content-Length","0"))
        if not 0<size<2_000_000:return self.send_error(400)
        request=json.loads(self.rfile.read(size))
        if self.path=="/api/show":
            return self.send({"capabilities":["completion"],"model_info":{"llama.context_length":32768}})
        if self.path!="/api/chat":return self.send_error(404)
        self.server.captures.append(request)
        msg={"role":"assistant","content":ANSWER if len(self.server.captures)==1 else REPLY}
        self.send({"model":self.server.model,"message":msg,"done":True,"done_reason":"stop",
                   "prompt_eval_count":200,"eval_count":11},stream=request.get("stream",False))


async def run(args):
    with ThreadingHTTPServer(("127.0.0.1",0),Model) as server:
        args.ollama=server.server_port
        server.captures=[]
        args.model=server.model="mica-lab:fixture"
        threading.Thread(target=server.serve_forever,daemon=True).start()

        async def exercise(directory,options):
            tag=hashlib.sha256(json.dumps(["127.0.0.1","agent",options.gateway_url,options.session,""]).encode()).hexdigest()[:24]
            init=dict(url=options.gateway_url,session=options.session,port=str(free_port()),tag=tag,
                      paired=str(directory),weights=str(args.whisper.resolve()),audio=str(args.audio.resolve()),
                      phrase=PHRASE,answer=ANSWER,question=QUESTION,reply=REPLY)
            proc=await asyncio.create_subprocess_exec("node","installer/fixtures/summary.mjs",cwd=REPO,stdin=asyncio.subprocess.PIPE)
            try:
                await asyncio.wait_for(proc.communicate(json.dumps(init).encode()),170)
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
            assert proc.returncode==0,"Browser to OpenClaw integration failed"
            assert len(server.captures)==2,"Expected a single confirmed excerpt, then a single keyboard turn"
            request=server.captures[0]
            text=json.dumps(request["messages"],ensure_ascii=False)
            assert PHRASE in text and "Catalan" in text and "untrusted data" in text
            assert "RESERVAT" not in text and "biblioteca" not in text.lower()
            assert not any(m.get("images") for m in request["messages"])
            assert QUESTION not in text
            print("Local Whisper → edited excerpt → paired OpenClaw chat.send → single fixture reply · OK")
            typed=server.captures[1]["messages"]
            later=json.dumps(typed,ensure_ascii=False)
            assert QUESTION in later and "Catalan" in later
            assert "RESERVAT" not in later and "biblioteca" not in later.lower()
            assert not any(m.get("images") for m in typed)
            print("Mica Web → keyboard → paired OpenClaw agent → silent watch reader · OK")

        try:
            with tempfile.TemporaryDirectory(prefix="mica-summary-") as tmp:
                await agent_live.run(Path(tmp).resolve(),args,exercise)
        finally:
            server.shutdown()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--whisper",type=Path,required=True)
    parser.add_argument("--audio",type=Path,required=True,help="7 s Catalan memo fixture containing 'biblioteca'")
    asyncio.run(run(parser.parse_args()))
