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
V24='d7966d2df4a1943c22f82a29338fc3a8445f517456060f9c9e3a75303b2353e8'
UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
assert sha(o)==ORIG,sha(o)
assert sha(p)==V24,sha(p)
assert sha(uo)==UNITY and sha(up)==UNITY
bo=o.read_bytes(); bp=p.read_bytes(); assert len(bo)==len(bp)
# V23 global NumberToString patch MUST be absent.
assert bp[0x208eca7:0x208ecae]==bo[0x208eca7:0x208ecae]==bytes.fromhex('48 8d 3d 9a 89 fd 00')
# retained patches
assert bp[0x16e65da:0x16e65dc]==bytes.fromhex('eb 58')
assert bp[0x1605a2d:0x1605a33]==bytes.fromhex('66 0f 1f 44 00 00')
assert bp[0x1a4237b:0x1a42380]==bytes.fromhex('31 c0 5b c3 90')
assert bp[0x1a42bae:0x1a42bb3]==bytes.fromhex('eb f1 90 90 90')
# V24 targeted coroutine catch -> existing cleanup branch.
old=bytes.fromhex('48 85 db 0f 84 c0 fb ff ff 48 8d 7c 24 18 e8 e4 a0 b6 ff')
new=bytes.fromhex('48 8b 04 24 48 8b 58 20 e9 ae fe ff ff 90 90 90 90 90 90')
assert bo[0x16e797b:0x16e797b+len(old)]==old
assert bp[0x16e797b:0x16e797b+len(new)]==new
# Disassembly: caught exception reloads coroutine parent then jumps to native failure cleanup.
text=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x16eb95e','--stop-address=0x16eb9a0',str(p)],text=True)
assert '16eb97b:' in text and 'mov    rax,QWORD PTR [rsp]' in text
assert 'mov    rbx,QWORD PTR [rax+0x20]' in text
assert 'jmp    16eb836' in text
# Existing failure cleanup must remain intact.
cleanup=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x16eb830','--stop-address=0x16eb850',str(p)],text=True)
assert 'mov    BYTE PTR [rbx+0x20],0x0' in cleanup
assert 'call   16e8a87' in cleanup
# Number formatter invalid specifier path is original again, so it can be caught by O945 instead of emitting malformed data.
fmt=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x2092ca7','--stop-address=0x2092cd0',str(p)],text=True)
assert 'lea    rdi' in fmt and '1372a4e' in fmt
for lib in (p,up): subprocess.check_call(['readelf','-h',str(lib)],stdout=subprocess.DEVNULL)
dif=[i for i,(a,b) in enumerate(zip(bo,bp)) if a!=b]
print('ENGINE_PATCH_V24=PASS')
print('V23_GLOBAL_FORMAT_FALLBACK_REMOVED=PASS')
print('POSTMATCH_COROUTINE_EXCEPTION_TO_CLEANUP=PASS rva=0x16EB97B -> 0x16EB836')
print('NATIVE_POSTMATCH_FAILURE_CLEANUP_INTACT=PASS')
print('FPS90_RUNTIME_RETAINED=PASS')
print('LIBUNITY_UNMODIFIED_VERIFIED=PASS')
print(f'DIFF_BYTES={len(dif)}')
