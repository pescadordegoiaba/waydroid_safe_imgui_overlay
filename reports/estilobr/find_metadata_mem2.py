#!/usr/bin/env python3
"""Scan chunked de /proc/<pid>/mem procurando o magic do global-metadata e variantes."""
import struct, sys

pid = int(sys.argv[1])
magics = {
    'v29+': struct.pack('<I', 0xFAB11BAF),
}
CHUNK = 64 * 1024 * 1024

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        parts = line.split()
        if len(parts) < 2 or 'r' not in parts[1][:3]:
            continue
        a, b = parts[0].split('-')
        regions.append((int(a, 16), int(b, 16), parts[5] if len(parts) >= 6 else ''))

print(f'regioes: {len(regions)}', flush=True)
hits = 0
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        if size <= 0:
            continue
        off = 0
        while off < size:
            n = min(CHUNK, size - off)
            try:
                mem.seek(start + off)
                data = mem.read(n)
            except Exception:
                break
            for idx in [i for i in range(len(data)) if False]:
                pass
            for tag, magic in magics.items():
                i = data.find(magic)
                while i != -1:
                    va = start + off + i
                    hdr = data[i:i + 64]
                    if len(hdr) >= 12:
                        mg, ver, sll = struct.unpack('<III', hdr[:12])
                        print(f'HIT {tag} va={va:#x} ver={ver} sll={sll:#x} region={name} size={size:#x}', flush=True)
                        hits += 1
                    i = data.find(magic, i + 1)
            off += n
print(f'hits={hits}')
