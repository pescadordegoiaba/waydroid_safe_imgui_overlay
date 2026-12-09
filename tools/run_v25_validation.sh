#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

echo '[1/12] baseline fingerprints / offsets'
python3 tools/verify_x86_64_profile.py

echo '[2/12] engine binary patch + disassembly'
python3 tools/verify_engine_patch_v25.py

echo '[3/12] post-match visual recovery simulation'
python3 tests/postmatch_visual_recovery_sim_v25.py

echo '[4/12] FPS90 scene-transition gate'
python3 tests/fps90_scene_gate_v25.py

echo '[5/12] runtime host-sim compile'
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v25_lobby_runtime.o

echo '[6/12] bridge/controller/menu compile'
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v25_lobby_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v25_lobby_controller.o
g++ -std=c++20 -I. -Ithird_party/imgui -fsyntax-only v25_port/menu.cpp
echo MENU_SYNTAX_V25=PASS

echo '[7/12] ABI + math/error logic'
g++ -std=c++20 -O2 -I. tests/x86_sysv_hitbox_abi.cpp -o /tmp/v25_lobby_abi
/tmp/v25_lobby_abi
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v25_lobby_math
/tmp/v25_lobby_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v25_lobby_e8720
/tmp/v25_lobby_e8720

echo '[8/12] runtime ring + bridge'
g++ -std=c++20 -O0 -I. -pthread tests/runtime_verbose_ring_test.cpp -o /tmp/v25_lobby_ring
/tmp/v25_lobby_ring
g++ -std=c++20 -O2 -fPIC -shared -I. tests/runtime_bridge_fixture.cpp -o /tmp/v25_lobby_fixture.so
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v25_lobby_bridge_test
/tmp/v25_lobby_bridge_test /tmp/v25_lobby_fixture.so

echo '[9/12] error.log path'
bash tests/error_log_path_sim.sh

echo '[10/12] injection flow simulation'
bash tests/injection_flow_sim_v25.sh

echo '[11/12] reproducible engine patch'
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
python3 tools/patch_engine_v25.py engine_patches/original/libil2cpp.so "$TMP/libil2cpp.so" >/tmp/v25_repro.log
cmp -s "$TMP/libil2cpp.so" engine_patches/patched/libil2cpp.so
sha256sum "$TMP/libil2cpp.so"
echo REPRODUCIBLE_PATCH_V25=PASS

echo '[12/12] source guards'
python3 - <<'PY'
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
p=Path('tools/patch_engine_v25.py').read_text()
i=Path('tools/inject_v25_runtime.sh').read_text()
m=Path('v25_port/menu.cpp').read_text()
assert 'v25-lobby-visual-recovery-fps90' in r
assert 'FPS90 deferred: Camera.main unavailable during scene transition' in r
assert 'set_target(kForcedRenderTargetFps);' in r and 'set_vsync(0);' in r
assert 'ERROR_CONSUME_IMPL' in p and 'central setter argument null' in p
assert 'POSTMATCH_CATCH_NEW' in p and 'MoveNext=false' in p
assert 'handler code=4' in p
assert 'runtime v25 lobby-visual-recovery/fps90 ativo' in i
assert 'Render target: 90 FPS (V25' in m
print('V25_SOURCE_GUARDS=PASS')
PY

echo LOBBY_VISUAL_RECOVERY_V25_VALIDATION=PASS
