#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
if [[ $(uname -s) == Darwin && $(uname -m) == arm64 && -x ./Mica-Pont-arm64 ]]; then
  exec ./Mica-Pont-arm64 "$@"
fi
if ! command -v python3 >/dev/null; then
  echo "Cal Python 3.9.2 o més recent amb el mòdul venv."
  exit 1
fi
exec python3 -B ./start.py "$@"
