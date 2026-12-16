#!/bin/bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/Pont"
exec ./Inicia-el-pont.command --web
