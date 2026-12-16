#!/usr/bin/env python3
"""List or export HaloWatch voice or stereo WAV files over the USB serial port."""

import argparse
import os
from pathlib import Path
import tempfile
import time
import zlib

import serial


def status_line(device, prefix=b"WAV ", seconds=10):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        line = device.readline(256).strip()
        if line.startswith(b"WAV ERROR "):
            raise RuntimeError(line[10:].decode("utf-8", errors="replace"))
        if line.startswith(prefix):
            return line
    raise RuntimeError("The watch did not respond. Check the port and close any serial monitor.")


def list_recordings(device):
    device.write(b"wav list\n")
    header = status_line(device, b"WAV LIST ")
    count = int(header.split()[-1])
    for _ in range(count):
        clip, frames = map(int, device.readline(128).split())
        seconds = frames / 24_000
        print(f"R{clip:03d}.wav  {seconds:.1f} s")
    if status_line(device, b"WAV END") != b"WAV END":
        raise RuntimeError("Incomplete recording list")
    if not count:
        print("No recordings")


def export_recording(device, clip, path):
    if path.exists():
        raise FileExistsError(path)
    device.write(f"wav {clip}\n".encode("ascii"))
    header = status_line(device, b"WAV FILE ")
    response_clip, size = map(int, header.split()[2:])
    if response_clip != clip or not 44 < size <= 420 * 1024 * 1024:
        raise RuntimeError("Unexpected WAV header")

    with tempfile.TemporaryDirectory(prefix=".halowatch-", dir=path.parent) as temp:
        partial = Path(temp, "recording.wav")
        crc = 0
        remaining = size
        with partial.open("wb") as file:
            while remaining:
                chunk = device.read(min(remaining, 16 * 1024))
                if not chunk:
                    raise RuntimeError("The transfer stopped before the full WAV arrived")
                file.write(chunk)
                crc = zlib.crc32(chunk, crc)
                remaining -= len(chunk)
        trailer = status_line(device, b"WAV END ")
        if int(trailer.split()[-1], 16) != crc:
            raise RuntimeError("WAV checksum mismatch")
        os.link(partial, path)
    print(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="USB serial port, e.g. /dev/cu.usbmodem101")
    parser.add_argument("id", type=int, nargs="?", help="Recording number. Omit to list recordings.")
    parser.add_argument("--output", type=Path, help="Destination WAV. Default is Rxxx.wav.")
    args = parser.parse_args()
    if args.id is not None and not 0 < args.id < 0xFFFFFFFF:
        parser.error("Recording number must be positive")
    if args.output and args.id is None:
        parser.error("--output requires a recording number")
    try:
        with serial.Serial(args.port, 115200, timeout=2, write_timeout=2) as device:
            device.reset_input_buffer()
            if args.id is None:
                list_recordings(device)
            else:
                export_recording(device, args.id, args.output or Path(f"R{args.id:03d}.wav"))
    except (OSError, RuntimeError, ValueError, serial.SerialException) as exc:
        parser.exit(1, f"{exc}\n")


if __name__ == "__main__":
    main()
