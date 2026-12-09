import re, struct, sys
pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)

# ---- 1) strings "ns|Classe" no heap (copia deserializada? ou inline) ----
regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]:
            continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

CH = 64 * 1024 * 1024
target = b'Inventory|Item\x00'
copies = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        if md_start <= start < md_end:
            continue
        size = end - start; o = 0
        while o < size and len(copies) < 20:
            n = min(CH, size - o)
            try:
                mem.seek(start + o); data = mem.read(n)
            except Exception:
                break
            i = data.find(target)
            while i != -1 and len(copies) < 20:
                copies.append(start + o + i)
                i = data.find(target, i + 1)
            o += n

print(f'copias de "Inventory|Item\\0": {len(copies)}')
for c in copies[:10]:
    print(f'  @ {c:#x}')

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

def cstr(a, limit=64):
    if a < 0x10000: return None
    b = read(a, limit); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    if not s or any(ord(c) < 32 for c in s): return None
    return s

# ---- 2) dump entorno de cada copia ----
for a in copies[:6]:
    print(f'\n=== {a:#x} ===')
    blob = read(a - 0x40, 0xC0)
    base = a - 0x40
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        s = cstr(v)
        line = f'  {base+k:#014x} rel {k-0x40:+#07x}: {v:#018x}'
        if s: line += f'  "{s}"'
        print(line)
