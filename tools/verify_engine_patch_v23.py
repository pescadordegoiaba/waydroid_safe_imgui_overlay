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
V23='71eb3c7e2981ec874a6d3d12f50333b7071b25b4fa0ce6218afcce3eaf0fd701'
UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
assert sha(o)==ORIG,sha(o)
assert sha(p)==V23,sha(p)
assert sha(uo)==UNITY and sha(up)==UNITY
bo=o.read_bytes(); bp=p.read_bytes()
assert len(bo)==len(bp)
dif=[i for i,(a,b) in enumerate(zip(bo,bp)) if a!=b]
expected=[
  0x1605a2d,0x1605a2e,0x1605a2f,0x1605a30,
  0x16e65da,
  0x1a4237b,0x1a4237c,0x1a4237d,0x1a4237e,0x1a4237f,
  0x1a42bae,0x1a42baf,0x1a42bb0,0x1a42bb1,0x1a42bb2,
  0x208eca7,0x208eca8,0x208eca9,0x208ecaa,0x208ecab,0x208ecac,0x208ecad,
]
assert dif==expected,(list(map(hex,dif)),list(map(hex,expected)))
# exact new patch bytes and retained fixes
assert bo[0x208eca7:0x208ecae]==bytes.fromhex('48 8d 3d 9a 89 fd 00')
assert bp[0x208eca7:0x208ecae]==bytes.fromhex('e9 4f fc ff ff 90 90')
assert bp[0x1605a2d:0x1605a33]==bytes.fromhex('66 0f 1f 44 00 00')
assert bp[0x16e65da:0x16e65dc]==bytes.fromhex('eb 58')
assert bp[0x1a4237b:0x1a42380]==bytes.fromhex('31 c0 5b c3 90')
assert bp[0x1a42bae:0x1a42bb3]==bytes.fromhex('eb f1 90 90 90')

spec=importlib.util.spec_from_file_location('re_x86',root/'tools/re_x86_il2cpp.py')
m=importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
md=m.Meta30(meta); elf=m.ELF64(o)

def resolve(ns,tn,mn):
    xs=md.find_method(ns,tn,mn)
    out=[]
    for t,me,im in xs:
        try:rva,_,_=elf.method_rva(im['name'],me['token'])
        except Exception:continue
        out.append((me['token'],rva,me['genericContainer']))
    return out
assert (0x060008FD,0x208B5C6,65535) in resolve('System','Number','FormatUInt32')
assert (0x06000916,0x209273D,65535) in resolve('System','Number','NumberToString')
assert (0x060000F6,0x18817EB,65535) in resolve('O760C14C0E','O79C7E3973','OCC38BA9C5')
assert (0x060001C2,0x189A983,65535) in resolve('O760C14C0E','OF9A7B35A9','O6B04CFE39')
assert (0x060002B9,0x18AE99D,65535) in resolve('O760C14C0E','O760C14C0E','O6B04CFE39')
assert (0x060001F8,0x2A5FAF4,65535) in resolve('UnityEngine','Application','set_targetFrameRate')
assert (0x0600058F,0x2A7849E,65535) in resolve('UnityEngine','QualitySettings','set_vSyncCount')
# exact file mapping for formatter patch
assert elf.va_to_file(0x2092CA7)==0x208ECA7
# patched disassembly must redirect invalid-format block to General/G handler.
text=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x2092c90','--stop-address=0x2092cc0',str(p)],text=True)
assert '2092ca7:' in text and 'jmp    20928fb' in text,text
# FPS wrappers use explicit int in EDI and tail-jump to the Unity icall.
fps=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x2a5faf4','--stop-address=0x2a5fb1b',str(o)],text=True)
vs=subprocess.check_output(['objdump','-d','-M','intel','--start-address=0x2a7849e','--stop-address=0x2a784c5',str(o)],text=True)
assert 'mov    ebx,edi' in fps and 'mov    edi,ebx' in fps
assert 'mov    ebx,edi' in vs and 'mov    edi,ebx' in vs
for lib in (p,up): subprocess.check_call(['readelf','-h',str(lib)],stdout=subprocess.DEVNULL)
print('ENGINE_PATCH_V23=PASS')
print('FORMATUINT32_RESOLVE=PASS token=0x060008FD rva=0x208B5C6')
print('NUMBERT0STRING_RESOLVE=PASS token=0x06000916 rva=0x209273D')
print('INVALID_FORMAT_TO_GENERAL_G=PASS rva=0x2092CA7 -> 0x20928FB file=0x208ECA7')
print('FPS90_RVA_RE=PASS Application.set_targetFrameRate=0x2A5FAF4 QualitySettings.set_vSyncCount=0x2A7849E')
print('ERROR8720_PATCH_RETAINED=PASS')
print('HEADER_PATCH_RETAINED=PASS')
print('POSTMATCH_NULLREF_PATCHES_RETAINED=PASS')
print('LIBUNITY_UNMODIFIED_VERIFIED=PASS')
print(f'DIFF_BYTES={len(dif)}')
