#!/usr/bin/env python3
"""Procura 'Roxforge.Inventory\\0' e ponteiros para essas copias (heap do il2cpp)."""
import struct, sys
pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)
needle = b'Roxforge.Inventory\x00'

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16), parts[5] if len(parts) >= 6 else ''))

CH = 64 * 1024 * 1024
copies = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        if md_start <= start < md_end:
            continue
        size = end - start
        o = 0
        while o < size:
            n = min(CH, size - o)
            try:
                mem.seek(start + o); data = mem.read(n)
            except Exception:
                break
            i = data.find(needle)
            while i != -1 and len(copies) < 50:
                copies.append(start + o + i)
                i = data.find(needle, i + 1)
            o += n
print(f'copias de "Roxforge.Inventory\\0": {len(copies)}')
for c in copies[:8]:
    print(f'  copy @ {c:#x}')

if not copies:
    sys.exit(0)

target_set = set(copies)
ptrs = []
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
                if v in target_set:
                    ptrs.append((start + o + i, v))
            o += n
print(f'ponteiros para as copias: {len(ptrs)}')

# dump entorno dos primeiros ponteiros (candidato Il2CppClass com name em +0x10)
for a, v in ptrs[:4]:
    print(f'\n=== ptr @ {a:#x} -> {v:#x} ===')
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        for delta in (0x10, 0x18, 0x08):
            cls = a - delta
            mem.seek(cls - 0x40)
            blob = mem.read(0x140)
            print(f'--- candidato cls={cls:#x} (name em +0x{delta:x}) ---')
            for k in range(0, len(blob), 8):
                p = struct.unpack_from('<Q', blob, k)[0]
                if p == 0:
                    continue
                tag = ''
                if k == 0x40 + delta: tag = ' <== name'
                print(f'  +{k-0x40:#06x}: {p:#018x}{tag}')
            break
