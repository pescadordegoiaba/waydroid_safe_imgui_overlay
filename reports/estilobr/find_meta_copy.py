#!/usr/bin/env python3
"""Fase 1: copias de 'Roxforge.Inventory|Item' fora do mapeamento do metadata.
Fase 2: ponteiros (8 bytes) para essas copias em toda a memoria legivel."""
import struct, sys

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)
needle = b'Roxforge.Inventory|Item\x00'

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        name = parts[5] if len(parts) >= 6 else ''
        regions.append((int(a, 16), int(b, 16), name))

CH = 64 * 1024 * 1024
copies = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        if md_start <= start < md_end:
            continue
        size = end - start
        off = 0
        while off < size:
            n = min(CH, size - off)
            try:
                mem.seek(start + off); data = mem.read(n)
            except Exception:
                break
            i = data.find(needle)
            while i != -1:
                copies.append(start + off + i)
                i = data.find(needle, i + 1)
            off += n

print(f'copias encontradas: {len(copies)}', flush=True)
for c in copies[:10]:
    print(f'  copy @ {c:#x}', flush=True)

if copies:
    target_set = set(copies)
    ptrs = []
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        for start, end, name in regions:
            if md_start <= start < md_end:
                continue
            size = end - start
            off = 0
            while off < size:
                n = min(CH, size - off)
                try:
                    mem.seek(start + off); data = mem.read(n)
                except Exception:
                    break
                for i in range(0, len(data) - 7, 8):
                    v = struct.unpack_from('<Q', data, i)[0]
                    if v in target_set:
                        ptrs.append((start + off + i, v))
                off += n
    print(f'ponteiros para as copias: {len(ptrs)}', flush=True)
    for a, v in ptrs[:20]:
        print(f'  ptr {a:#x} -> {v:#x}', flush=True)
