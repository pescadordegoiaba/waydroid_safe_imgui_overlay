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
V25='d99b5be076840cdf9390a8aabc96e5a13bdc2d7d56cafb99028f88f48c14bace'
UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
assert sha(o)==ORIG,sha(o)
assert sha(p)==V25,sha(p)
assert sha(uo)==UNITY and sha(up)==UNITY
bo=o.read_bytes(); bp=p.read_bytes(); assert len(bo)==len(bp)

# V23 global formatter modification must remain absent.
assert bp[0x208eca7:0x208ecae]==bo[0x208eca7:0x208ecae]==bytes.fromhex('48 8d 3d 9a 89 fd 00')
# V21/V22 localized guards retained.
assert bp[0x1605a2d:0x1605a33]==bytes.fromhex('66 0f 1f 44 00 00')
assert bp[0x1a4237b:0x1a42380]==bytes.fromhex('31 c0 5b c3 90')
assert bp[0x1a42bae:0x1a42bb3]==bytes.fromhex('eb f1 90 90 90')

# V19 unconditional bypass is removed: state!=2 still uses the original JNE.
assert bp[0x16e65da:0x16e65dc]==bytes.fromhex('75 58')
# V25 state==2 error consume block.
error_text=subprocess.check_output([
    'objdump','-d','-M','intel','--start-address=0x16ea5c8','--stop-address=0x16ea640',str(p)
],text=True)
assert '16ea5da:' in error_text and 'jne    16ea634' in error_text
assert '# 3068860' in error_text
assert 'mov    QWORD PTR [rax],0x0' in error_text
assert 'call   16625d8' in error_text
assert 'jmp    16ea634' in error_text
# Old throw constructor/raise block must be unreachable/replaced in this region.
segment=bp[0x16e65dc:0x16e6623]
assert bytes.fromhex('e8 46 ba 9d 00') not in segment
assert bytes.fromhex('e8 3d 83 c8 ff') not in segment

# V25 post-match catch: neutral finish, not V24 handler(code=4).
catch=subprocess.check_output([
    'objdump','-d','-M','intel','--start-address=0x16eb95e','--stop-address=0x16eb9a0',str(p)
],text=True)
assert '16eb97b:' in catch and 'mov    rax,QWORD PTR [rsp]' in catch
assert 'mov    rbx,QWORD PTR [rax+0x20]' in catch
assert 'mov    BYTE PTR [rbx+0x20],0x0' in catch
assert 'xor    eax,eax' in catch
assert 'jmp    16eb84f' in catch
# Verify V24 branch to 0x16EB836 and its handler is not used by the catch.
assert 'jmp    16eb836' not in catch

for lib in (p,up): subprocess.check_call(['readelf','-h',str(lib)],stdout=subprocess.DEVNULL)
dif=[i for i,(a,b) in enumerate(zip(bo,bp)) if a!=b]
print('ENGINE_PATCH_V25=PASS')
print('ERROR8720_LATCH_CONSUME=PASS source=null central_setter(null)')
print('POSTMATCH_CATCH_NEUTRAL_FINISH=PASS busy=false MoveNext=false handler4=SKIPPED')
print('V24_FAILURE_HANDLER_REDIRECT_REMOVED=PASS')
print('V23_GLOBAL_FORMAT_FALLBACK_REMOVED=PASS')
print('V21_V22_LOCAL_GUARDS_RETAINED=PASS')
print('LIBUNITY_UNMODIFIED_VERIFIED=PASS')
print(f'DIFF_BYTES={len(dif)}')
