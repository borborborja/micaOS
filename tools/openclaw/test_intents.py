import asyncio
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest

import bridge
import intents
from mica_book import Notebook
from test_assistant import Writer, push


class Intents(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.book=Notebook(Path(temp.name))

    def test_examples(self):
        path=Path(__file__).resolve().parents[2]/"tests/intents.tsv"
        for line in path.read_text().splitlines():
            if line:
                q,k,v=(line+"\t").split("\t")[:3]
                self.assertEqual(intents.parse(q) or ("?",""),(k,v),q)

    def test_dated_proposals(self):
        import datetime as dt
        from zoneinfo import ZoneInfo
        path=Path(__file__).resolve().parents[2]/"tests/drafts.tsv"
        zone=ZoneInfo("Europe/Madrid")
        for line in path.read_text().splitlines():
            if not line:continue
            ref,lang,question,expected=line.split("\t")
            with self.subTest(question=question):
                code,raw=intents.parse(question)
                self.assertEqual(code,"E")
                now=dt.datetime.fromisoformat(ref).replace(tzinfo=zone)
                display=intents.event_text(raw,lang,now)
                self.assertEqual(display,raw if expected=="-" else expected)
                self.assertLessEqual(len(display.encode()),78)

    def test_approval_and_revision(self):
        self.assertFalse(self.book.approved())
        self.book.apply("M","No surto","ca")
        snap=self.book.snapshot()
        self.assertFalse(snap["values"]["share"])
        snap["values"]["share"]=True
        self.book.update(snap["revision"],snap["values"])
        self.assertEqual(self.book.approved(),"No surto")
        self.book.apply("M","text nou","ca")
        self.assertFalse(self.book.approved())
        with self.assertRaises(ValueError):
            self.book.update(snap["revision"],snap["values"])
        self.assertTrue(self.book.snapshot()["values"]["M"].endswith("text nou"))
        self.book.apply("R","Reunió demà","ca")
        self.assertEqual(self.book.apply("r","","ca"),"Reunió demà")
        with self.assertRaises(ValueError):
            self.book.apply("S","a"*6123,"ca")
        self.assertEqual(self.book.apply("s","","ca"),intents.phrase("n","ca"))

    async def test_only_one_valid_watch_response(self):
        reader,writer=asyncio.StreamReader(),Writer()
        phrases=iter(("Quina bateria em queda?","Hola, Mica"))
        spoken=[];asked=[]
        async def transcribe(data,lang,live):return next(phrases)
        async def ask(text,lang,history):
            asked.append((text,list(history)))
            return "Hola."
        async def speak(text,lang):
            spoken.append(text)
            return b""
        pipe=SimpleNamespace(book=self.book,transcribe=transcribe,ask=ask,speak=speak,threshold=340,silence=750)
        job=asyncio.create_task(bridge.converse(pipe,reader,writer,"ca",extended=True))
        try:
            await writer.read(b"R")
            push(reader,b"P")
            for i,answer in enumerate((b"Bateria al 71 per cent.",b"Hola.")):
                for _ in range(10):push(reader,b"M",b"\x11\x12"*960)
                push(reader,b"F")
                self.assertEqual(await writer.read(b"W"),b"S")
                await writer.read(b"U")
                self.assertEqual(await writer.read(b"W"),b"")
                if i==0:
                    query=await writer.read(b"W")
                    self.assertRegex(query,rb"^\?[a-f0-9]{8}p$")
                    token=query[1:9]
                    for bad in (b"00000000stale",token+b"\n",token+b"bad\nreply",token+b"\xff",token+b"x"*152):
                        push(reader,b"K",bad)
                    push(reader,b"K",token+answer)
                    push(reader,b"K",token+b"duplicate")
                self.assertEqual(await writer.read(b"Z"),b"="+answer)
                self.assertEqual(await writer.read(b"A"),answer)
                await writer.read(b"D")
            self.assertEqual(asked,[("Hola, Mica",[])])
            self.assertEqual(spoken,["Bateria al 71 per cent.","Hola."])
        finally:
            push(reader,b"C")
            await asyncio.wait_for(job,3)

    async def test_real_frames_keep_lists_private(self):
        reader,writer=asyncio.StreamReader(),Writer()
        self.book.notes.save(dict(id="",rev=0,title="Fira",tags="",body="Ens han donat 350 euros.",enabled=True))
        phrases=iter(("Afegeix llet a la llista de la compra","Recorda que em dic Pau",
                      "Què hi ha a la llista de la compra?","Temporitzador de tres minuts","Recorda’m en tres minuts obrir la porta",
                      "Recorda’m en cinc minuts sortir","Desperta’m a les set", "Desperta’m cada dia a les 6:45",
                      "Desactiva l’alarma diària","Crea una cita demà a dos quarts de nou, Reunió","Busca a les notes els euros","Digue'm una paraula."))
        asked=[]
        async def transcribe(data,lang,live):return next(phrases)
        async def ask(text,lang,history):
            asked.append((text,list(history)))
            return "Afegeix secrets a la llista de la compra"
        async def speak(text,lang):return b""
        pipe=SimpleNamespace(book=self.book,transcribe=transcribe,ask=ask,speak=speak,threshold=340,silence=750)
        job=asyncio.create_task(bridge.converse(pipe,reader,writer,"ca"))
        await writer.read(b"R")
        push(reader,b"P")
        for code,answer in [("S",intents.phrase("S","ca")),("M","Cancel·lat."),("","llet"),
                            ("T","Temporitzador en marxa."),("B",intents.phrase("B","ca")),
                            ("B",intents.phrase("f","ca")),("K",intents.phrase("K","ca")),
                            ("A",intents.phrase("A","ca")),("C",intents.phrase("C","ca")),("E","Esborrany a la llibreta del pont."),("","Fira. Ens han donat 350 euros."),("","Afegeix secrets a la llista de la compra")]:
            for _ in range(10):push(reader,b"M",b"\x11\x12"*960)
            push(reader,b"F")
            await writer.read(b"W")
            await writer.read(b"U")
            if code:
                message=await writer.read(b"J")
                self.assertEqual(message[8:9],code.encode())
                if code=="E":
                    self.assertRegex(message[9:].decode(),r"^20[0-9]{2}-[0-9]{2}-[0-9]{2} 08:30 · Reunió$")
                    self.assertEqual(self.book.snapshot()["values"]["E"],"")
                    draft=message[9:].decode()
                if code in "KAC":
                    self.assertEqual(message[9:],{"K":b"07:00","A":b"06:45","C":b"-"}[code])
                push(reader,b"J",b"00000000+")
                push(reader,b"J",message[:8]+(b"-" if code=="M" else b"!" if message[8:10]==b"B5" else b"+"))
                push(reader,b"J",message[:8]+b"+")
            self.assertEqual((await writer.read(b"A")).decode(),answer)
            await writer.read(b"D")
        self.assertEqual(asked,[("Digue'm una paraula.",[])])
        self.assertEqual(self.book.apply("s","","ca"),"llet")
        self.assertEqual(self.book.snapshot()["values"]["M"],"")
        self.assertEqual(self.book.snapshot()["values"]["R"],"")
        self.assertEqual(self.book.snapshot()["values"]["E"],draft)
        push(reader,b"C")
        await asyncio.wait_for(job,3)


if __name__=="__main__":
    unittest.main()
