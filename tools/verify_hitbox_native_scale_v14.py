#!/usr/bin/env python3
from pathlib import Path
import subprocess, re, sys
R=Path(__file__).resolve().parents[1]
lib=R/'lib/libil2cpp.so'
src=(R/'android_runtime/v25_runtime.cpp').read_text()
assert lib.exists(), lib

def dis(a,b):
    out=subprocess.check_output(['objdump','-d',f'--start-address=0x{a:X}',f'--stop-address=0x{b:X}',str(lib)],text=True,errors='replace')
    return out

onenable=dis(0x1A28DA8,0x1A28E36)
for needle in ['call   2aa5503','call   2ab4b1f','call   2ab596b','call   2ab5ca9','mov    %rax,0x38(%rbx)']:
    assert needle in onenable, needle
assert 'movsd  0x38(%rax),%xmm0' in onenable
assert 'movss  0x40(%rax),%xmm1' in onenable

setter=dis(0x2AB5CA9,0x2AB5D24)
assert 'movlps %xmm0,0x8(%rsp)' in setter
assert 'movss  %xmm1,0x10(%rsp)' in setter
assert 'call   *%rax' in setter

ray=src[src.index('bool hook_hit_ray('):src.index('bool hook_hit_threshold(')]
thr=src[src.index('bool hook_hit_threshold('):src.index('\n\nvoid hook_audio',src.index('bool hook_hit_threshold('))]
for body,name in [(ray,'ray'),(thr,'threshold')]:
    assert 'expanded_hit' not in body, name
    assert 'policy_lookup' not in body, name
    assert 'return native;' in body, name
assert 'RVA_TRANSFORM_SET_LOCAL_SCALE = 0x2AB5CA9' in src
assert 'FIELD_GEOMETRY_CONFIG = 0x30' in src
assert 'FIELD_GEOMETRY_CONFIG_SCALE = 0x38' in src
assert 'apply_geometry_native_scale' in src
assert 'fn<TransformSetLocalScaleFn>(RVA_TRANSFORM_SET_LOCAL_SCALE)(tr,target,nullptr);' in src
print('HITBOX_NATIVE_SCALE_V14_RE=PASS')
