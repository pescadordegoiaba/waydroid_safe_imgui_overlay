#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
cxx="${CXX:-g++}"
cd "$root"

python3 tools/verify_x86_64_profile.py
python3 tools/verify_error8720_static.py

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/error8720_logic_test.cpp -o /tmp/error8720_logic_test
/tmp/error8720_logic_test

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/hitbox_math_test.cpp -o /tmp/hitbox_math_v12
/tmp/hitbox_math_v12
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/esp_policy_test.cpp -o /tmp/esp_policy_v12
/tmp/esp_policy_v12
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/manager_resolution_test.cpp -o /tmp/manager_resolution_v12
/tmp/manager_resolution_v12

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -DWAYDROID_RUNTIME_HOST_SIM -I. -fPIC -c android_runtime/v25_runtime.cpp -o /tmp/v25_runtime_v12.o
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/runtime_bridge.cpp -o /tmp/runtime_bridge_v12.o
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/feature_controller.cpp -o /tmp/feature_controller_v12.o

TMP_BRIDGE="$(mktemp -d)"
trap 'rm -rf "$TMP_BRIDGE"' EXIT
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. -fPIC -shared tests/runtime_bridge_fixture.cpp -o "$TMP_BRIDGE/libwaydroid_v25_runtime.so"
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o "$TMP_BRIDGE/runtime_bridge_test"
"$TMP_BRIDGE/runtime_bridge_test" "$TMP_BRIDGE/libwaydroid_v25_runtime.so"

python3 - <<'PY'
from pathlib import Path
r=Path('v25_port/runtime_protocol.hpp').read_text()
m=Path('v25_port/menu.cpp').read_text()
c=Path('android_runtime/v25_runtime.cpp').read_text()
assert 'kRuntimeVersion = 12u' in r
assert 'Modo dos hooks de hitbox' in m
assert 'Native-only / telemetria' in m
assert 'Ray expansion only' in m and 'Threshold expansion only' in m
assert 'error8720_global_text' in r and 'error8720_source_text' in r
assert 'SLOT_ERROR8720_SOURCE_CLASS = 0x3068860' in c
assert 'SLOT_ERROR8720_GLOBAL_CLASS = 0x306A2C0' in c
assert 'sound_enabled&&game_object' in c
assert 'RuntimeLogEvent' in r and 'kRuntimeLogSlots = 256' in r
assert 'RLC_ERROR8720_ARMED' in r and 'ERROR 8720 ARMED' in c
assert 'RLC_RAY_EXPANDED' in r and 'RLC_THRESHOLD_EXPANDED' in c
assert 'runtime_eventf(RLC_TELEMETRY' in c
bridge=Path('v25_port/runtime_bridge.cpp').read_text()
modding=Path('modding.cpp').read_text()
main=Path('main.cpp').read_text()
assert 'read_log_events' in bridge
assert 'ERROR8720_CONTEXT' in modding and 'error.log' in main
assert 'executable_directory()/"error.log"' in main
print('V12_SOURCE_GUARDS=PASS')
PY

echo 'ERROR8720_V12_VALIDATION=PASS'
