#!/usr/bin/env python3
"""Dado um offset no metadata, acha ponteiros para essa string e dumpar o contexto (candidato Il2CppClass)."""
import numpy as np, struct, sys

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
off = int(sys.argv[3], 16)
mdfile = sys.argv[4]
count = int(sys.argv[5]) if len(sys.argv) > 5 else 3

md = open(mdfile, 'rb').read()
end = md.find(b'\x00', off)
label = md[off:end].decode('utf-8', 'replace')
target = md_start + off
print(f'alvo: {label!r} em {target:#x}')

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16), parts[5] if len(parts) >= 6 else ''))

CH = 64 * 1024 * 1024
ptrs = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, en, name in regions:
        size = en - start
        o = 0
        while o < size:
            n = min(CH, size - o)
            n8 = n - (n % 8)
            try:
                mem.seek(start + o); data = mem.read(n8)
            except Exception:
                break
            if len(data) < 8:
                break
            arr = np.frombuffer(data, dtype='<u8')
            idx = np.nonzero(arr == target)[0]
            for i in idx:
                ptrs.append((start + o + int(i) * 8, name))
            o += n8

print(f'ponteiros: {len(ptrs)}')
for a, name in ptrs[:count]:
    print(f'\n=== ptr @ {a:#x} ({name}) ===')
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        mem.seek(a - 0x60)
        blob = mem.read(0x120)
    base = a - 0x60
    for k in range(0, len(blob), 16):
        row = blob[k:k+16]
        hx = ' '.join(f'{b:02x}' for b in row)
        asc = ''.join(chr(b) if 32 <= b < 127 else '.' for b in row)
        mark = ' <== name' if base + k <= a < base + k + 16 else ''
        print(f'{base+k:#014x}  {hx:<47}  {asc}{mark}')
