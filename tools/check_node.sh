#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
# Debian/Ubuntu: libcjson-dev libsodium-dev pkg-config
read -r -a flags <<< "$(pkg-config --cflags --libs libcjson libsodium)"
"${CXX:-c++}" -IHaloWatch/src -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-sanitize-recover=all tests/node.cpp "${flags[@]}" -o build/check-node
build/check-node
