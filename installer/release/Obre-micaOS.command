#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if open -Ra "Google Chrome" 2>/dev/null; then
  exec open -a "Google Chrome" "Comenca-aqui.html"
elif open -Ra "Microsoft Edge" 2>/dev/null; then
  exec open -a "Microsoft Edge" "Comenca-aqui.html"
fi
exec open "Comenca-aqui.html"
