#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/runtime path (v13)/build"
g++ -std=c++17 "$root/tests/error_log_path_sim.cpp" -o "$tmp/runtime path (v13)/build/waydroid_overlay"
out="$("$tmp/runtime path (v13)/build/waydroid_overlay")"
expected="$tmp/runtime path (v13)/build/error.log"
[[ "$out" == "$expected" ]]
grep -q 'ERROR_LOG_PATH_SIM=PASS' "$expected"
echo 'ERROR_LOG_NEXT_TO_EXECUTABLE=PASS'
