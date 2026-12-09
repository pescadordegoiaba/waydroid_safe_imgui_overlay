#!/usr/bin/env python3
"""Varredura vetorizada: acha valores de 8 bytes que apontam para o blob do metadata."""
import numpy as np, struct, sys

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        name = parts[5] if len(parts) >= 6 else ''
        regions.append((int(a, 16), int(b, 16), name))

print(f'regioes: {len(regions)}  range metadata: {md_start:#x}-{md_end:#x}', flush=True)
CH = 64 * 1024 * 1024
total = 0
samples = []
per_region = {}

with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        off = 0
        while off < size:
            n = min(CH, size - off)
            n8 = n - (n % 8)
            try:
                mem.seek(start + off)
                data = mem.read(n8)
            except Exception:
                break
            if len(data) < 8:
                break
            arr = np.frombuffer(data, dtype='<u8')
            mask = (arr >= md_start) & (arr < md_end)
            idx = np.nonzero(mask)[0]
            if idx.size:
                total += int(idx.size)
                per_region[name or f'{start:#x}'] = per_region.get(name or f'{start:#x}', 0) + int(idx.size)
                if len(samples) < 12:
                    for i in idx[:3]:
                        samples.append((start + off + int(i) * 8, int(arr[i]), name))
            off += n8

print(f'total de ponteiros para o metadata: {total}', flush=True)
for k, v in sorted(per_region.items(), key=lambda x: -x[1])[:10]:
    print(f'  {v:8d}  {k}', flush=True)
for a, v, name in samples:
    print(f'  ptr @{a:#x} -> {v:#x}  ({name})', flush=True)
