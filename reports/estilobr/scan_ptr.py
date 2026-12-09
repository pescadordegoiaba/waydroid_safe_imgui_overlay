#!/usr/bin/env python3
"""Procura ponteiros de 64 bits para enderecos-alvo e dumpar o entorno (candidato a Il2CppClass)."""
import struct, sys

pid = int(sys.argv[1])
targets = set(int(x, 16) for x in sys.argv[2:])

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
hits = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        off = 0
        while off < size:
            n = min(CH, size - off)
            try:
                mem.seek(start + off)
                data = mem.read(n)
            except Exception:
                break
            for i in range(0, len(data) - 7, 8):
                v = struct.unpack_from('<Q', data, i)[0]
                if v in targets:
                    hits.append((start + off + i, v))
            off += n

print(f'ponteiros: {len(hits)}', flush=True)
uniq = {}
for addr, v in hits:
    uniq.setdefault(v, []).append(addr)

with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for v, addrs in list(uniq.items())[:6]:
        print(f'\n=== alvo {v:#x}  {len(addrs)} ponteiros ===', flush=True)
        for a in addrs[:4]:
            print(f'  ptr em {a:#x}', flush=True)
            # dump do candidato a classe: a - 0x10 (name) e a - 0x18 (namespaze)
            for delta in (0x10, 0x18):
                cls = a - delta
                try:
                    mem.seek(cls - 0x40)
                    blob = mem.read(0x100)
                except Exception:
                    continue
                print(f'   candidato cls={cls:#x} (name em +0x{delta:x})', flush=True)
                for k in range(0, len(blob), 8):
                    p = struct.unpack_from('<Q', blob, k)[0]
                    if p == 0:
                        continue
                    print(f'     +{k-0x40:#06x}: {p:#018x}', flush=True)
                break