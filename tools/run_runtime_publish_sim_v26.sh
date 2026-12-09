#!/usr/bin/env bash
# tools/run_runtime_publish_sim_v26.sh — build + run do host-sim do publish/bridge V26.
# Nao precisa de root, NDK, Waydroid nem do jogo. Usa g++ do host.
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
src="${project_root}/tests/runtime_publish_sim_v26.cpp"
out="${SIM_OUT:-${project_root}/build/host/runtime_publish_sim_v26}"
log="${SIM_LOG:-${project_root}/docs/VALIDATION_RUNTIME_PUBLISH_SIM_V26.log}"

mkdir -p "$(dirname "$out")" "$(dirname "$log")"
cxx="${CXX:-g++}"

"$cxx" -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-variable \
  -Wno-unused-function -DWAYDROID_RUNTIME_HOST_SIM \
  "$src" -o "$out" 2>&1 | tee "$log.build"

{ echo "== runtime_publish_sim_v26 =="; date -Is; "$out"; } 2>&1 | tee "$log"
echo "bin: $out"
echo "log: $log"