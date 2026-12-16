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

    async def test_real_frames_keep_lists_private(self):
        reader,writer=asyncio.StreamReader(),Writer()
        phrases=iter(("Afegeix llet a la llista de la compra","Recorda que em dic Pau",
                      "Què hi ha a la llista de la compra?","Temporitzador de tres minuts","Recorda’m en tres minuts obrir la porta",
                      "Recorda’m en cinc minuts sortir","Digue'm una paraula."))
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
                            ("B",intents.phrase("f","ca")),("","Afegeix secrets a la llista de la compra")]:
            for _ in range(10):push(reader,b"M",b"\x11\x12"*960)
            push(reader,b"F")
            await writer.read(b"W")
            await writer.read(b"U")
            if code:
                message=await writer.read(b"J")
                self.assertEqual(message[8:9],code.encode())
                push(reader,b"J",b"00000000+")
                push(reader,b"J",message[:8]+(b"-" if code=="M" else b"!" if message[8:10]==b"B5" else b"+"))
                push(reader,b"J",message[:8]+b"+")
            self.assertEqual((await writer.read(b"A")).decode(),answer)
            await writer.read(b"D")
        self.assertEqual(asked,[("Digue'm una paraula.",[])])
        self.assertEqual(self.book.apply("s","","ca"),"llet")
        self.assertEqual(self.book.snapshot()["values"]["M"],"")
        self.assertEqual(self.book.snapshot()["values"]["R"],"")
        push(reader,b"C")
        await asyncio.wait_for(job,3)


if __name__=="__main__":
    unittest.main()
