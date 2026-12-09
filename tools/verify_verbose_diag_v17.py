#!/usr/bin/env python3
import hashlib, importlib.util, re, subprocess, sys
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
LIB=ROOT/'lib'/'libil2cpp.so'
UNITY=ROOT/'lib'/'libunity.so'
META=ROOT/'lib'/'global-metadata.dat'
EXPECTED={
 'libil2cpp.so':'f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30',
 'libunity.so':'54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d',
 'global-metadata.dat':'213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d',
}

def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
for p in (LIB,UNITY,META):
    got=sha(p)
    exp=EXPECTED[p.name]
    assert got==exp, f'hash mismatch {p.name}: {got}'
    print(f'hash-ok {p.name} {got}')

spec=importlib.util.spec_from_file_location('re_x86', ROOT/'tools'/'re_x86_il2cpp.py')
mod=importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
meta=mod.Meta30(META); elf=mod.ELF64(LIB)

def resolve(tn,mn,ns=''):
    hits=meta.find_method(ns,tn,mn)
    assert hits, f'not found {tn}::{mn}'
    out=[]
    for t,m,im in hits:
        try:
            rva,slot,_=elf.method_rva(im['name'],m['token'])
            out.append((t,m,im,rva,slot))
        except Exception:
            pass
    assert out, f'unresolved {tn}::{mn}'
    return out

upd=resolve('O2E0509941','Update')
assert any(m['token']==0x06005009 and rva==0x16EA30F for _,m,_,rva,_ in upd), [(hex(m['token']),hex(r)) for _,m,_,r,_ in upd]
print('resolve-ok O2E0509941.Update token=0x06005009 rva=0x16EA30F')
setter=resolve('O9FBB00F6A','O7BCD4F364','OA44E021EA')
assert any(rva==0x16625D8 for *_,rva,_ in setter)
print('resolve-ok central-error-setter rva=0x16625D8')
logger=resolve('O9FBB00F6A','OC4093130C','OA44E021EA')
assert any(rva==0x1662673 for *_,rva,_ in logger)
print('resolve-ok central-error-logger rva=0x1662673')

mb=META.read_bytes()
for s in (b'Error 8720',b'Error 7203',b'Error 7691-'):
    assert s in mb, s
    print('metadata-string-ok',s.decode())

def disasm(a,b):
    return subprocess.check_output(['objdump','-d',f'--start-address={a:#x}',f'--stop-address={b:#x}',str(LIB)],text=True)

u=disasm(0x16EA4F0,0x16EA645).lower()
checks={
 'source-TypeInfo':'3068860',
 'central-error-setter':'16625d8',
 'global-error-TypeInfo':'306a2c0',
 'state-byte':'0x21(%rbx)',
 'state==2':'cmp    $0x2,%al',
 'Error8720-string-usage':'30cfc80',
 'Exception-ctor':'20c6052',
 'raise-exception':'1372960',
}
for name,needle in checks.items():
    assert needle in u, f'{name} missing: {needle}'
    print('update-disasm-ok',name)

# Deliberate throw ordering: global string non-null branch -> state==2 -> construct -> raise.
order=['306a2c0','cmpq   $0x0,(%rax)','cmp    $0x2,%al','30cfc80','20c6052','1372960']
pos=[]
for x in order:
    i=u.find(x); assert i>=0,x; pos.append(i)
assert pos==sorted(pos),pos
print('error8720-control-flow-ok global-string && state==2 -> deliberate Exception')

ray=disasm(0x1A53F3D,0x1A54060).lower()
for needle in ('0x130(%rsi)','0x28(%rbp),%rdi','movups %xmm0,(%rsp)','%r13,%rsi','0x1c(%rsp),%rdx','call   1a285db'):
    assert needle in ray, needle
print('hit-ray-caller-abi-ok Geometry self + 24-byte Ray stack + Vec3*/float* outputs')

thr=disasm(0x19F7BC0,0x19F7D50).lower()
for needle in ('0x130(%r14)','0x28(%r14),%rdi','movups %xmm0,(%rsp)','%rbx,%rsi','%ebp,%edx','call   1a289c0'):
    assert needle in thr, needle
print('threshold-caller-abi-ok Geometry self + 24-byte Ray stack + closest*/bool')

import struct
ray_native=disasm(0x1A285DB,0x1A289C0).lower()
thr_native=disasm(0x1A289C0,0x1A28D00).lower()
# Native sphere constants: ray path uses radius^2=1; threshold chooses radius^2=9 or 1 from bool.
def f32_va(va):
    off=elf.va_to_file(va)
    return struct.unpack_from('<f',elf.b,off)[0]
