#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
RESULTS="$TMP/results"
PAYLOAD="$RESULTS/payloads/x86_64"
mkdir -p "$PAYLOAD" "$TMP/bin"

# Arquivos locais mínimos para impedir rebuild durante a simulação.
printf 'dummy-so\n' > "$PAYLOAD/libwaydroid_v25_runtime.so"
printf '#!/bin/sh\nexit 0\n' > "$PAYLOAD/AndKittyInjector"
chmod +x "$PAYLOAD/AndKittyInjector"
source_hash="$(cat \
  "$ROOT/android_runtime/v25_runtime.cpp" \
  "$ROOT/android_runtime/CMakeLists.txt" \
  "$ROOT/v25_port/runtime_protocol.hpp" \
  "$ROOT/v25_port/hitbox_math.hpp" \
  "$ROOT/v25_port/esp_policy.hpp" \
  "$ROOT/v25_port/match_hub_policy.hpp" | sha256sum | awk '{print $1}')"
mkdir -p "$RESULTS/payloads"
printf 'v25_runtime_source_sha256=%s\n' "$source_hash" > "$RESULTS/payloads/manifest.txt"

cat > "$TMP/bin/waydroid" <<'FAKE'
#!/usr/bin/env bash
set -euo pipefail
printf '%q ' "$@" >> "${FAKE_WAYDROID_LOG}"
printf '\n' >> "${FAKE_WAYDROID_LOG}"
args="$*"
if [[ "$args" == "shell -- getprop ro.product.cpu.abi" ]]; then
  echo x86_64; exit 0
fi
if [[ "$args" == "shell -- pidof "* ]]; then
  echo 4242; exit 0
fi
if [[ "$args" == *"AndKittyInjector --package com.criticalforceentertainment.criticalops --libs /data/local/tmp/waydroid_v25/libwaydroid_v25_runtime.so"* ]]; then
  echo "[Injector] package-mode accepted"; exit 0
fi
if [[ "$args" == *"grep -F libwaydroid_v25_runtime.so /proc/4242/maps"* ]]; then
  echo "7f120000-7f130000 r-xp 00000000 00:00 0 /data/local/tmp/waydroid_v25/libwaydroid_v25_runtime.so"; exit 0
fi
if [[ "$args" == *"logcat -d -s V25_X86_RUNTIME:I"* ]]; then
  echo "I/V25_X86_RUNTIME: JNI_OnLoad pid=4242 key=0x539; starting installer"
  echo "I/V25_X86_RUNTIME: installed pid=4242 base=0x7f120000 hooks=0x3ff"
  exit 0
fi
# Somente as cópias base64 recebem stdin; mkdir/chmod devem retornar imediatamente.
if [[ "$args" == *"base64 -d"* ]]; then cat >/dev/null || true; fi
exit 0
FAKE
chmod +x "$TMP/bin/waydroid"

cat > "$TMP/bin/id" <<'FAKE'
#!/usr/bin/env bash
if [[ "${1:-}" == "-u" ]]; then
  echo 0
  exit 0
fi
exec /usr/bin/id "$@"
FAKE
chmod +x "$TMP/bin/id"

export FAKE_WAYDROID_LOG="$TMP/waydroid.args"
output="$(PATH="$TMP/bin:$PATH" COPS_RESULTS_DIR="$RESULTS" "$ROOT/tools/inject_v26_runtime.sh" 2>&1)"
printf '%s\n' "$output"
grep -q -- '--package com.criticalforceentertainment.criticalops' "$FAKE_WAYDROID_LOG"
if grep -q -- '--pid' "$FAKE_WAYDROID_LOG"; then
  echo 'FAIL: injector recebeu --pid' >&2
  exit 1
fi
grep -q 'OK: runtime v26 match-hub/fps90 ativo, JNI_OnLoad executado e hooks=0x3FF.' <<<"$output"
echo 'INJECTION_FLOW_SIM_V26=PASS'
