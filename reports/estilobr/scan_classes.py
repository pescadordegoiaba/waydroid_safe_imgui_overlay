#!/usr/bin/env python3
"""Acha structs Il2CppClass em memoria: procura ponteiros para nomes no blob do metadata."""
import struct, sys

pid = int(sys.argv[1])
md_base = int(sys.argv[2], 16)   # base mapeada do global-metadata.dat
names = {                       # nome -> offset do arquivo (VA = md_base + off)
    'RimItem': 0xa1467b,
    'CustomData': 0xa14613,
    'ItemCollection': 0xa1452a,
    'Roxforge.Inventory|Item': 0xa849a3,
}
targets = {md_base + off: name for name, off in names.items()}
target_set = set(targets)

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2:
            continue
        perms = parts[1]
        if 'r' not in perms or 'w' not in perms:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16)))

print(f'regioes rw-: {len(regions)}', flush=True)
CH = 32 * 1024 * 1024
hits = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end in regions:
        size = end - start
        off = 0
        while off < size:
            n = min(CH, size - off)
            try:
                mem.seek(start + off)
                data = mem.read(n)
            except Exception:
                break
            # varre em passos de 8
            for i in range(0, len(data) - 7, 8):
                v = struct.unpack_from('<Q', data, i)[0]
                if v in target_set:
                    hits.append((start + off + i, v))
            off += n

print(f'ponteiros encontrados: {len(hits)}', flush=True)
md_lo, md_hi = md_base, md_base + 0x12c8000
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for addr, v in hits[:20]:
        cls = addr - 0x10  # hipotese: name em class+0x10
        try:
            mem.seek(cls - 0x40)
            blob = mem.read(0x120)
        except Exception:
            continue
        ptrs = []
        for k in range(0, len(blob), 8):
            p = struct.unpack_from('<Q', blob, k)[0]
            if md_lo <= p < md_hi:
                ptrs.append((k - 0x40, p))
        print(f'hit addr={addr:#x} name={targets[v]!r} cls_candidate={cls:#x}', flush=True)
        for rel, p in ptrs:
            print(f'    +{rel:#x}: mdptr {p:#x}', flush=True)
