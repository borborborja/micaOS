"""Verify the recovery tool using real esptool and a memory-backed S3 stub."""
import hashlib
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

from esptool import cmds
from esptool.targets.esp32s3 import ESP32S3ROM

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import flash


class Device(ESP32S3ROM):
    IS_STUB=True
    FLASH_WRITE_SIZE=16384
    secure_download_mode=False
    encrypted=secure=False
    chip=9
    density=0x19
    def __init__(self):
        self.memory=bytearray(b"\xff")*flash.SIZE
        self.locations=[]
        self.size=0
    def get_security_info(self,*args,**kwargs):
        return {"chip_id":self.chip,"parsed_flags":{"SECURE_BOOT_EN":self.secure,"SECURE_DOWNLOAD_ENABLE":False},
                "flash_crypt_cnt":int(self.encrypted)}
    def flash_set_parameters(self,size):self.size=size
    def read_reg(self,addr,*args,**kwargs):return 0
    def flash_id(self,*args,**kwargs):return self.density<<16 | 0x40ef
    def get_secure_boot_enabled(self):return self.secure
    def get_flash_encryption_enabled(self):return self.encrypted
    def flash_defl_begin(self,size,compressed,address,encrypted_write=False):
        assert self.size==flash.SIZE and not encrypted_write
        assert address+size<=len(self.memory) and address%4096==0
        self.locations.append(address)
        self.sink=zlib.decompressobj()
        self.address=address
        self.packet=0
        self.expected=address+size
    def flash_defl_block(self,data,seq,timeout):
        assert self.packet==seq
        self.packet+=1
        decoded=self.sink.decompress(data)
        self.memory[self.address:self.address+len(decoded)]=decoded
        self.address+=len(decoded)
    def flash_defl_finish(self,reboot,timeout):
        assert self.sink.eof and self.address==self.expected
    def flash_md5sum(self,addr,count):
        return hashlib.md5(self.memory[addr:addr+count]).hexdigest()
    def erase_region(self,addr,count):
        assert self.size==flash.SIZE
        self.locations.append((addr,count))
        self.memory[addr:addr+count]=b"\xff"*count
    def read_flash(self,addr,count,*args,**kwargs):
        return bytes(self.memory[addr:addr+count])


class Flash(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory=Path(temp.name)
        self.loader=Device()

    def connect(self):
        with patch.object(cmds,"run_stub",side_effect=lambda x:x),patch.object(cmds,"attach_flash"):
            return flash.require_board(self.loader,cmds)

    def test_roundtrip(self):
        esp=self.connect()
        parts=flash.segments(flash.data_root(),False)
        self.assertEqual(len(parts),4)
        esp.memory[0x9000:0x9004]=b"prefs"[:4]
        esp.memory[0x910000]=31
        esp.memory[0x1010000]=43
        esp.memory[0x1fffffe]=22
        flash.flash(esp,cmds,parts,True)
        self.assertEqual(esp.locations,[0,0x8000,0xe000,0x10000])
        self.assertEqual(esp.memory[0x9000:0x9004],b"pref")
        self.assertEqual(esp.memory[0x910000],31)
        self.assertEqual(esp.memory[0x1010000],43)
        flash.flash(esp,cmds,parts,False)
        backup=flash.backup(esp,self.directory)
        payload=flash.restore_data(backup)
        esp.memory[0x1fffffe]=0
        esp.memory[0x1010000]=0
        flash.flash(esp,cmds,payload,True)
        self.assertEqual(esp.memory[0x1fffffe],22)
        self.assertEqual(esp.memory[0x1010000],43)
        self.assertEqual(esp.memory,backup.read_bytes())
        with backup.open("rb+") as f:
            f.seek(234)
            f.write(b"changed")
        with self.assertRaises(ValueError):flash.restore_data(backup)

    def test_reset(self):
        esp=self.connect()
        parts=flash.segments(flash.data_root(),False)
        with self.assertRaises(ValueError):flash.reset_data(esp,cmds,parts)
        table=dict(parts)[0x8000]
        esp.memory[0x8000:0x8000+len(table)]=table
        with self.assertRaises(ValueError):flash.reset_data(esp,cmds,parts)
        self.assertFalse(esp.locations)
        app=dict(parts)[0x10000]
        esp.memory[0x490000:0x490000+len(app)]=app
        esp.memory[0x9000:0xe000]=bytes(0x5000)
        esp.memory[0x1010000:]=bytes(0xff0000)
        esp.memory[0x910000]=4
        esp.memory[0xe000]=97
        flash.reset_data(esp,cmds,parts)
        self.assertEqual(esp.locations,[(0x1010000,0xff0000),(0x9000,0x5000)])
        self.assertEqual(esp.memory[0x910000],4)
        self.assertEqual(esp.memory[0xe000],97)
        self.assertEqual(esp.memory[0x490000:0x490000+len(app)],app)
        self.assertEqual(esp.memory[0x9000:0xe000],b"\xff"*0x5000)
        self.assertEqual(esp.memory[0x1010000:],b"\xff"*0xff0000)

    def test_refusals(self):
        for setting,bad in (("encrypted",True),("secure",True),("secure_download_mode",True),("density",0x18),("chip",1)):
            with self.subTest(setting=setting):
                with patch.object(self.loader,setting,bad),self.assertRaises(ValueError):
                    self.connect()
        self.assertFalse(self.loader.locations)
        with patch.object(self.loader,"flash_md5sum",return_value="bad"),self.assertRaises(ValueError):
            flash.backup(self.loader,self.directory)
        self.assertEqual(list(self.directory.iterdir()),[])

    def test_manifest(self):
        root=flash.data_root()
        for name,_,_ in flash.SEGMENTS:
            shutil.copyfile(root/name,self.directory/name)
        shutil.copyfile(root/"manifest.json",self.directory/"manifest.json")
        self.assertEqual(len(flash.segments(self.directory,True)),5)
        (self.directory/"firmware.bin").write_bytes(b"Bad image")
        with self.assertRaises(ValueError):
            flash.segments(self.directory,True)
        data=bytearray((self.directory/"partitions.bin").read_bytes())
        data[4]=1
        with self.assertRaises(ValueError):
            flash.check_table(data)


if __name__=="__main__":
    unittest.main()
