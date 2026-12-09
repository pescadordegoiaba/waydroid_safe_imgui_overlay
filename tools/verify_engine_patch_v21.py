#!/usr/bin/env python3
from pathlib import Path
import hashlib, subprocess
root=Path(__file__).resolve().parents[1]
o=root/'engine_patches/original/libil2cpp.so'
p=root/'engine_patches/patched/libil2cpp.so'
uo=root/'engine_patches/original/libunity.so'
up=root/'engine_patches/patched/libunity.so'
def sha(x): return hashlib.sha256(x.read_bytes()).hexdigest()
ORIG='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
V21='3a3faea66fce72840d4e5a02036a926108b9c169259802c6b584c72d0c7415ea'
UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
assert sha(o)==ORIG
assert sha(p)==V21
assert sha(uo)==UNITY and sha(up)==UNITY
bo=o.read_bytes(); bp=p.read_bytes()
dif=[i for i,(a,b) in enumerate(zip(bo,bp)) if a!=b]
expected=[0x1605a2d,0x1605a2e,0x1605a2f,0x1605a30,0x16e65da]
assert dif==expected,(dif[:64],expected)
assert bo[0x1605a2d:0x1605a33]==bytes.fromhex('0f 84 a7 01 00 00')
assert bp[0x1605a2d:0x1605a33]==bytes.fromhex('66 0f 1f 44 00 00')
assert bo[0x16e65da:0x16e65dc]==bytes.fromhex('75 58')
assert bp[0x16e65da:0x16e65dc]==bytes.fromhex('eb 58')
# V20 broad coroutine patch intentionally NOT retained.
assert bp[0x1b8789e:0x1b878a3]==bytes.fromhex('48 8b 7c 24 68')
text_h=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x1609a22','--stop-address=0x1609a3a',str(p)],text=True)
assert '1609a2d' in text_h and 'nop' in text_h.lower(),text_h
assert '1609bda' not in '\n'.join(line for line in text_h.splitlines() if '1609a2d' in line),text_h
text_8720=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x16ea5d3','--stop-address=0x16ea5e0',str(p)],text=True)
assert '16ea5da' in text_8720 and 'jmp' in text_8720 and '16ea634' in text_8720,text_8720
for lib in (p,up):
    subprocess.check_call(['readelf','-h',str(lib)],stdout=subprocess.DEVNULL)
print('ENGINE_PATCH_V21=PASS')
print('ERROR8720_NONFATAL_PATCH=PASS')
print('HEADER_NULL_PRETHROW_SUPPRESSION=PASS')
print('V20_LATE_CLEANUP_PATCH_REMOVED=PASS')
print('LIBUNITY_UNMODIFIED_VERIFIED=PASS')
print('DIFF_BYTES=5 (7-byte patch footprint: 6-byte instruction + 1-byte opcode)')
