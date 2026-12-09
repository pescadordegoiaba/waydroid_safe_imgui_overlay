#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cd "$ROOT"

echo '[1/11] perfil x86_64 + RE shot-ray pipeline'
python3 tools/verify_x86_64_profile.py
python3 tools/verify_shot_ray_pipeline_v15.py
python3 tools/verify_error8720_static.py

echo '[2/11] runtime host-sim'
g++ -std=c++17 -Wall -Wextra -Wpedantic -DWAYDROID_RUNTIME_HOST_SIM -I. -fPIC -c android_runtime/v25_runtime.cpp -o "$TMP/runtime.o"

echo '[3/11] bridge/controller'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/runtime_bridge.cpp -o "$TMP/bridge.o"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -c v25_port/feature_controller.cpp -o "$TMP/controller.o"

echo '[4/11] hitbox math + shot-ray assist math'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/hitbox_math_test.cpp -o "$TMP/hitbox_math"
"$TMP/hitbox_math"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/shot_ray_assist_math_test.cpp -o "$TMP/shot_ray_math"
"$TMP/shot_ray_math"

echo '[5/11] ESP + manager tests'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/esp_policy_test.cpp -o "$TMP/esp_policy"
"$TMP/esp_policy"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/manager_resolution_test.cpp -o "$TMP/manager"
"$TMP/manager"

echo '[6/11] bridge named/anonymous'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -fPIC -shared tests/runtime_bridge_fixture.cpp -o "$TMP/libwaydroid_v25_runtime.so"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o "$TMP/bridge_test"
"$TMP/bridge_test" "$TMP/libwaydroid_v25_runtime.so"
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/runtime_bridge_anonymous_test.cpp v25_port/runtime_bridge.cpp -o "$TMP/bridge_anon"
"$TMP/bridge_anon"

echo '[7/11] guards source v15'
python3 - <<'PY'
from pathlib import Path
R=Path('.')
r=(R/'android_runtime/v25_runtime.cpp').read_text()
p=(R/'v25_port/runtime_protocol.hpp').read_text()
m=(R/'v25_port/menu.cpp').read_text()
mod=(R/'modding.cpp').read_text()
h=(R/'v25_port/hitbox_math.hpp').read_text()
assert 'kRuntimeVersion = 15u' in p
assert 'Unity 6000.3.13f1 x86_64 v15' in r
assert 'HB_FIRE_PIPELINE = 1u << 8' in p
assert 'RVA_FIRE_PIPELINE    = 0x1A4FA75' in r
assert 'install_hook(RVA_FIRE_PIPELINE' in r
assert 'RVA_TRANSFORM_SET_LOCAL_SCALE' not in r
assert 'TransformSetLocalScaleFn' not in r
assert 'apply_geometry_native_scale' not in r
assert 'minimal_unit_sphere_steer' in h and 'minimal_unit_sphere_steer' in r
assert 'orig_hit_ray(geo,corrected' in r
ray=r[r.index('bool hook_hit_ray('):r.index('bool hook_hit_threshold(')]
thr=r[r.index('bool hook_hit_threshold('):r.index('\n\nvoid hook_audio',r.index('bool hook_hit_threshold('))]
for body in (ray,thr):
    assert 'return native;' in body
    assert 'expanded_hit' not in body
    assert 'set_localScale' not in body
assert 'Shot-Ray Assist (recomendado)' in m
assert 'RLC_SHOT_ASSIST' in p and 'SHOT_RAY_ASSIST' in mod
assert 'calls_fire_pipeline' in p and 'shot_assist_applied' in p
assert 'last_shot_assist_ms' in mod and 'last_assist_ms=' in mod
print('V15_SOURCE_GUARDS=PASS')
PY

echo '[8/11] menu syntax'
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. -Ithird_party/imgui -fsyntax-only v25_port/menu.cpp

echo '[9/11] scripts'
bash -n tools/build_android_payloads.sh tools/inject_v25_runtime.sh tools/v25_runtime_diag.sh tests/injection_flow_sim_v15.sh

echo '[10/11] error.log path'
./tests/error_log_path_sim.sh

echo '[11/11] injection sim v15'
./tests/injection_flow_sim_v15.sh

echo 'SHOT_RAY_ASSIST_V15_VALIDATION=PASS'