assert abs(f32_va(0x855D64)-1.0)<1e-6
assert abs(f32_va(0x856170)-9.0)<1e-6
assert '855d64' in ray_native
assert '856170' in thr_native and '855d64' in thr_native and 'test   %bpl,%bpl' in thr_native
print('native-hitbox-radius-semantics-ok ray r=1; threshold r=3/1 selected by bool')

# Search local post-hook caller regions for a direct jump into the central error setter.
# Absence does not prove no causal route; it does prove there is no immediate/direct call in these callers.
for name,text in [('ray-caller',ray),('threshold-caller',thr)]:
    assert '16625d8' not in text and '306a2c0' not in text
    print(f'{name}-no-direct-error8720-sink')

src=(ROOT/'android_runtime'/'v25_runtime.cpp').read_text(errors='replace')
proto=(ROOT/'v25_port'/'runtime_protocol.hpp').read_text(errors='replace')
mod=(ROOT/'modding.cpp').read_text(errors='replace')
ray_body=src[src.index('bool hook_hit_ray('):src.index('bool hook_hit_threshold(')]
thr_body=src[src.index('bool hook_hit_threshold('):src.index('void hook_audio(')]
upd_body=src[src.index('void hook_error8720_update('):src.index('RuntimeControl read_control',src.index('void hook_error8720_update('))]
assert 'const bool native=orig_hit_ray(self,ray,p,d,mi);' in ray_body
assert 'orig_hit_threshold(self,ray,&native_closest,false,mi)' in ray_body
assert 'const float effective_scale=std::clamp(policy.scale,1.0f,3.0f);' in ray_body
assert 'expanded_hit(self,ray,effective_scale,p,d)' in ray_body
assert 'const bool native=orig_hit_threshold(self,ray,closest,unit_radius,mi);' in thr_body and 'return native;' in thr_body
assert 'expanded_hit' not in thr_body and 'policy_lookup' not in thr_body
assert 'RVA_FIRE_PIPELINE' not in src and 'hook_fire_pipeline' not in src
assert 'RVA_TRANSFORM_SET_LOCAL_SCALE' not in src and 'apply_geometry_native_scale' not in src
assert 'FIELD_GEOMETRY_CONFIG = 0x30' in src
assert 'FIELD_GEOMETRY_CONFIG))==p.definition' in src
assert 'RVA_ERROR8720_UPDATE = 0x16EA30F' in src
assert 'hook_error8720_update' in src
assert 'orig_error8720_update(self,mi);' in upd_body
assert 'catch(' not in upd_body and 'catch (' not in upd_body and 'throw;' not in upd_body
assert 'ENTER O2E0509941.Update' in upd_body and 'EXIT O2E0509941.Update' in upd_body
assert '*field<std::uint8_t>(self,0x21)' in upd_body and '*field<void*>(self,0x30)' in upd_body
assert 'SLOT_ERROR8720_SOURCE_CLASS' in upd_body and 'SLOT_ERROR8720_GLOBAL_CLASS' in upd_body
assert 'HB_ERROR8720_UPDATE' in proto
assert 'kRuntimeVersion = 17u' in proto
assert 'kRuntimeLogSlots = 2048' in proto
assert 'kRuntimeLogText = 768' in proto
for token in ('RLC_FUNCTION','RLC_DEPENDENCY','RLC_LIFECYCLE','RLC_RAY_DECISION','RLC_THRESHOLD_DECISION','RLC_REBUILD','RLC_ANOMALY','RLC_BREADCRUMB'):
    assert token in proto and token in mod
for token in ('HOST_RUNTIME_LOST_LAST_STATUS','HOST_CRASH_CORRELATION','HOST_LOG_GAP','HOST_STATUS'):
    assert token in mod
assert 'caller_rva_from_return(__builtin_return_address(0))' in src
assert 'POLICY_ENTRY actor=' in src
assert 'DEPS manager=' in src
assert 'LIFECYCLE change=' in src
assert 'REBUILD enter' in src and 'REBUILD exit' in src
print('runtime-hitbox-v17: v16 gated Ray semantics preserved; verbose pass-through diagnostics added')
print('V17_VERBOSE_SOURCE_GUARDS=PASS')
print('ERROR8720_STATIC_RE=PASS')
