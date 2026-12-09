#!/usr/bin/env python3
"""Procura o magic do global-metadata (0xFAB11BAF) na memoria do processo."""
import re, sys, struct

pid = int(sys.argv[1])
magic = struct.pack('<I', 0xFAB11BAF)
hits = []

with open(f'/proc/{pid}/maps') as f:
    regions = []
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1]:
            continue
        start_s, end_s = parts[0].split('-')
        start, end = int(start_s, 16), int(end_s, 16)
        name = parts[5] if len(parts) >= 6 else ''
        regions.append((start, end, name))

print(f'regioes legiveis: {len(regions)}', flush=True)
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        if size <= 0 or size > 256 * 1024 * 1024:
            continue
        try:
            mem.seek(start)
            data = mem.read(size)
        except Exception:
            continue
        idx = data.find(magic)
        while idx != -1:
            va = start + idx
            # ler o cabecalho: magic, version, stringLiteralOffset
            hdr = data[idx:idx+64]
            if len(hdr) >= 16:
                mg, ver, sll = struct.unpack('<III', hdr[:12])
                if 20 <= ver <= 40:
                    hits.append((va, ver, sll, name, size))
                    print(f'HIT va={va:#x} version={ver} stringLiteralOff={sll:#x} regiao={name} tam={size:#x}', flush=True)
            idx = data.find(magic, idx + 1)
print(f'total de hits: {len(hits)}')
