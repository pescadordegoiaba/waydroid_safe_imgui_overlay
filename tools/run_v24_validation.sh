#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo '[1/8] engine patch/disassembly'
python3 tools/verify_engine_patch_v24.py
echo '[2/8] post-match recovery logic sim'
python3 tests/postmatch_recovery_sim_v24.py
echo '[3/8] runtime host-sim compile'
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v24_runtime.o
echo '[4/8] bridge/controller compile'
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v24_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v24_controller.o
echo '[5/8] core math/error tests'
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v24_math
/tmp/v24_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v24_e8720
/tmp/v24_e8720
echo '[6/8] runtime ring/bridge'
g++ -std=c++20 -O0 -I. -pthread tests/runtime_verbose_ring_test.cpp -o /tmp/v24_ring
/tmp/v24_ring
echo '[7/8] injection flow simulation'
bash tests/injection_flow_sim_v24.sh
echo '[8/8] source guards'
python3 - <<'PY'
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
assert 'v24-postmatch-recovery-fps90' in r
assert 'kForcedRenderTargetFps = 90' in r
p=Path('tools/patch_engine_v24.py').read_text()
assert '0x16e797b' in p
assert '0x208eca7' not in p
print('V24_SOURCE_GUARDS=PASS')
PY
echo POSTMATCH_BLACKSCREEN_V24_VALIDATION=PASS
