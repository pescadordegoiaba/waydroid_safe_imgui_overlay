import re, struct, sys
pid = int(sys.argv[1])
start = int(sys.argv[2], 16)
size = int(sys.argv[3], 16)
needle = sys.argv[4].encode()

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

data = read(start, size)
print(f'lidos {len(data)} bytes; procurando {needle!r}')

hits = []
i = data.find(needle)
while i != -1 and len(hits) < 12:
    hits.append(i)
    i = data.find(needle, i + 1)
print(f'ocorrencias: {len(hits)}')

for h in hits[:4]:
    a = start + h
    print(f'\n=== @ {a:#x} ===')
    blob = read(a - 0x60, 0x180)
    base = a - 0x60
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        s = None
        if 0x10000 < v < 0x7fffffffffff:
            b = read(v, 64); z = b.find(b'\x00')
            if z > 0:
                try:
                    t = b[:z].decode('utf-8')
                    if t and all(ord(c) >= 32 for c in t): s = t
                except Exception: pass
        hx = ' '.join(f'{x:02x}' for x in blob[k:k+8])
        asc = ''.join(chr(x) if 32 <= x < 127 else '.' for x in blob[k:k+8])
        line = f'{base+k:#014x}  {hx:<23}  {asc}'
        if s: line += f'   -> "{s}"'
        print(line)
