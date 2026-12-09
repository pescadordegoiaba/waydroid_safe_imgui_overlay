#!/usr/bin/env python3
from pathlib import Path
import sys, subprocess
sys.path.insert(0,str(Path(__file__).resolve().parent))
from re_x86_il2cpp import Meta30, ELF64
root=Path(__file__).resolve().parents[1]
meta=Meta30(root/'lib/global-metadata.dat'); elf=ELF64(root/'engine_patches/patched/libil2cpp.so')
checks=[
 ('','O5E58190F6','OCF3526ADE',0x1609924,0x06003CD6),
 ('','O5E58190F6','OB10983347',0x16099E3,0x06003CD9),
 ('','O5E58190F6','O793D3EBA1',0x1609D94,0x06003CDC),
 ('OC2FE067E9','O64E2E6664','O23A8A9672',0x15C9457,0x060039AC),
 ('O59C03B747','OC1E08A665','OB5AC11CBB',0x1B8AB65,0x0600001D),
 ('','O8A58FD3A4','OC666A4BD0',0x1B8B56E,0x0600002E),
 ('O760C14C0E','O760C14C0E','O6B04CFE39',0x18AE99D,0x060002B9),
 ('O760C14C0E','OF9A7B35A9','O6B04CFE39',0x189A983,0x060001C2),
]
for ns,typ,meth,rva,token in checks:
    hits=meta.find_method(ns,typ,meth)
    assert hits, (ns,typ,meth)
    ok=False
    for t,m,im in hits:
        rr,_,_=elf.method_rva(im['name'],m['token'])
        if rr==rva and m['token']==token: ok=True
    assert ok,(ns,typ,meth)
    print(f'RESOLVE {ns+"." if ns else ""}{typ}.{meth} token={token:#010x} rva={rva:#x}')
# String is present in metadata.
assert b'Failed to build header' in meta.b
print('METADATA_STRING Failed to build header=PASS')
# OB109: helper call then null test then failure block reaches central setter and managed exception raise.
text=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x16099e3','--stop-address=0x1609ccd',str(root/'engine_patches/patched/libil2cpp.so')],text=True)
for needle in ['call   1609d94','test   rax,rax','16625d8','20c6052','1372960']:
    assert needle in text, needle
print('HEADER_NULL_FAILURE_FLOW=PASS')
# Request wrapper catch: system exception catch returns false and carries Exception& in original code.
text2=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x1b8ab65','--stop-address=0x1b8acb8',str(root/'engine_patches/patched/libil2cpp.so')],text=True)
for needle in ['2decc50','2decc60']:
    assert needle in text2
print('REQUEST_EXCEPTION_CATCH=PASS')
# Coroutine patched failure edge and existing cleanup.
text3=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x1b8b891','--stop-address=0x1b8b942',str(root/'engine_patches/patched/libil2cpp.so')],text=True)
assert '1b8b89e' in text3 and 'jmp' in text3 and '1b8b91e' in text3
assert '1b8b922' in text3 and '0xffffffff' in text3
assert '1b8b936' in text3 and '0x0' in text3
print('POSTMATCH_COROUTINE_CLEANUP=PASS')
print('POSTMATCH_HEADER_V20_RE=PASS')
