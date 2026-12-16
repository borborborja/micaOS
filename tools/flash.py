#!/usr/bin/env python3
"""USB recovery and inspection for the Waveshare ESP32-S3-Touch-AMOLED-1.75C."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys
import time

BOARD = "ESP32-S3-Touch-AMOLED-1.75C"
CHIP = "ESP32-S3"
SIZE = 32 * 1024 * 1024
SEGMENTS = (
    ("bootloader.bin", 0x0, 0x8000),
    ("partitions.bin", 0x8000, 0x1000),
    ("boot_app0.bin", 0xe000, 0x2000),
    ("firmware.bin", 0x10000, 0x480000),
    ("music.bin", 0x910000, 0x700000),
)
TABLE = [
    ("nvs", 1, 2, 0x9000, 0x5000),
    ("otadata", 1, 0, 0xe000, 0x2000),
    ("app0", 0, 16, 0x10000, 0x480000),
    ("app1", 0, 17, 0x490000, 0x480000),
    ("ffat", 1, 129, 0x910000, 0x700000),
    ("recordings", 1, 130, 0x1010000, 0xfe0000),
    ("coredump", 1, 3, 0x1ff0000, 0x10000),
]


def data_root():
    parent=Path(__file__).resolve().parent
    for folder in (parent/"images",parent.parent/"images",parent.parent/"build"/"installer"):
        if (folder/"manifest.json").is_file():
            return folder
    return parent/"images"


def check_table(data):
    pos=0
    for label,kind,sub,addr,size in TABLE:
        raw = struct.pack("<HBBII16sI",0x50aa,kind,sub,addr,size,label.encode(),0)
        if data[pos:pos+32]!=raw:
            raise ValueError(f"El mapa de particions no coincideix a {label}.")
        pos+=32
    md5=hashlib.md5(data[:pos]).digest()
    if data[pos:pos+32]!=b"\xeb\xeb"+14*b"\xff"+md5 or data[pos+32:].strip(b"\xff"):
        raise ValueError("La taula de particions està malmesa.")


def image_header(data):
    return len(data)>32 and data[0]==0xe9 and data[12:14]==b"\x09\x00"


def check_image(data):
    if (not image_header(data) or data[3]>>4!=5 or data[23]!=1
            or data[-32:]!=hashlib.sha256(data[:-32]).digest()):
        raise ValueError("La imatge ESP32-S3 de 32 MB és incorrecta.")


def segments(folder, music):
    manifest=json.loads((folder/"manifest.json").read_text(encoding="utf-8"))
    if (manifest.get("model")!=BOARD or manifest.get("name")!="micaOS" or
            not isinstance(manifest.get("parts"),list) or len(manifest["parts"])!=len(SEGMENTS)):
        raise ValueError("Paquet incorrecte. Cal l’edició per a la Waveshare 1.75C.")
    result=[]
    for part,(name,address,limit) in zip(manifest["parts"], SEGMENTS):
        file=folder/name
        if (part.get("path")!=name or part.get("offset")!=address or
                part.get("size")!=file.stat().st_size or not 0<part["size"]<=limit or file.is_symlink()):
            raise ValueError(f"Adreça o mida incorrecta a {name}.")
        data=file.read_bytes()
        if hashlib.sha256(data).hexdigest()!=part.get("sha256"):
            raise ValueError(f"Empremta SHA-256 incorrecta a {name}.")
        if name=="partitions.bin":
            check_table(data)
        elif name in ("firmware.bin","bootloader.bin"):
            check_image(data)
        if name!="music.bin" or music:
            result.append((address,data))
    return result


def require_board(esp, api):
    if esp.CHIP_NAME!=CHIP or esp.secure_download_mode:
        raise ValueError("Cal un ESP32-S3 sense mode de descàrrega restringit.")
    info=esp.get_security_info()
    if (info["chip_id"]!=9 or info["parsed_flags"]["SECURE_BOOT_EN"] or
            info["parsed_flags"]["SECURE_DOWNLOAD_ENABLE"] or info["flash_crypt_cnt"]!=0 or
            esp.get_secure_boot_enabled() or esp.get_flash_encryption_enabled()):
        raise ValueError("Placa protegida o incompatible. Utilitza el procés signat del fabricant.")
    stub=api.run_stub(esp)
    if not stub.IS_STUB:
        raise ValueError("No s’ha pogut preparar la transferència.")
    api.attach_flash(stub)
    if api.detect_flash_size(stub)!="32MB":
        raise ValueError("La mida de la memòria flaix ha de ser de 32 MB.")
    stub.flash_set_parameters(SIZE)
    return stub


def private_copy(path, data):
    fd=os.open(path, os.O_CREAT|os.O_EXCL|os.O_WRONLY|getattr(os,"O_BINARY",0),0o600)
    try:
        with os.fdopen(fd,"wb") as out:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
        if path.read_bytes()!=data:
            raise OSError("La còpia desada no coincideix.")
    except BaseException:
        path.unlink(missing_ok=True)
        raise


def backup(esp, directory):
    print("S’està llegint la placa. Les còpies poden contenir credencials i àudio privat.")
    reference=esp.flash_md5sum(0,SIZE)
    data=bytearray()
    for pos in range(0,SIZE,512*1024):
        # The esptool stub also checks its digest for each block.
        data.extend(esp.read_flash(pos,512*1024))
        if not len(data)%(4*1024*1024):
            print(f"{len(data)//1048576:2d} / 32 MiB",flush=True)
    if len(data)!=SIZE or hashlib.md5(data).hexdigest()!=reference:
        raise ValueError("La còpia no coincideix amb la placa.")
    digest=hashlib.sha256(data).hexdigest()
    directory.mkdir(mode=0o700,parents=True,exist_ok=True)
    path=directory/("Waveshare-175C-"+digest+".bin")
    if path.exists() and not path.is_symlink() and path.read_bytes()==data:
        print("Ja hi ha una còpia idèntica.")
    else:
        private_copy(path,data)
    print("Còpia verificada",path)
    return path


def restore_data(path, expected=None):
    if path.stat().st_size!=SIZE:
        raise ValueError("La restauració necessita una còpia completa de 32 MiB.")
    match=re.fullmatch(r"Waveshare-175C-([0-9a-f]{64})(?: \(\d+\))?\.bin",path.name)
    if not expected and not match:
        raise ValueError("Conserva el nom de la còpia o indica la seva empremta amb --sha256.")
    data=path.read_bytes()
    if hashlib.sha256(data).hexdigest()!=(expected or match[1]).lower():
        raise ValueError("L’empremta de la còpia no coincideix.")
    if not image_header(data):
        raise ValueError("No hi ha una imatge d’arrencada ESP32-S3 al principi de la còpia.")
    return [(0,data)]


def flash(esp, api, parts, write):
    if write:
        api.write_flash(esp,parts,flash_size="keep",flash_mode="keep",flash_freq="keep",
                        erase_all=False,force=False,compress=True)
    # Independent second pass after the writer's checks. No change of flash
    # frequency, mode, boot parameters or eFuses, including during recovery.
    api.verify_flash(esp,parts,flash_mode="keep",flash_size="keep",flash_freq="keep")
    for addr,data in parts:
        if esp.flash_md5sum(addr,len(data))!=hashlib.md5(data).hexdigest():
            raise ValueError(f"La verificació ha fallat a {addr:#x}.")
    print("Memòria verificada.",flush=True)


def reset_data(esp, api, parts):
    # This never runs as part of install or restore. Match this release in
    # either app slot before erasing any region of an existing device.
    table=dict(parts)[0x8000]
    app=dict(parts)[0x10000]
    check_table(table)
    if esp.read_flash(0x8000,len(table))!=table or not any(
            esp.flash_md5sum(addr,len(app))==hashlib.md5(app).hexdigest() for addr in (0x10000,0x490000)):
        raise ValueError("Cal tenir instal·lada aquesta versió de micaOS. No s’ha esborrat res.")
    # Wipe user content and crash records before removing the screen gate.
    for address,size in ((0x1010000,0xff0000),(0x9000,0x5000)):
        api.erase_region(esp,address,size)
        if esp.flash_md5sum(address,size)!=hashlib.md5(b"\xff"*size).hexdigest():
            raise ValueError("No s’ha pogut verificar l’esborrament. Repeteix-lo amb la placa connectada.")
    print("S’han esborrat les notes, els registres d’errors, el PIN, els enllaços i els ajustos. Es conserven el sistema i la música.")


def serial_status(port, timeout=16):
    import serial
    with serial.Serial(port,115200,timeout=.3,write_timeout=1) as stream:
        limit=time.monotonic()+timeout
        stream.reset_input_buffer()
        stream.write(b"\n")
        next_check=0
        while time.monotonic()<limit:
            if time.monotonic()>=next_check:
                stream.write(b"mica status\n")
                next_check=time.monotonic()+1
            raw=stream.readline(512).strip()
            if re.fullmatch(rb"MICA [\w.-]+ (?:ready|recovery)(?: [a-z]+=-?\d+)+",raw):
                return raw.decode("ascii")
    raise ValueError("No hi ha resposta de micaOS. Tanca els monitors sèrie i comprova PWR i USB.")


def parser():
    p=argparse.ArgumentParser(description=__doc__)
    subs=p.add_subparsers(dest="action",required=True)
    subs.add_parser("list",help="Llista els ports USB sense obrir-los")
    for name in ("check","info","status","backup","install","verify","restore","reset-data"):
        sub=subs.add_parser(name)
        if name in ("check","install","verify","reset-data"):
            sub.add_argument("--images",type=Path,default=data_root())
        if name in ("install","verify"):
            sub.add_argument("--music",action="store_true",help="Inclou els quatre fragments musicals")
        if name=="check":
            continue
        sub.add_argument("--port",required=True,help="Port local indicat per list")
        if name=="status":
            continue
        sub.add_argument("--before",choices=("default-reset","usb-reset","no-reset"),default="default-reset")
        sub.add_argument("--baud",type=int,choices=(115200,230400,460800,921600),default=460800)
        if name in ("backup","install","restore"):
            sub.add_argument("--backup-dir",type=Path,default=Path.home()/"micaOS-backups")
        if name in ("install","restore"):
            sub.add_argument("--no-backup",action="store_true",help="Omet la còpia automàtica prèvia")
        if name=="reset-data":
            sub.add_argument("--confirm",choices=("ESBORRA-MICA",),required=True,help="Esborra notes, PIN i ajustos sense fer còpia")
        if name=="restore":
            sub.add_argument("file",type=Path)
            sub.add_argument("--sha256")
            sub.add_argument("--replace-all",action="store_true",required=True,help="Substitueix totes les dades")
    return p


def run(args):
    action=args.action
    if action in ("check","install","verify","reset-data"):
        parts=segments(args.images,action=="check" or getattr(args,"music",False))
        if action=="check":
            print("Cinc segments correctes. ESP32-S3, 32 MB, OTA doble, notes i ajustos separats.")
            return
    if action=="restore":
        parts=restore_data(args.file,args.sha256)
    from serial.tools.list_ports import comports
    available=[p for p in comports() if p.vid is not None]
    if action=="list":
        for port in available:
            print(port.device,format(port.vid,"04x"),format(port.pid or 0,"04x"),
                  "ESP32 USB" if (port.vid,port.pid)==(0x303a,0x1001) else "USB")
        if not available:
            print("No hi ha cap port sèrie USB disponible.")
        return
    if not any(os.path.normcase(os.path.realpath(args.port))==os.path.normcase(os.path.realpath(p.device))
               for p in available):
        raise ValueError("Tria un port USB local dels que mostra list.")
    if action=="status":
        print(serial_status(args.port))
        return
    import esptool
    from esptool import cmds
    if esptool.__version__!="5.3.1":
        raise ValueError("Instal·la la versió d’esptool indicada a requirements-flash.txt.")
    with esptool.detect_chip(port=args.port,connect_mode=args.before,connect_attempts=4) as rom:
        esp=require_board(rom,cmds)
        if args.baud!=115200:
            esp.change_baud(args.baud)
        print("ESP32-S3 amb 32 MB. Verifica la referència 1.75C a la placa.")
        if action=="backup" or (action in ("install","restore") and not args.no_backup):
            backup(esp,args.backup_dir)
        if action in ("install","verify","restore"):
            flash(esp,cmds,parts,action!="verify")
        if action=="reset-data" and args.confirm=="ESBORRA-MICA":
            reset_data(esp,cmds,parts)
        cmds.reset_chip(esp)


if __name__=="__main__":
    try:
        run(parser().parse_args())
    except KeyboardInterrupt:
        raise SystemExit("Operació interrompuda. Si s’estava escrivint, repeteix-la des de BOOT.") from None
    except ImportError as exc:
        raise SystemExit("Cal Python 3.10+ i instal·lar requirements-flash.txt. "+str(exc)) from None
    except Exception as exc:
        print("No s’ha completat l’operació.",exc,file=sys.stderr)
        raise SystemExit(1) from None
