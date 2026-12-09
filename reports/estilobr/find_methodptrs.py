#!/usr/bin/env python3
"""Acha arrays de ponteiros para o intervalo de codigo do libil2cpp (methodPointers)."""
import numpy as np, sys

pid = int(sys.argv[1])
lo = int(sys.argv[2], 16)
hi = int(sys.argv[3], 16)

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16), parts[5] if len(parts) >= 6 else ''))

CH = 64 * 1024 * 1024
runs = []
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
            if len(data) < 8:
                break
            arr = np.frombuffer(data, dtype='<u8')
            mask = (arr >= lo) & (arr < hi)
            # encontra sequencias de True com >= 20 elementos
            idx = np.nonzero(mask)[0]
            if idx.size >= 20:
                # agrupa por continuidade de indice
                breaks = np.nonzero(np.diff(idx) > 1)[0]
                seg_starts = np.concatenate(([0], breaks + 1))
                seg_ends = np.concatenate((breaks, [idx.size - 1]))
                for s, e in zip(seg_starts, seg_ends):
                    length = int(e - s + 1)
                    if length >= 20:
                        addr = start + off + int(idx[s]) * 8
                        runs.append((length, addr, name, int(arr[idx[s]])))
            off += n8

runs.sort(reverse=True)
print(f'sequencias >=20: {len(runs)}', flush=True)
for length, addr, name, first in runs[:15]:
    print(f'  {length:6d} ponteiros @ {addr:#x}  primeiro={first:#x}  {name}', flush=True)
