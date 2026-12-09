#!/usr/bin/env python3
import hashlib, importlib.util, struct, subprocess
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
for p in (LIB,UNITY,META):
    got=hashlib.sha256(p.read_bytes()).hexdigest(); assert got==EXPECTED[p.name],(p,got)
    print(f'hash-ok {p.name} {got}')

spec=importlib.util.spec_from_file_location('re_x86',ROOT/'tools'/'re_x86_il2cpp.py')
mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
meta=mod.Meta30(META);elf=mod.ELF64(LIB)

def resolve(tn,mn,ns=''):
    out=[]
    for t,m,im in meta.find_method(ns,tn,mn):
        try:
            rva,slot,_=elf.method_rva(im['name'],m['token']);out.append((m['token'],rva))
        except Exception:pass
    assert out,(tn,mn);return out

assert (0x06005009,0x16EA30F) in resolve('O2E0509941','Update')
assert any(rva==0x16625D8 for _,rva in resolve('O9FBB00F6A','O7BCD4F364','OA44E021EA'))
print('resolve-ok Error8720 Update=0x16EA30F setter=0x16625D8')

def dis(a,b):
    return subprocess.check_output(['objdump','-d',f'--start-address={a:#x}',f'--stop-address={b:#x}',str(LIB)],text=True).lower()

# Error 8720 deliberate throw is still the target behavior, but v18 does not hook it.
u=dis(0x16EA4F0,0x16EA645)
for n in ('16625d8','16ea8df','16e6804','306a2c0','cmp    $0x2,%al','30cfc80','20c6052','1372960'):
    assert n in u,n
print('error8720-update-flow-ok producer calls -> global -> state2 -> Exception')

# Threshold closest is IN/OUT. It compares distance^2 against the incoming *closest
# before the radius test, so an input of 0 rejects every positive distance.
t=dis(0x1A289C0,0x1A28D00)
assert 'ucomiss (%rbx),%xmm1' in t
assert 'ja     1a28ce7' in t
assert 'test   %bpl,%bpl' in t

def f32(va):
    return struct.unpack_from('<f',elf.b,elf.va_to_file(va))[0]
assert abs(f32(0x856170)-9.0)<1e-6
assert abs(f32(0x855d64)-1.0)<1e-6
print('threshold-inout-ok closest is upper bound; bool=false radius=3, bool=true radius=1')

src=(ROOT/'android_runtime'/'v25_runtime.cpp').read_text(errors='replace')
proto=(ROOT/'v25_port'/'runtime_protocol.hpp').read_text(errors='replace')
bridge=(ROOT/'v25_port'/'runtime_bridge.cpp').read_text(errors='replace')
modding=(ROOT/'modding.cpp').read_text(errors='replace')

assert 'kRuntimeVersion = 18u' in proto
assert 'HB_ERROR8720_WATCH' in proto and 'RLC_ERROR8720_WATCH' in proto
assert 'RVA_ERROR8720_UPDATE' not in src
assert 'hook_error8720_update' not in src
assert 'orig_error8720_update' not in src
assert 'ERROR8720 watcher thread started' in src
assert 'polling=1ms non-invasive' in src
assert 'g_error_source_field' in src and 'g_error_global_field' in src
assert 'std::numeric_limits<float>::max()' in src
assert 'orig_hit_threshold(self,ray,&native_closest,false,nullptr)' in src
assert 'hitbox_requested && ctl.hitbox_mode==0u' in src
assert 'POLICY clear: hitbox effective disabled' in src
assert 'if(c.hitbox_mode==0u)' in bridge
assert 'set(s.hitbox,RF_HITBOX_HEAD)' in bridge
assert 'v18-gatefix-watch' in src
assert 'HOST_CRASH_CORRELATION' in modding and 'watch8720={' in modding
print('v18-source-guards-ok non-invasive watcher + true-native + fixed threshold gate')
print('V18_GATE_WATCH_RE=PASS')
