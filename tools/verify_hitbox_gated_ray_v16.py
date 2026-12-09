#!/usr/bin/env python3
from pathlib import Path
root=Path(__file__).resolve().parents[1]
s=(root/'android_runtime/v25_runtime.cpp').read_text()
bridge=(root/'v25_port/runtime_bridge.cpp').read_text()
menu=(root/'v25_port/menu.cpp').read_text()
assert 'RVA_FIRE_PIPELINE' not in s
assert 'hook_fire_pipeline' not in s
assert 'orig_hit_threshold(self,ray,&native_closest,false,mi)' in s
assert 'const float effective_scale=std::clamp(policy.scale,1.0f,3.0f);' in s
assert 'FIELD_GEOMETRY_CONFIG = 0x30' in s
assert 'p.definition' in s and 'FIELD_GEOMETRY_CONFIG))==p.definition' in s
assert 'p.transform' not in s
assert 'std::min(3.0f,HitboxMath::sanitize_scale' in bridge
assert 'Ray-only gated (recomendado)' in menu
assert 'esperado v16: 0xFF' in menu
print('V16_SOURCE_GUARDS=PASS')
