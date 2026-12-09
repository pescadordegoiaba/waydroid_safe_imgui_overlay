#!/usr/bin/env python3
"""Enumera candidatos a Il2CppClass: pares adjacentes (name, namespaze) no blob do metadata.
Layout assumido (Unity 6 arm64): class+0x10 = name, class+0x18 = namespaze."""
import numpy as np, struct, sys

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)
mdfile = sys.argv[4]
outfile = sys.argv[5] if len(sys.argv) > 5 else None

md = open(mdfile, 'rb').read()

def cstr(va):
    off = va - md_start
    if off < 0 or off >= len(md):
        return None
    end = md.find(b'\x00', off)
    if end < 0 or end - off > 200:
        return None
    try:
        s = md[off:end].decode('utf-8')
    except Exception:
        return None
    if not s or any(ord(c) < 32 for c in s):
        return None
    return s

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16), parts[5] if len(parts) >= 6 else ''))

CH = 64 * 1024 * 1024
classes = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        off = 0
        while off < size:
            n = min(CH, size - off)
            n8 = n - (n % 8)
            try:
                mem.seek(start + off); data = mem.read(n8)
            except Exception:
                break
            if len(data) < 32:
                break
            arr = np.frombuffer(data, dtype='<u8')
            inmd = (arr >= md_start) & (arr < md_end)
            pair = inmd[:-1] & inmd[1:]
            idx = np.nonzero(pair)[0]
            for i in idx:
                name_ptr = int(arr[i]); ns_ptr = int(arr[i + 1])
                cls = start + off + int(i) * 8 - 0x10
                nm = cstr(name_ptr); ns = cstr(ns_ptr)
                if not nm or ns is None:
                    continue
                if not (1 <= len(nm) <= 80):
                    continue
                classes.append((cls, ns, nm))
            off += n8

print(f'candidatos a classe: {len(classes)}', flush=True)
# dedupe por (ns,name)
seen = {}
for cls, ns, nm in classes:
    seen.setdefault((ns, nm), cls)
print(f'unicos (ns,name): {len(seen)}', flush=True)

inv = [(ns, nm, cls) for (ns, nm), cls in seen.items() if 'Inventory' in ns or 'Customization' in ns or 'Vehicles' in ns or 'Categories' in ns]
print(f'classes de inventario/customizacao: {len(inv)}', flush=True)
for ns, nm, cls in sorted(inv)[:60]:
    print(f'  {ns}|{nm}  cls={cls:#x}', flush=True)

if outfile:
    with open(outfile, 'w') as f:
        for (ns, nm), cls in sorted(seen.items()):
            f.write(f'{cls:#x}\t{ns}\t{nm}\n')
    print(f'gravado {outfile}', flush=True)
