#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

echo '[1/14] baseline fingerprints / offsets'
python3 tools/verify_x86_64_profile.py

echo '[2/14] Match Hub metadata + disassembly RE'
python3 tools/verify_match_hub_v26.py

echo '[3/14] engine patch V25 retained'
python3 tools/verify_engine_patch_v25.py

echo '[4/14] Match Hub protocol + policy simulation'
g++ -std=c++20 -O2 -I. tests/match_hub_protocol_test.cpp -o /tmp/v26_match_protocol
/tmp/v26_match_protocol
g++ -std=c++20 -O2 -I. tests/match_hub_command_sim.cpp -o /tmp/v26_match_command
/tmp/v26_match_command

echo '[5/14] runtime host-sim compile'
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v26_match_runtime.o

echo '[6/14] bridge/controller/menu compile'
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v26_match_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v26_match_controller.o
g++ -std=c++20 -I. -Ithird_party/imgui -fsyntax-only v25_port/menu.cpp
echo MENU_SYNTAX_V26=PASS

echo '[7/14] ABI + math/error logic'
g++ -std=c++20 -O2 -I. tests/x86_sysv_hitbox_abi.cpp -o /tmp/v26_abi
/tmp/v26_abi
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v26_math
/tmp/v26_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v26_e8720
/tmp/v26_e8720

echo '[8/14] runtime ring + bridge'
g++ -std=c++20 -O0 -I. -pthread tests/runtime_verbose_ring_test.cpp -o /tmp/v26_ring
/tmp/v26_ring
g++ -std=c++20 -O2 -fPIC -shared -I. tests/runtime_bridge_fixture.cpp -o /tmp/libwaydroid_v25_runtime.so
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v26_bridge_test
/tmp/v26_bridge_test /tmp/libwaydroid_v25_runtime.so

echo '[9/14] anonymous bridge'
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_anonymous_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v26_bridge_anon
/tmp/v26_bridge_anon /tmp/libwaydroid_v25_runtime.so

echo '[10/14] error.log path'
bash tests/error_log_path_sim.sh

echo '[11/14] injection flow simulation'
bash tests/injection_flow_sim_v26.sh

echo '[12/14] post-match/FPS V25 base regression tests'
python3 tests/postmatch_visual_recovery_sim_v25.py
python3 tests/fps90_scene_gate_v25.py

echo '[13/14] shell syntax + runtime source hash coverage'
bash -n tools/inject_v26_runtime.sh
bash -n tools/build_android_payloads.sh
bash -n tests/injection_flow_sim_v26.sh
grep -q 'match_hub_policy.hpp' tools/inject_v26_runtime.sh
grep -q 'match_hub_policy.hpp' tools/build_android_payloads.sh
echo V26_SCRIPT_GUARDS=PASS

echo '[14/14] source guards'
python3 - <<'PY'
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
p=Path('v25_port/runtime_protocol.hpp').read_text()
m=Path('v25_port/menu.cpp').read_text()
i=Path('tools/inject_v26_runtime.sh').read_text()
main=Path('main.cpp').read_text()
policy=Path('v25_port/match_hub_policy.hpp').read_text()
assert 'kRuntimeVersion = 19u' in p
assert 'HB_MATCH_MANAGER = 1u << 9' in p
assert 'RVA_MATCH_MANAGER_GET_INSTANCE = 0x16EE3CD' in r
assert 'RVA_MATCH_MANAGER_CTOR         = 0x16FD3E4' in r
assert 'RVA_MATCH_START_MATCHMAKING    = 0x16FBF92' in r
assert 'fn<MatchStartMatchmakingFn>(RVA_MATCH_START_MATCHMAKING)(manager,false,nullptr);' in r
assert r.count('fn<MatchStartMatchmakingFn>(RVA_MATCH_START_MATCHMAKING)') == 1
assert 'RuntimeMatchCommandState::BindingPending' in r
assert 'Community UI pronta; browse/join/host oficiais ainda estao em binding RE' in r
assert 'Party UI pronta; service method oficial' in r
assert 'v26-match-hub-fps90' in r
assert 'Partidas' in m and 'Match Hub V26' in m
assert 'Party' in m and 'Comunidade' in m and 'Diagnostico' in m
assert 'Nenhuma sala fabricada' in m
assert '0x3FF' in m
assert 'hooks=0x3FF' in i and 'runtime v26 match-hub/fps90 ativo' in i
assert 'inject_v26_runtime.sh' in main
assert 'DispatchStartCurrent' in policy and 'BindingPending' in policy
print('V26_SOURCE_GUARDS=PASS')
PY

echo MATCH_HUB_V26_VALIDATION=PASS
