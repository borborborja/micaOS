#!/usr/bin/env python3
"""Check an in-place RC8, RC9 or RC10 to RC11 settings migration on a disposable QEMU flash."""
from pathlib import Path
import argparse
import tempfile

from smoke import APP, BUILD, Machine, image


def preferences(vm, length):
    start = vm.sym["Mica::(anonymous namespace)::prefs"]
    assert start and start % 4 == 0
    data = bytearray()
    for pos in range(start, start + length, 4):
        word = vm.request("human-monitor-command", **{"command-line": f"xp /1wx 0x{pos:x}"})
        data.extend(int(word.split(":")[-1].strip(), 16).to_bytes(4, "little"))
    return data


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
            assert schema in (3, 4)
            old = preferences(vm, 152 if schema == 4 else 132)
            assert old[4:9] == b"Bosc\0" and old[129:132] == bytes([1, 1, 2])
            assert "screen PIN saved" in vm.trace()
            if schema == 4:
                assert old[132:139] == b"01D823\0" and "home hold, add, move and save OK" in vm.trace()
        print(f"Previous firmware wrote schema {schema}, custom name, swipes, lamp, alarms, PIN and notes", flush=True)

        app(path, release)
        for _ in range(2):
            with Machine(path, release) as vm:
                vm.wait(lambda: vm.read("rtc_stage") >= 2 and vm.read("(anonymous namespace)::state") == 1)
                vm.request("stop")
                assert not vm.read("Mica::storageError") & 255
                assert vm.read("Mica::locked") & 255
                now = preferences(vm, 152)
                assert int.from_bytes(now[:4], "little") == 4 and now[4:132] == old[4:132]
                assert now[132:151] == (old[132:151] if schema == 4 else bytes(19))
                assert "mount failed" not in vm.trace()
        print("Unmodified RC11 booted twice, retained all preferences, home order and PIN", flush=True)

        app(path, previous)
        with Machine(path, previous) as vm:
            vm.wait(lambda: "restored preferences and recovered note" in vm.trace(), seconds=100)
            assert "screen PIN verified" in vm.trace()
            assert "gestures and lamp preferences restored" in vm.trace()
        print("Previous firmware re-read its settings, home, screen PIN and notes after RC11", flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("previous", type=Path, help="RC8, RC9 or RC10 build/qemu/test-firmware directory")
    run(parser.parse_args().previous.resolve())
