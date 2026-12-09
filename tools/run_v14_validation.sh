#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cd "$ROOT"

echo '[1/10] perfil x86_64 + RE native-scale'
python3 tools/verify_x86_64_profile.py
python3 tools/verify_hitbox_native_scale_v14.py

echo '[2/10] runtime host-sim'
g++ -std=c++17 -Wall -Wextra -Wpedantic -DWAYDROID_RUNTIME_HOST_SIM -I. -fPIC -c android_runtime/v25_runtime.cpp -o "$TMP/runtime.o"

echo '[3/10] bridge/controller'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/runtime_bridge.cpp -o "$TMP/bridge.o"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/feature_controller.cpp -o "$TMP/controller.o"

echo '[4/10] hitbox math + native Transform scale simulation'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/hitbox_math_test.cpp -o "$TMP/hitbox_math"
"$TMP/hitbox_math"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/native_scale_hitbox_test.cpp -o "$TMP/native_scale"
"$TMP/native_scale"

echo '[5/10] ESP + manager tests'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/esp_policy_test.cpp -o "$TMP/esp_policy"
"$TMP/esp_policy"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/manager_resolution_test.cpp -o "$TMP/manager"
"$TMP/manager"

echo '[6/10] bridge named/anonymous'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -fPIC -shared tests/runtime_bridge_fixture.cpp -o "$TMP/libwaydroid_v25_runtime.so"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o "$TMP/bridge_test"
"$TMP/bridge_test" "$TMP/libwaydroid_v25_runtime.so"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/runtime_bridge_anonymous_test.cpp v25_port/runtime_bridge.cpp -o "$TMP/bridge_anon"
"$TMP/bridge_anon"

echo '[7/10] guards source v14'
python3 - <<'PY'
from pathlib import Path
R=Path('.')
r=(R/'android_runtime/v25_runtime.cpp').read_text()
p=(R/'v25_port/runtime_protocol.hpp').read_text()
m=(R/'v25_port/menu.cpp').read_text()
assert 'kRuntimeVersion = 14u' in p
assert 'Unity 6000.3.13f1 x86_64 v14' in r
assert 'RVA_TRANSFORM_SET_LOCAL_SCALE = 0x2AB5CA9' in r
assert 'FIELD_GEOMETRY_CONFIG = 0x30' in r and 'FIELD_GEOMETRY_CONFIG_SCALE = 0x38' in r
ray=r[r.index('bool hook_hit_ray('):r.index('bool hook_hit_threshold(')]
thr=r[r.index('bool hook_hit_threshold('):r.index('\n\nvoid hook_audio',r.index('bool hook_hit_threshold('))]
for body in (ray,thr):
    assert 'expanded_hit' not in body
    assert 'policy_lookup' not in body
    assert 'return native;' in body
assert 'Native Geometry Scale (recomendado)' in m
assert 'hitbox_scale_applied' in p and 'hitbox_scale_restored' in p and 'hitbox_scale_failures' in p
print('V14_SOURCE_GUARDS=PASS')
PY

echo '[8/10] scripts'
bash -n tools/build_android_payloads.sh tools/inject_v25_runtime.sh tools/v25_runtime_diag.sh tests/injection_flow_sim_v14.sh

echo '[9/10] error.log path'
./tests/error_log_path_sim.sh

echo '[10/10] injection sim v14'
./tests/injection_flow_sim_v14.sh

echo 'HITBOX_NATIVE_SCALE_V14_VALIDATION=PASS'
