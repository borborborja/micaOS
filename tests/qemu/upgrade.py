#!/usr/bin/env python3
"""Check an in-place RC8, RC9, RC10, RC11, RC12, RC13 or RC14 to RC15 settings migration on a disposable QEMU flash."""
from pathlib import Path
import argparse
import tempfile

from smoke import APP, BUILD, Machine, image


def preferences(vm, length, symbol="prefs"):
    start = vm.sym["Mica::(anonymous namespace)::" + symbol]
    assert start
    data = bytearray()
    offset = start % 4
    for pos in range(start - offset, start + length, 4):
        word = vm.request("human-monitor-command", **{"command-line": f"xp /1wx 0x{pos:x}"})
        data.extend(int(word.split(":")[-1].strip(), 16).to_bytes(4, "little"))
    return data[offset:offset+length]


def app(path, folder):
    # Only update app0 in the isolated 32 MiB flash. Preserve otadata, NVS
    # and LittleFS, including the previous firmware's unfinished recording.
    binary = (folder / f"{APP}.bin").read_bytes()
    assert 0 < len(binary) <= 0x480000 and binary[0] == 0xe9
    with path.open("r+b") as output:
        output.seek(0x10000)
        output.write(binary.ljust(0x480000, b"\xff"))


def run(previous):
    release = BUILD / "firmware"
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "flash.bin"
        image(path, previous)
        with Machine(path, previous) as vm:
            vm.wait(lambda: "cut power during recording" in vm.trace(), seconds=150)
            vm.request("stop")
            schema = int.from_bytes(preferences(vm, 4), "little")
            assert schema in (3, 4, 5)
            old = preferences(vm, {3:132, 4:152, 5:156}[schema])
            # If the previous scenario provisioned a wireless network, the
            # new table must include its exact 33+65 byte layout. Never log it.
            wifi = preferences(vm, 98, "wifi") if vm.sym.get("Mica::(anonymous namespace)::wifi") else b""
            assert old[4:9] == b"Bosc\0" and old[129:132] == bytes([1, 1, 2])
            assert "screen PIN saved" in vm.trace()
            if schema >= 4:
                assert old[132:139] == b"01D823\0" and "home hold, add, move and save OK" in vm.trace()
        print(f"Previous firmware wrote schema {schema}, custom name, swipes, lamp, alarms, PIN and notes", flush=True)

        app(path, release)
        for _ in range(2):
            with Machine(path, release) as vm:
                vm.wait(lambda: vm.read("rtc_stage") >= 2 and vm.read("(anonymous namespace)::state") == 1)
                vm.request("stop")
                assert not vm.read("Mica::storageError") & 255
                assert vm.read("Mica::locked") & 255
                now = preferences(vm, 156)
                if schema==5:
                    assert now==old
                else:
                    assert int.from_bytes(now[:4], "little")==5 and not any(now[151:153]) and now[4:132]==old[4:132]
                    assert now[132:151]==(old[132:151] if schema==4 else bytes(19))
                if wifi and wifi[0]:
                    known = preferences(vm, 108, "known")
                    assert known[8:10] == bytes([1, 1]) and known[10:108] == wifi
                assert "mount failed" not in vm.trace()
        if wifi and wifi[0]:
            print("Single wireless record migrated, SSID and credential retained privately across both boots", flush=True)
        print("Unmodified RC15 booted twice, retained all preferences, home order and PIN", flush=True)

        app(path, previous)
        with Machine(path, previous) as vm:
            vm.wait(lambda: "restored preferences and recovered note" in vm.trace(), seconds=100)
            assert "screen PIN verified" in vm.trace()
            if wifi and wifi[0]:
                assert preferences(vm, 98, "wifi") == wifi
            assert "gestures and lamp preferences restored" in vm.trace()
        print("Previous firmware re-read its settings, home, screen PIN and notes after RC15", flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("previous", type=Path, help="RC8, RC9, RC10, RC11, RC12, RC13 or RC14 build/qemu/test-firmware directory")
    run(parser.parse_args().previous.resolve())
