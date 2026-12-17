#!/usr/bin/env python3
"""The browser and Python diagnostic clients use the same serial fixture."""
import re
import sys
import unittest
from pathlib import Path

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"tools"))
import qualify
from package_installer import firmware_version

version=firmware_version()
fixture=(root/"installer/test/usb-fixture.mjs").read_bytes()
fields=re.search(rb'reply\("MICA "\+version\+" (ready [^"]+)"\)',fixture)[1]
sample=b"MICA "+version.encode("ascii")+b" "+fields


class Port:
    def __init__(self):
        self.items=[b"debug message\n",b"MICA ERR\n",sample+b"\r\n"]
        self.writes=[]

    def write(self,data):
        self.writes.append(data)

    def readline(self,limit):
        return self.items.pop(0)[:limit]


class Checks(unittest.TestCase):
    def setUp(self):
        self.first=qualify.parse(sample)
        self.last=dict(self.first,uptime=110,frames=1100,taps=18,moves=5,te=1105)

    def test_protocol(self):
        port=Port()
        self.assertEqual(qualify.read(port),self.first)
        self.assertEqual(port.writes,[b"mica status\n"])
        self.assertLess(len(sample),512)
        self.assertIsNone(qualify.parse(sample+b" heap=0"))
        self.assertIsNone(qualify.parse(sample[:120]))
        self.assertEqual(self.first,qualify.parse(sample+b" other=141"))
        self.assertEqual(qualify.issues([self.first,self.last],version=version),[])

    def test_image(self):
        port=Port()
        port.items=[b"logging\n",b"MICA IMAGE "+b"c"*64+b"\n"]
        self.assertEqual(qualify.read_image(port),"c"*64)
        self.assertEqual(port.writes,[b"mica image\n"])
        port.items=[b"MICA ERR busy\n"]
        with self.assertRaises(ValueError):
            qualify.read_image(port)
        self.assertFalse(qualify.issues([self.first,self.last],expected="4"*64,actual="4"*64))
        self.assertTrue(qualify.issues([self.first,self.last],expected="4"*64,actual="c"*64))
        self.assertTrue(qualify.issues([self.first,dict(self.last,te=self.first["te"])]))

    def test_faults(self):
        for key,value in dict(flash=16777216,ram=0,frames=100,ota=1,uptime=50,state="recovery",slot=1,rec=8,error=2,
                              **dict.fromkeys(qualify.PROBES,0)).items():
            with self.subTest(key=key):
                self.assertTrue(qualify.issues([self.first,dict(self.last,**{key:value})]))
        self.assertTrue(qualify.issues([self.first,self.last],version="1.0.0" if version!="1.0.0" else "0.9.0"))
        self.assertTrue(qualify.issues([]))

    def test_manual(self):
        manual={key:True for key,_ in qualify.ACTIONS}
        self.assertFalse(qualify.issues([self.first,self.last],manual))
        self.assertTrue(qualify.issues([self.first,dict(self.last,taps=self.first["taps"])],manual))
        self.assertTrue(qualify.issues([self.first,self.last],dict(manual,sound=False)))


if __name__=="__main__":
    unittest.main()
