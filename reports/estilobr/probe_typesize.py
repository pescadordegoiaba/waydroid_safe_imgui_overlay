import numpy as np, struct, sys

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]:
            continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

CH = 64 * 1024 * 1024

def scan_all(pattern, limit=200, skip_md=False):
    found = []
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        for start, end, name in regions:
            if skip_md and md_start <= start < md_end:
                continue
            size = end - start; o = 0
            while o < size:
                n = min(CH, size - o)
                try:
                    mem.seek(start + o); data = mem.read(n)
                except Exception:
                    break
                if not data:
                    break
                if len(pattern) >= 8:
                    arr = np.frombuffer(data, dtype=np.uint8)
                    # busca por numpy: janelas
                    k = len(pattern)
                    # usa np para achar o primeiro byte e validar
                    hits = np.nonzero(arr == pattern[0])[0]
                    for i in hits:
                        if i + k <= len(arr) and bytes(arr[i:i+k]) == pattern:
                            found.append((start + o + int(i), name))
                            if len(found) >= limit:
                                return found
                else:
                    i = data.find(pattern)
                    while i != -1 and len(found) < limit:
                        found.append((start + o + i, name))
                        i = data.find(pattern, i + 1)
                o += n
    return found

# 1) descritores "TypeSize="
hits = scan_all(b'TypeSize=', 40)
print(f'TypeSize= : {len(hits)}')
for a, name in hits[:6]:
    blob = read = b''
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a - 0x80); blob = mem.read(0x180)
        except Exception:
            pass
    # imprime strings no entorno
    import re
    strs = re.findall(rb'[ -~]{4,80}', blob)
    print(f'  @ {a:#x} ({name}): ' + ' | '.join(s.decode() for s in strs[:8]))
