#!/usr/bin/env python3
"""Pinned offline-after-first-build inputs for Pocket's QR reader and WSS client."""
import hashlib
from pathlib import Path
import tempfile
import urllib.request

cache = Path(__file__).resolve().parents[1] / "build" / "android-libs"
artifacts = {
    "com/google/zxing/core/3.6.0/core-3.6.0.jar":
        "79f35eddfe9d72b3a0c84324a712d6fd4c14263e34cff15cb2ab1f3fad6e5392",
    "org/java-websocket/Java-WebSocket/1.6.1/Java-WebSocket-1.6.1.jar":
        "4ad9ff6bb4d6910488a71b08d2a02545852ac327c37a38844f525f9e0332b6d5",
    "org/slf4j/slf4j-api/2.0.17/slf4j-api-2.0.17.jar":
        "7b751d952061954d5abfed7181c1f645d336091b679891591d63329c622eb832",
    "org/slf4j/slf4j-nop/2.0.17/slf4j-nop-2.0.17.jar":
        "3716f83649ec66161a2edefd4f49df34d1dd1c51cdcf941996c6987260f0a829",
}


def library(path, digest):
    dest = cache / Path(path).name
    if dest.exists() and hashlib.sha256(dest.read_bytes()).hexdigest() == digest:
        return dest
    with urllib.request.urlopen("https://repo.maven.apache.org/maven2/" + path, timeout=30) as src:
        data = src.read(2_000_000)
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected digest of {dest.name}")
    with tempfile.NamedTemporaryFile(dir=cache, delete=False) as tmp:
        tmp.write(data)
    Path(tmp.name).replace(dest)
    return dest


if __name__ == "__main__":
    cache.mkdir(parents=True, exist_ok=True)
    print(":".join(str(library(path, digest)) for path, digest in artifacts.items()))
