import contextlib
import http.client
import json
from pathlib import Path
import tempfile
import threading
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import unittest
import panel


class Controller(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name)
        self.panel=panel.Panel(self.root,self.root/"website.html")
        self.addCleanup(self.panel.stop)

    def test_one_use(self):
        self.panel.running=True
        self.panel.link={"test":1}
        ticket=self.panel.apply("/ticket",{})["ticket"]
        self.assertIsNone(self.panel.claim("wrong"))
        self.assertEqual(self.panel.claim(ticket),{"test":1})
        self.assertIsNone(self.panel.claim(ticket))
        ticket=self.panel.apply("/ticket",{})["ticket"]
        self.panel.expires=0
        self.assertIsNone(self.panel.claim(ticket))

    def test_destinations(self):
        sample={"engine":"talk","host":"127.0.0.1","secret":"temporary-fixture"}
        state,values,env,args,cmd=self.panel.options(sample)
        self.assertEqual(env["OPENCLAW_GATEWAY_TOKEN"],sample["secret"])
        self.assertNotIn(sample["secret"],str(values)+str(cmd)+str(self.panel.status()))
        for path in state.iterdir():
            self.assertNotIn(sample["secret"].encode(),path.read_bytes())
        other,*_=self.panel.options(dict(sample,url="wss://alternative.invalid"))
        self.assertNotEqual(other,state)
        self.assertNotEqual((state/"watch-token").read_bytes(),(other/"watch-token").read_bytes())
        for values in (dict(host="0.0.0.0"),dict(host="8.8.8.8"),dict(port="0"),dict(engine="bad"),
                       dict(url="ws://example.invalid"),dict(url="wss://example.invalid/?password=no")):
            with self.assertRaises(ValueError):
                self.panel.options({**sample,**values})

    def test_local_models(self):
        class Models(BaseHTTPRequestHandler):
            ready=False
            def log_message(self,*args):pass
            def do_GET(self):
                assert self.path=="/api/tags"
                available=[{"name":"a:cloud","size":9},{"name":"a","remote_host":"https://test.invalid","size":800},
                          {"name":"x:small","capabilities":["embedding"],"size":200},{"name":"ok","size":300}]
                if Models.ready:available.append({"name":panel.MODEL,"size":400})
                self.send_response(200);self.end_headers()
                self.wfile.write(json.dumps({"models":available}).encode())
            def do_POST(self):
                assert self.path=="/api/pull" and self.headers.get("Authorization") is None
                data=json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                assert data=={"model":panel.MODEL,"stream":True}
                Models.ready=True
                self.send_response(200);self.end_headers()
                self.wfile.write(b'{"digest":"test","completed":123}\n{"status":"success"}\n')
        with ThreadingHTTPServer(("127.0.0.1",0),Models) as server:
            threading.Thread(target=server.serve_forever,daemon=True).start()
            url=f"http://127.0.0.1:{server.server_port}/v1/chat/completions"
            try:
                self.assertEqual(self.panel.apply("/models",{"url":url})["models"],["ok"])
                for bad in (url+"?token=fake","https://example.test/v1/chat/completions",url+"/",None):
                    with self.assertRaises(ValueError):self.panel.apply("/models",{"url":bad})
                with self.assertRaises(ValueError):self.panel.apply("/pull",{"url":url})
                self.assertFalse(Models.ready)
                self.panel.obtain(url)
                self.assertEqual(self.panel.pull,{"stage":"done","url":url,"bytes":123})
                self.assertEqual(self.panel.apply("/models",{"url":url})["models"],["ok",panel.MODEL])
                with self.assertRaises(ValueError):self.panel.apply("/pull",{"url":url,"confirm":panel.MODEL})
            finally:server.shutdown()

    def test_claim_origin(self):
        with panel.Server(self.panel) as server:
            threading.Thread(target=server.serve_forever,daemon=True).start()
            try:
                def post(path="/state",**fields):
                    headers={"Origin":"http://"+server.authority,"X-Mica-Session":self.panel.token,
                             "Content-Type":"application/json"}
                    headers.update(fields)
                    with contextlib.closing(http.client.HTTPConnection("127.0.0.1",server.server_port,timeout=4)) as connection:
                        connection.request("POST",path,body=b"{}",headers=headers)
                        response=connection.getresponse()
                        self.assertEqual(response.getheader("Cache-Control"),"no-store")
                        result=json.loads(response.read())
                        self.assertNotIn(self.panel.token,str(result))
                        return response.status
                self.assertEqual(post(),200)
                self.assertEqual(post(Origin="https://example.invalid"),403)
                self.assertEqual(post(Host="other.local"),403)
                self.assertEqual(post(**{"X-Mica-Session":"x"}),403)
                self.assertEqual(post("/claim"),403)
                self.assertEqual(post("/link"),400)
            finally: server.shutdown()
