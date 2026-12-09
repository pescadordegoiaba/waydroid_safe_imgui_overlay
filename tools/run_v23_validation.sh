#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

echo '[1/11] baseline fingerprints / offsets'
python3 tools/verify_x86_64_profile.py

echo '[2/11] engine binary patch + metadata RE'
python3 tools/verify_engine_patch_v24.py

echo '[3/11] FormatException fallback simulation'
python3 tests/format_fallback_sim_v23.py

echo '[4/11] FPS90 source/disassembly guards'
python3 tests/fps90_source_guard_v23.py

echo '[5/11] runtime host compile'
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v23_runtime.o

echo '[6/11] bridge/controller/menu compile'
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v23_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v23_controller.o
g++ -std=c++20 -I. -Ithird_party/imgui -fsyntax-only v25_port/menu.cpp
echo MENU_SYNTAX_V24=PASS

echo '[7/11] ABI + math/error logic'
g++ -std=c++20 -O2 -I. tests/x86_sysv_hitbox_abi.cpp -o /tmp/v23_abi
/tmp/v23_abi
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v23_math
/tmp/v23_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v23_e8720
/tmp/v23_e8720

echo '[8/11] runtime ring + bridge'
g++ -std=c++20 -O0 -I. -pthread tests/runtime_verbose_ring_test.cpp -o /tmp/v23_ring
/tmp/v23_ring
g++ -std=c++20 -O2 -fPIC -shared -I. tests/runtime_bridge_fixture.cpp -o /tmp/v23_fixture.so
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v23_bridge_test
/tmp/v23_bridge_test /tmp/v23_fixture.so

echo '[9/11] error.log path'
bash tests/error_log_path_sim.sh

echo '[10/11] injection flow'
bash tests/injection_flow_sim_v23.sh

echo '[11/11] source guards'
python3 - <<'PY'
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
p=Path('v25_port/runtime_protocol.hpp').read_text()
m=Path('v25_port/menu.cpp').read_text()
assert 'kRuntimeVersion = 18u' in p  # shared ABI unchanged
assert 'v24-postmatch-recovery-fps90' in r
assert 'RVA_APPLICATION_SET_TARGET_FRAMERATE = 0x2A5FAF4' in r
assert 'RVA_QUALITY_SET_VSYNC_COUNT = 0x2A7849E' in r
assert 'set_target(kForcedRenderTargetFps);' in r and 'set_vsync(0);' in r
assert 'enforce_render_target_90fps();' in r
assert 'Render target: 90 FPS' in m
assert 'RVA_ERROR8720_UPDATE' not in r and 'hook_error8720_update' not in r
print('V24_SOURCE_GUARDS=PASS')
PY

echo ENGINE_FORMAT_FPS90_V24_VALIDATION=PASS
