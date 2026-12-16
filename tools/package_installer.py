"""Package the built firmware as sparse, checksummed flash segments for Web Serial."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess


from halo_music import music_partition

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "firmware"
SITE = ROOT / "build" / "installer"


def partition_table(data):
    partitions = {}
    for pos in range(0, len(data), 32):
        entry = data[pos:pos + 32]
        if len(entry) < 32 or entry[:2] != b"\xaa\x50":
            break
        _, _, _, offset, size, label, _ = struct.unpack("<HBBII16sI", entry)
        partitions[label.rstrip(b"\0").decode("ascii")] = (offset, size)
    return partitions


def package(version, channel):
    args = (BUILD / "flash_args").read_text().splitlines()
    if not {"--flash-size", "32MB"}.issubset(args[0].split()):
        raise ValueError("Build the firmware for a 32 MB board")
    expected_flash_args = [
        ["0x0", "HaloWatch.ino.bootloader.bin"], ["0x8000", "HaloWatch.ino.partitions.bin"],
        ["0xe000", "boot_app0.bin"], ["0x10000", "HaloWatch.ino.bin"],
    ]
    if [line.split() for line in args[1:]] != expected_flash_args:
        raise ValueError("Unexpected firmware offsets or file names in flash_args")

    music_offset, music_size = music_partition(ROOT / "HaloWatch")
    partitions = partition_table((BUILD / "HaloWatch.ino.partitions.bin").read_bytes())
    if partitions.get("ffat") != (music_offset, music_size) or partitions.get("recordings") != (0x1010000, 0xFE0000):
        raise ValueError("The compiled table does not match the HaloWatch music and recording layout")
    if partitions.get("app0") != (0x10000, 0x480000) or partitions.get("nvs") != (0x9000, 0x5000):
        raise ValueError("The compiled table does not match the HaloWatch application and settings layout")

    files = [
        ("bootloader.bin", BUILD / "HaloWatch.ino.bootloader.bin", 0x0, 0x8000),
        ("partitions.bin", BUILD / "HaloWatch.ino.partitions.bin", 0x8000, 0x1000),
        ("boot_app0.bin", BUILD / "boot_app0.bin", 0xE000, 0x2000),
        ("firmware.bin", BUILD / "HaloWatch.ino.bin", *partitions["app0"]),
        ("music.bin", ROOT / "build" / "music" / "HaloWatch.bin", music_offset, music_size),
    ]
    parts = []
    for name, source, offset, capacity in files:
        data = source.read_bytes()
        if not 0 < len(data) <= capacity:
            raise ValueError(f"{source.name} does not fit its flash region")
        parts.append({"path": name, "offset": offset, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})

    SITE.mkdir(parents=True, exist_ok=True)
    for name, source, _, _ in files:
        shutil.copyfile(source, SITE / name)
    for name in ("index.html", "style.css"):
        shutil.copyfile(ROOT / "installer" / name, SITE / name)
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    docs_url = f"https://github.com/borborborja/HaloWatch/blob/{revision}/docs/openclaw.md"
    guide = (ROOT / "installer" / "openclaw.html").read_text(encoding="utf-8")
    (SITE / "openclaw.html").write_text(guide.replace("SOURCE_OPENCLAW_DOCS", docs_url), encoding="utf-8")
    shutil.copyfile(ROOT / "docs" / "screenshots" / "face.png", SITE / "face.png")
    shutil.copyfile(ROOT / "LICENSE", SITE / "LICENSE")
    manifest = {"name": "HaloWatch", "model": "ESP32-S3-Touch-AMOLED-1.75C", "version": version,
                "channel": channel, "parts": parts}
    (SITE / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version")
    parser.add_argument("--channel", choices=("candidate", "stable"), default="candidate")
    options = parser.parse_args()
    package(options.version, options.channel)
