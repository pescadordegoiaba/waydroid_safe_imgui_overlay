#!/usr/bin/env python3
"""Acha o Il2CppCodeRegistration: procura o ponteiro para o array methodPointers e o count."""
import struct, sys
pid = int(sys.argv[1])
arr = int(sys.argv[2], 16)     # endereco do array methodPointers
count = int(sys.argv[3])       # numero de metodos

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16), parts[5] if len(parts) >= 6 else ''))

CH = 64 * 1024 * 1024
hits = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        o = 0
        while o < size:
            n = min(CH, size - o)
            try:
                mem.seek(start + o); data = mem.read(n)
            except Exception:
                break
            if len(data) < 8:
                break
            for i in range(0, len(data) - 7, 8):
                v = struct.unpack_from('<Q', data, i)[0]
                if v == arr:
                    hits.append((start + o + i, name))
            o += n

print(f'ponteiros para methodPointers: {len(hits)}')
for a, name in hits[:6]:
    print(f'\n=== ptr @ {a:#x} ({name}) ===')
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        mem.seek(a - 0x20)
        blob = mem.read(0x80)
    base = a - 0x20
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        note = ''
        if v == count:
            note = '  <== count'
        print(f'{base+k:#014x}  {v:#018x}{note}')
