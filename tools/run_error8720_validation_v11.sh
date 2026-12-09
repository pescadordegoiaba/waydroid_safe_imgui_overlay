#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
cxx="${CXX:-g++}"
cd "$root"

python3 tools/verify_x86_64_profile.py
python3 tools/verify_error8720_static.py

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/error8720_logic_test.cpp -o /tmp/error8720_logic_test
/tmp/error8720_logic_test

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/hitbox_math_test.cpp -o /tmp/hitbox_math_v11
/tmp/hitbox_math_v11
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/esp_policy_test.cpp -o /tmp/esp_policy_v11
/tmp/esp_policy_v11
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. tests/manager_resolution_test.cpp -o /tmp/manager_resolution_v11
/tmp/manager_resolution_v11

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -DWAYDROID_RUNTIME_HOST_SIM -I. -fPIC -c android_runtime/v25_runtime.cpp -o /tmp/v25_runtime_v11.o
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/runtime_bridge.cpp -o /tmp/runtime_bridge_v11.o

python3 - <<'PY'
from pathlib import Path
r=Path('v25_port/runtime_protocol.hpp').read_text()
m=Path('v25_port/menu.cpp').read_text()
c=Path('android_runtime/v25_runtime.cpp').read_text()
assert 'kRuntimeVersion = 11u' in r
assert 'Modo dos hooks de hitbox' in m
assert 'Native-only / telemetria' in m
assert 'Ray expansion only' in m and 'Threshold expansion only' in m
assert 'error8720_global_text' in r and 'error8720_source_text' in r
assert 'SLOT_ERROR8720_SOURCE_CLASS = 0x3068860' in c
assert 'SLOT_ERROR8720_GLOBAL_CLASS = 0x306A2C0' in c
assert 'sound_enabled&&game_object' in c
print('V11_SOURCE_GUARDS=PASS')
PY

echo 'ERROR8720_V11_VALIDATION=PASS'
