#!/usr/bin/env python3
from pathlib import Path
import hashlib, subprocess, importlib.util
root=Path(__file__).resolve().parents[1]
o=root/'engine_patches/original/libil2cpp.so'
p=root/'engine_patches/patched/libil2cpp.so'
uo=root/'engine_patches/original/libunity.so'
up=root/'engine_patches/patched/libunity.so'
meta=root/'engine_patches/original/global-metadata.dat'

def sha(x): return hashlib.sha256(x.read_bytes()).hexdigest()
ORIG='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
V22='04903a73dfd6f8838a0134c85188d02e7cd5a822c73a92a336e8f042395d5b08'
UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
assert sha(o)==ORIG,sha(o)
assert sha(p)==V22,sha(p)
assert sha(uo)==UNITY and sha(up)==UNITY
bo=o.read_bytes(); bp=p.read_bytes()
dif=[i for i,(a,b) in enumerate(zip(bo,bp)) if a!=b]
expected=[
  0x1605a2d,0x1605a2e,0x1605a2f,0x1605a30,
  0x16e65da,
  0x1a4237b,0x1a4237c,0x1a4237d,0x1a4237e,0x1a4237f,
  0x1a42bae,0x1a42baf,0x1a42bb0,0x1a42bb1,0x1a42bb2,
]
assert dif==expected,(list(map(hex,dif)),list(map(hex,expected)))
# exact patch bytes
assert bo[0x1a4237b:0x1a42380]==bytes.fromhex('e8 df c6 92 ff')
assert bp[0x1a4237b:0x1a42380]==bytes.fromhex('31 c0 5b c3 90')
assert bo[0x1a42bae:0x1a42bb3]==bytes.fromhex('e8 ac be 92 ff')
assert bp[0x1a42bae:0x1a42bb3]==bytes.fromhex('eb f1 90 90 90')
# retained patches
assert bp[0x1605a2d:0x1605a33]==bytes.fromhex('66 0f 1f 44 00 00')
assert bp[0x16e65da:0x16e65dc]==bytes.fromhex('eb 58')
# resolve exact methods from metadata+CodeGenModule
spec=importlib.util.spec_from_file_location('re_x86',root/'tools/re_x86_il2cpp.py')
m=importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
md=m.Meta30(meta); elf=m.ELF64(o)
want={
 'O983EA8FC7':(0x06001648,0x1A462EB),
 'O8D9D24927':(0x06001663,0x1A46B15),
}
found={}
for t in md.find_types('OD6199F0BC','OAA6B0AB8F'):
    im=md.image_for_type(t['index'])
    for meth in md.methods_of(t):
        if meth['name'] in want:
            rva,_,_=elf.method_rva(im['name'],meth['token'])
            found[meth['name']]=(meth['token'],rva)
assert found==want,(found,want)
# post-patch disassembly semantics
text1=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x1a4630b','--stop-address=0x1a46380',str(p)],text=True)
assert '1a4637b:' in text1 and 'xor    eax,eax' in text1 and '1a4637d:' in text1 and 'pop    rbx' in text1 and '1a4637e:' in text1 and 'ret' in text1,text1
assert '1372a5f' not in '\n'.join(line for line in text1.splitlines() if line.strip().startswith('1a4637b:')),text1
text2=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x1a46b40','--stop-address=0x1a46bb3',str(p)],text=True)
assert '1a46b4f:' in text2 and 'je     1a46bae' in text2,text2
assert '1a46bae:' in text2 and 'jmp    1a46ba1' in text2,text2
# ELF structurally valid
for lib in (p,up):
    subprocess.check_call(['readelf','-h',str(lib)],stdout=subprocess.DEVNULL)
print('ENGINE_PATCH_V22=PASS')
print('METHOD_RESOLUTION_V22=PASS O983EA8FC7=0x1A462EB token=0x06001648 O8D9D24927=0x1A46B15 token=0x06001663')
print('POSTMATCH_NULLREF_O983_DEFAULT_RETURN=PASS')
print('POSTMATCH_NULLREF_O8D9_NULL_RETURN=PASS')
print('ERROR8720_NONFATAL_PATCH_RETAINED=PASS')
print('HEADER_NULL_PRETHROW_SUPPRESSION_RETAINED=PASS')
print('LIBUNITY_UNMODIFIED_VERIFIED=PASS')
print(f'DIFF_BYTES={len(dif)}')
