#!/usr/bin/env bash
# Requires the host mbedTLS and Ogg fixture from tools/check_native.sh.
# All incoming DAV requests stay on an ephemeral TLS listener on loopback.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ $# -gt 1 || ( $# -eq 1 && "$1" != "--qemu" ) ]]; then
  echo 'Usage: tools/check_webdav.sh [--qemu]' >&2
  exit 2
fi
py="${MICA_DAV_PYTHON:-build/lab/dav13/bin/python}"
if [[ ! -s build/test.ogg || ! -s build/mbed-host/library/libmbedcrypto.a ]]; then
  echo 'Run tools/check_native.sh before the WebDAV test.' >&2
  exit 1
fi
if ! "$py" -c 'from wsgidav.wsgidav_app import WsgiDAVApp' 2>/dev/null; then
  echo 'Set MICA_DAV_PYTHON to a Python with WsgiDAV 4.4.1 (see docs/desenvolupament.md).' >&2
  exit 1
fi
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all \
  -Itests/dav -IHaloWatch/src -Ibuild/mbedtls-3.6.6/include -Lbuild/mbed-host/library \
  tests/dav/transfer.cpp -lmbedcrypto -lcurl -o build/dav-copy
"$py" -B tests/dav/check.py
if [[ $# -eq 1 ]]; then
  "$py" -Bu tests/dav/xtensa.py
fi
