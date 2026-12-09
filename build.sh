#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
if [[ -f build/CMakeCache.txt ]]; then
  cached="$(grep -m1 '^CMAKE_HOME_DIRECTORY:INTERNAL=' build/CMakeCache.txt | cut -d= -f2- || true)"
  if [[ -n "$cached" && "$cached" != "$ROOT" ]]; then
    echo "Cache CMake pertence a outro checkout ($cached); limpando build/ ..."
    rm -rf build
  fi
fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
echo
echo "Binário gerado em: build/waydroid_overlay"
