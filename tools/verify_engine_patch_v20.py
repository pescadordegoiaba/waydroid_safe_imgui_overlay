#!/usr/bin/env python3
from pathlib import Path
import hashlib, subprocess
root=Path(__file__).resolve().parents[1]
o=root/'engine_patches/original/libil2cpp.so'; p=root/'engine_patches/patched/libil2cpp.so'
uo=root/'engine_patches/original/libunity.so'; up=root/'engine_patches/patched/libunity.so'
def sha(x): return hashlib.sha256(x.read_bytes()).hexdigest()
assert sha(o)=='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
assert sha(p)=='b020ab727a7971662f1896761160251aabb6cf0e2b5450291ccbf6029ea294ab'
bo=o.read_bytes(); bp=p.read_bytes()
dif=[i for i,(a,b) in enumerate(zip(bo,bp)) if a!=b]
expected=[0x16e65da,0x1b8789e,0x1b8789f,0x1b878a0,0x1b878a1,0x1b878a2]
assert dif==expected,(dif[:32],expected)
assert bo[0x16e65da:0x16e65dc]==bytes.fromhex('75 58')
assert bp[0x16e65da:0x16e65dc]==bytes.fromhex('eb 58')
assert bo[0x1b8789e:0x1b878a3]==bytes.fromhex('48 8b 7c 24 68')
assert bp[0x1b8789e:0x1b878a3]==bytes.fromhex('e9 7b 00 00 00')
assert uo.read_bytes()==up.read_bytes()
text1=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x16ea5d3','--stop-address=0x16ea5e0',str(p)],text=True)
assert '16ea5da' in text1 and 'jmp' in text1 and '16ea634' in text1,text1
text2=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x1b8b891','--stop-address=0x1b8b93f',str(p)],text=True)
assert '1b8b89e' in text2 and 'jmp' in text2 and '1b8b91e' in text2,text2
assert '1b8b922' in text2 and '0xffffffff' in text2,text2
for lib in (p,up): subprocess.check_call(['readelf','-h',str(lib)],stdout=subprocess.DEVNULL)
print('ENGINE_PATCH_V20=PASS')
print('ERROR8720_NONFATAL_PATCH=PASS')
print('POSTMATCH_FAILURE_CLEANUP_PATCH=PASS')
print('LIBUNITY_UNMODIFIED_VERIFIED=PASS')
print('DIFF_BYTES=6')
