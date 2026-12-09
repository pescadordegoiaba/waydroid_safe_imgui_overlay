#!/usr/bin/env python3
import re, subprocess, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
LIB=ROOT/'lib'/'target'/'libil2cpp.so'
if not LIB.exists():
    LIB=Path('/mnt/data/libil2cpp.so')

def disasm(a,b):
    return subprocess.check_output(['objdump','-d',f'--start-address={a}',f'--stop-address={b}',str(LIB)],text=True)
fire=disasm(0x1A4FA75,0x1A4FE30).lower()
# Method identity/prologue: this, arg1, arg2 in rdi/rsi/rdx, Ray starts at caller stack+8.
checks={
 'saves_rdi':'mov    %rdi,%r15' in fire,
 'saves_rsi':'mov    %rsi,%r14' in fire,
 'saves_rdx':'mov    %rdx,%rbx' in fire,
 'ray_stack_head':'0x170(%rsp)' in fire,
 'ray_stack_tail':'0x180(%rsp)' in fire,
 'hit_record_path':'call   1a50126' in fire,
 'aux_filter_path':'call   1a501ec' in fire,
 'downstream_dispatch':'call   1a502dc' in fire,
}
for k,v in checks.items():
    print(f'{k}={"PASS" if v else "FAIL"}')
if not all(checks.values()): sys.exit(1)

runtime=(ROOT/'android_runtime'/'v25_runtime.cpp').read_text()
protocol=(ROOT/'v25_port'/'runtime_protocol.hpp').read_text()
assert 'RVA_FIRE_PIPELINE    = 0x1A4FA75' in runtime
assert 'FirePipelineFn=void(*)(void*,void*,void*,Ray,const void*)' in runtime
assert 'install_hook(RVA_FIRE_PIPELINE' in runtime
assert 'RVA_TRANSFORM_SET_LOCAL_SCALE' not in runtime
assert 'TransformSetLocalScaleFn' not in runtime
assert 'apply_geometry_native_scale' not in runtime
assert 'minimal_unit_sphere_steer' in runtime
assert 'orig_hit_ray(geo,corrected' in runtime
assert 'kRuntimeVersion = 15u' in protocol
assert 'HB_FIRE_PIPELINE = 1u << 8' in protocol
print('SHOT_RAY_PIPELINE_V15_RE=PASS')
