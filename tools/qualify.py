#!/usr/bin/env python3
"""Read-only board qualification. Does not read notes, credentials or hardware identifiers."""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import sys
import time

import flash

# Only store fields defined by the status protocol. Ignore the rest of the serial log.
FIELDS = frozenset(("clock wifi ai lock battery notes heap psram frames ota nvs flash ram minheap dma te touch "
                    "taps pmu usb mv mic spk imu moves rec error seconds slot uptime reset radio").split())
PROBES = {"touch": "tàctil", "pmu": "alimentació", "mic": "ES7210", "spk": "ES8311",
          "imu": "moviment", "nvs": "preferències"}
ACTIONS = (
    ("screen", "Veus l’esfera completa i pots obrir Apps amb el dit?"),
    ("move", "Després d’aixecar la placa i moure-la, es desperta?"),
    ("sound", "Amb una nota de prova, pots posar una marca i sentir la veu en reproduir-la?"),
    ("buttons", "PWR bloqueja, PWR llarg desbloqueja i dos tocs a BOOT obren la drecera triada?"),
    ("charge", "Amb la bateria connectada, el rellotge funciona quan desconnectes el cable?"),
)


def parse(raw):
    if not re.fullmatch(rb"MICA [0-9][\w.-]{0,30} (ready|recovery)( [a-z]+=-?\d{1,10})+",raw):
        return None
    _,version,state,*pairs=raw.decode("ascii").split()
    if len(set(p.split("=")[0] for p in pairs)) != len(pairs):
        return None
    data={name:int(value) for name,value in (pair.split("=") for pair in pairs) if name in FIELDS}
    if set(data)!=FIELDS:
        return None
    return dict(data,version=version,state=state)


def read(port, timeout=16):
    deadline=time.monotonic()+timeout
    next_request=0
    while time.monotonic()<deadline:
        if time.monotonic()>=next_request:
            port.write(b"mica status\n")
            next_request=time.monotonic()+1
        info=parse(port.readline(512).strip())
        if info:
            return info
    raise ValueError("Sense diagnòstic per USB. Tanca altres monitors, encén la pantalla i revisa la versió.")


def read_image(port, timeout=14):
    deadline=time.monotonic()+timeout
    port.write(b"mica image\n")
    while time.monotonic()<deadline:
        raw=port.readline(512).strip()
        match=re.fullmatch(rb"MICA IMAGE ([0-9a-f]{64})",raw)
        if match:
            return match[1].decode("ascii")
        if raw.startswith(b"MICA ERR"):
            raise ValueError("No s’ha pogut validar la imatge. Desbloqueja la Mica i tanca les apps.")
    raise ValueError("La versió connectada no ha respost a la comprovació de la imatge.")


