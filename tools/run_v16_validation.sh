#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
python3 tools/verify_x86_64_profile.py
python3 tools/verify_hitbox_gated_ray_v16.py
g++ -std=c++20 -O2 -pthread -DWAYDROID_RUNTIME_HOST_SIM -I. -c android_runtime/v25_runtime.cpp -o /tmp/v16_runtime.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/runtime_bridge.cpp -o /tmp/v16_bridge.o
g++ -std=c++20 -O2 -pthread -I. -c v25_port/feature_controller.cpp -o /tmp/v16_controller.o
g++ -std=c++20 -O2 -I. tests/x86_sysv_hitbox_abi.cpp -o /tmp/v16_abi
/tmp/v16_abi
g++ -std=c++20 -O2 -I. tests/hitbox_math_test.cpp -o /tmp/v16_math
/tmp/v16_math
g++ -std=c++20 -O2 -I. tests/error8720_logic_test.cpp -o /tmp/v16_e8720
/tmp/v16_e8720
g++ -std=c++20 -O2 -fPIC -shared -I. tests/runtime_bridge_fixture.cpp -o /tmp/v16_fixture.so
g++ -std=c++20 -O2 -pthread -I. tests/runtime_bridge_test.cpp v25_port/runtime_bridge.cpp -ldl -o /tmp/v16_bridge_test
/tmp/v16_bridge_test /tmp/v16_fixture.so
bash tests/injection_flow_sim_v16.sh
echo HITBOX_GATED_RAY_V16_VALIDATION=PASS
