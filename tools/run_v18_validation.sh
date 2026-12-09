#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

echo '[1/13] static RE fingerprints + Error8720/gate semantics'
python3 tools/verify_x86_64_profile.py
python3 tools/verify_v18_gate_watch.py

echo '[2/13] runtime host compile'
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v18_runtime.o

echo '[3/13] bridge/controller compile'
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v18_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v18_controller.o

echo '[4/13] menu syntax'
g++ -std=c++20 -I. -Ithird_party/imgui -fsyntax-only v25_port/menu.cpp
echo MENU_SYNTAX_V18=PASS

echo '[5/13] SysV ABI'
g++ -std=c++20 -O2 -I. tests/x86_sysv_hitbox_abi.cpp -o /tmp/v18_abi
/tmp/v18_abi

echo '[6/13] hitbox math + Error8720 logic'
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v18_math
/tmp/v18_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v18_e8720
/tmp/v18_e8720

echo '[7/13] verbose ring burst/wrap'
g++ -std=c++20 -O0 -I. -pthread tests/runtime_verbose_ring_test.cpp -o /tmp/runtime_verbose_ring_v18
/tmp/runtime_verbose_ring_v18

echo '[8/13] runtime bridge + true-native control'
g++ -std=c++20 -O2 -fPIC -shared -I. tests/runtime_bridge_fixture.cpp -o /tmp/v18_fixture.so
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v18_bridge_test
/tmp/v18_bridge_test /tmp/v18_fixture.so

echo '[9/13] runtime bridge ring wrap'
g++ -std=c++20 -fPIC -shared -I. tests/runtime_bridge_wrap_fixture.cpp -o /tmp/libv18wrap.so
g++ -std=c++20 -I. tests/runtime_bridge_wrap_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/runtime_bridge_wrap_v18
/tmp/runtime_bridge_wrap_v18 /tmp/libv18wrap.so

echo '[10/13] anonymous shared block discovery'
g++ -std=c++20 -I. tests/runtime_bridge_anonymous_test.cpp v25_port/runtime_bridge.cpp -o /tmp/runtime_bridge_anonymous_v18
/tmp/runtime_bridge_anonymous_v18

echo '[11/13] error.log path'
bash tests/error_log_path_sim.sh

echo '[12/13] injection flow'
bash tests/injection_flow_sim_v18.sh

echo '[13/13] source guards'
python3 - <<'PY'
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
p=Path('v25_port/runtime_protocol.hpp').read_text()
b=Path('v25_port/runtime_bridge.cpp').read_text()
m=Path('modding.cpp').read_text()
assert 'kRuntimeVersion = 18u' in p
assert 'std::numeric_limits<float>::max()' in r and 'native_closest=0.0f' not in r
assert 'RVA_ERROR8720_UPDATE' not in r and 'hook_error8720_update' not in r
assert 'ERROR8720 watcher thread started' in r and 'polling=1ms non-invasive' in r
assert 'hitbox_requested && ctl.hitbox_mode==0u' in r
assert 'if(c.hitbox_mode==0u)' in b
assert 'HOST_RUNTIME_LOST_LAST_STATUS' in m and 'HOST_CRASH_CORRELATION' in m and 'HOST_LOG_GAP' in m
print('V18_SOURCE_GUARDS=PASS')
PY

echo HITBOX_GATE_WATCH_V18_VALIDATION=PASS
