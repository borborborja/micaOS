#!/usr/bin/env bash
# Home Assistant runs in a disposable profile on 127.0.0.1. No discovery,
# host cameras, existing Home Assistant accounts or hardware ports.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
lab="$PWD/build/ha-lab"
mkdir -p "$lab/home" "$lab/cache"
export HOME="$lab/home" UV_CACHE_DIR="$lab/cache" UV_PYTHON_INSTALL_DIR="$lab/pythons"
for arg in "$@"; do
  if [[ "$arg" != "--qemu" && "$arg" != "--web" ]]; then
    echo "Usage: tools/check_home.sh [--qemu] [--web]" >&2
    exit 2
  fi
done
if [[ " $* " == *" --qemu "* && ! -f build/qemu/test-firmware/HaloWatch.ino.bin ]]; then
  echo "Build the emulated board first with tools/check_qemu.sh" >&2
  exit 2
fi
command -v ffmpeg >/dev/null
python="$lab/venv/bin/python"
if [[ ! -x "$python" ]];then
  uv venv --python 3.14.7 "$lab/venv"
fi
uv pip install --python "$python" homeassistant==2026.12.2 websockets==15.0.1 PyTurboJPEG==1.8.3 numpy==2.3.2 pyserial==3.5
"$python" -c 'from turbojpeg import TurboJPEG; TurboJPEG()' || {
  echo "Install libturbojpeg (macOS: brew install jpeg-turbo)." >&2
  exit 1
}
exec "$python" tests/net/home_live.py "$@"
