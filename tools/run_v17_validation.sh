#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

echo '[1/13] static RE fingerprints + Error8720 flow'
python3 tools/verify_x86_64_profile.py
python3 tools/verify_verbose_diag_v17.py

echo '[2/13] runtime host compile'
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v17_runtime.o

echo '[3/13] bridge/controller compile'
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v17_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v17_controller.o

echo '[4/13] menu syntax'
g++ -std=c++20 -I. -Ithird_party/imgui -fsyntax-only v25_port/menu.cpp
echo MENU_SYNTAX_V17=PASS

echo '[5/13] SysV ABI'
g++ -std=c++20 -O2 -I. tests/x86_sysv_hitbox_abi.cpp -o /tmp/v17_abi
/tmp/v17_abi

echo '[6/13] hitbox math + Error8720 logic'
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v17_math
/tmp/v17_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v17_e8720
/tmp/v17_e8720

echo '[7/13] verbose ring burst/wrap'
g++ -std=c++20 -O0 -I. -pthread tests/runtime_verbose_ring_test.cpp -o /tmp/runtime_verbose_ring_v17
/tmp/runtime_verbose_ring_v17

echo '[8/13] runtime bridge regular'
g++ -std=c++20 -O2 -fPIC -shared -I. tests/runtime_bridge_fixture.cpp -o /tmp/v17_fixture.so
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v17_bridge_test
/tmp/v17_bridge_test /tmp/v17_fixture.so

echo '[9/13] runtime bridge ring wrap'
g++ -std=c++20 -fPIC -shared -I. tests/runtime_bridge_wrap_fixture.cpp -o /tmp/libv17wrap.so
g++ -std=c++20 -I. tests/runtime_bridge_wrap_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/runtime_bridge_wrap_v17
/tmp/runtime_bridge_wrap_v17 /tmp/libv17wrap.so

echo '[10/13] anonymous shared block discovery'
g++ -std=c++20 -I. tests/runtime_bridge_anonymous_test.cpp v25_port/runtime_bridge.cpp -o /tmp/runtime_bridge_anonymous_v17
/tmp/runtime_bridge_anonymous_v17

echo '[11/13] error.log path'
bash tests/error_log_path_sim.sh

echo '[12/13] injection flow'
bash tests/injection_flow_sim_v17.sh

echo '[13/13] source guards'
python3 - <<'PY'
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
p=Path('v25_port/runtime_protocol.hpp').read_text()
m=Path('modding.cpp').read_text()
assert 'RVA_ERROR8720_UPDATE = 0x16EA30F' in r
assert 'orig_error8720_update(self,mi);' in r
assert 'ENTER O2E0509941.Update' in r and 'EXIT O2E0509941.Update' in r
assert 'caller_rva_from_return(__builtin_return_address(0))' in r
assert 'POLICY_ENTRY actor=' in r and 'DEPS manager=' in r and 'LIFECYCLE change=' in r
assert 'kRuntimeVersion = 17u' in p and 'kRuntimeLogSlots = 2048' in p and 'kRuntimeLogText = 768' in p
assert 'HOST_RUNTIME_LOST_LAST_STATUS' in m and 'HOST_CRASH_CORRELATION' in m and 'HOST_LOG_GAP' in m
print('V17_DIAGNOSTIC_SOURCE_GUARDS=PASS')
PY

echo VERBOSE_DIAGNOSTICS_V17_VALIDATION=PASS
