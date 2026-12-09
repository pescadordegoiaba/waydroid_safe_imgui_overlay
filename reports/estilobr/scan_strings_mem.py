#!/usr/bin/env python3
"""Procura copias dos nomes de classe na memoria (UTF-8 e UTF-16), fora do mapeamento do metadata."""
import struct, sys

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)

pats = {
    'ascii RimItem': b'RimItem\x00',
    'ascii CustomData': b'CustomData\x00',
    'utf16 RimItem': 'RimItem'.encode('utf-16-le') + b'\x00\x00',
    'utf16 CustomData': 'CustomData'.encode('utf-16-le') + b'\x00\x00',
}

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        name = parts[5] if len(parts) >= 6 else ''
        regions.append((int(a, 16), int(b, 16), name))

CH = 32 * 1024 * 1024
found = {k: [] for k in pats}
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        if start == md_start:
            continue  # pula o proprio mapping do metadata
        size = end - start
        off = 0
        while off < size:
            n = min(CH, size - off)
            try:
                mem.seek(start + off)
                data = mem.read(n)
            except Exception:
                break
            for tag, pat in pats.items():
                i = data.find(pat)
                while i != -1 and len(found[tag]) < 8:
                    found[tag].append((start + off + i, name))
                    i = data.find(pat, i + 1)
            off += n

for tag, hits in found.items():
    print(f'{tag}: {len(hits)}')
    for addr, name in hits[:6]:
        print(f'   {addr:#x}  region={name}')