def issues(samples, observed=None, version=None, expected=None, actual=None):
    if not samples:
        return ["No s’ha rebut cap mostra."]
    failed=[]
    start,last=samples[0],samples[-1]
    if expected and actual!=expected:
        failed.append("La imatge activa no coincideix amb aquest instal·lador.")
    if version and last["version"]!=version:
        failed.append("Versió diferent de la prevista.")
    if any(x["state"]!="ready" for x in samples):
        failed.append("Sistema en recuperació.")
    if any(x["slot"] not in (0,1) or x["slot"]!=start["slot"] or x["version"]!=start["version"] for x in samples):
        failed.append("Partició activa o versió inconsistent.")
    if any(x["flash"]!=32<<20 or not (0x780000<=x["ram"]<=8<<20) for x in samples):
        failed.append("Capacitat de flaix o PSRAM inesperada.")
    for key,label in PROBES.items():
        if any(s[key]!=1 for s in samples):
            failed.append("Revisa el component de " + label + ".")
    if last["ota"]:
        failed.append("Actualització pendent de validar.")
    if last["rec"]!=1 or last["error"]:
        failed.append("La gravadora no està en repòs o informa d’un error.")
    if not last["te"] or not last["frames"]:
        failed.append("Sense fotogrames o polsos del panell.")
    if any(now["uptime"]<before["uptime"] or now["frames"]<before["frames"]
           for before,now in zip(samples,samples[1:])):
        failed.append("S’ha detectat un reinici durant la prova.")
    if len(samples)>1 and (start["frames"]>=last["frames"] or start["te"]>=last["te"]):
        failed.append("No avancen la interfície i els polsos del panell. Mantén la pantalla activa.")
    if observed is not None:
        for key,_ in ACTIONS:
            if observed.get(key) is not True:
                failed.append("Prova manual pendent o incorrecta · " + key)
        if last["taps"]<=start["taps"] or last["moves"]<=start["moves"]:
            failed.append("No s’han detectat tocs i moviment durant la prova manual.")
    return failed


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Port USB de micaOS en marxa, sense prémer BOOT.")
    parser.add_argument("--seconds",type=int,default=10,help="Durada del mostreig, en segons (mínim 2).")
    parser.add_argument("--version",help="Versió que s’espera trobar.")
    parser.add_argument("--images",type=Path,default=flash.data_root(),help="Directori de segments i manifest de la versió.")
    parser.add_argument("--manual",action="store_true",help="Inclou comprovacions amb una persona.")
    parser.add_argument("--out",type=Path,help="Desa un informe JSON. Ha de ser un fitxer nou.")
    args=parser.parse_args()
    if args.seconds<2:
        parser.error("--seconds ha de ser com a mínim 2")
    if args.out and args.out.exists():
        parser.error("L’informe de destí ja existeix")
    flash.segments(args.images,False)
    manifest=json.loads((args.images/"manifest.json").read_text(encoding="utf-8"))
    if args.version and args.version!=manifest["version"]:
        parser.error("La versió indicada no coincideix amb el paquet de referència.")
    import serial
    start=datetime.now(timezone.utc).isoformat()
    samples=[]
    observed=None
    with serial.Serial(args.port,115200,timeout=.3,write_timeout=2) as port:
        port.reset_input_buffer()
        port.write(b"\n")
        first=read(port)
        image=read_image(port)
        print(f"micaOS {first['version']} · {first['state']} · mantén la pantalla activa")
        samples.append(first)
        end=time.monotonic()+args.seconds
        while True:
            time.sleep(max(0,min(2,end-time.monotonic())))
            s=read(port)
            samples.append(s)
            print(f"{s['uptime']:6d} s   {s['frames']:8d} fotogrames   {s['heap']:6d} B interns"
                  f"   {s['te']:8d} polsos   {s['taps']:4d} tocs   {s['moves']:4d} moviments",flush=True)
            if time.monotonic()>=end:
                break
        if args.manual:
            observed={}
            for key,question in ACTIONS:
                if key=="charge":
                    continue
                observed[key]=input(question+" [s/N] ").strip().lower() in {"s","sí","si"}
            samples.append(read(port))
    if args.manual:
        observed["charge"]=input(ACTIONS[-1][1]+" [s/N] ").strip().lower() in {"s","sí","si"}
    failed=issues(samples,observed,manifest["version"],manifest["parts"][3]["sha256"],image)
    report=dict(start=start,end=datetime.now(timezone.utc).isoformat(),kind="manual" if args.manual else "usb",
                imageDigest=image,expectedImage=manifest["parts"][3]["sha256"],firmwareSha256=manifest["parts"][3]["sha256"],
                version=samples[-1]["version"],samples=samples,observed=observed,issues=failed,passed=not failed)
    if args.out:
        with args.out.open("x",encoding="utf-8") as file:
            json.dump(report,file,indent=2,ensure_ascii=False)
            file.write("\n")
    for item in failed:
        print("·",item)
    print("Cal revisar la placa." if failed else "Han passat les comprovacions seleccionades.")
    return 1 if failed else 0


if __name__=="__main__":
    try:
        sys.exit(main())
    except (OSError,ValueError,EOFError,ImportError) as error:
        print(f"Prova interrompuda · {error}",file=sys.stderr)
        sys.exit(2)
