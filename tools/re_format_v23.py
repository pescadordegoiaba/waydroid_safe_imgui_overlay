#!/usr/bin/env python3
from pathlib import Path
import importlib.util
root=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('re_x86',root/'tools/re_x86_il2cpp.py')
r=importlib.util.module_from_spec(spec); spec.loader.exec_module(r)
md=r.Meta30(root/'engine_patches/original/global-metadata.dat')
elf=r.ELF64(root/'engine_patches/original/libil2cpp.so')
queries=[
('OFFC1BF2DC','OE05C23AFB','O299DAB171'),
('O760C14C0E','O79C7E3973','OCC38BA9C5'),('O760C14C0E','O79C7E3973','O7DA797B3A'),
('O760C14C0E','O541218701','OCC5FAAD73'),('O760C14C0E','O541218701','O5EBD4D93D'),
('O760C14C0E','O7B37DB245','O81DDC16E0'),('O760C14C0E','O91FCE2D2C','OB645167BB'),
('O760C14C0E','O307678C90','OB645167BB'),('O760C14C0E','O9E134ED70','OB645167BB'),
('O760C14C0E','O9E134ED70','OC72A0A315'),('O760C14C0E','O9E134ED70','O28E7CE0C6'),
('O760C14C0E','O597E252FA','O551FE4CB1'),('O760C14C0E','O597E252FA','OB1FAC8EEE'),
('O760C14C0E','OF9A7B35A9','O6C83211B7'),('O760C14C0E','OF9A7B35A9','O6B04CFE39'),
('O760C14C0E','O760C14C0E','O6B04CFE39'),('System','Number','FormatUInt32'),('System','Number','NumberToString'),
('UnityEngine','Application','set_targetFrameRate'),('UnityEngine','QualitySettings','set_vSyncCount')]
for ns,tn,mn in queries:
    print(f'{ns}.{tn}.{mn}')
    found=False
    for t,me,im in md.find_method(ns,tn,mn):
        try:rva,_,_=elf.method_rva(im['name'],me['token']); rv=f'0x{rva:X}'; found=True
        except Exception as e:rv=f'<generic/no direct ptr: {e}>'
        print(f'  image={im["name"]} token=0x{me["token"]:08X} generic={me["genericContainer"]} returnType={me["returnType"]} rva={rv}')
    if not found and not md.find_method(ns,tn,mn): print('  NOT FOUND')
print(f'NumberToString invalid block file offset=0x{elf.va_to_file(0x2092CA7):X}')
