import numpy as np, struct, sys, re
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

def scan_ptr_to(va, limit=30):
    """acha ponteiros de 8 bytes == va"""
    out = []
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        for start, end, name in regions:
            size = end - start; o = 0
            while o < size and len(out) < limit:
                n = min(CH, size - o); n8 = n - (n % 8)
                try:
                    mem.seek(start + o); data = mem.read(n8)
                except Exception:
                    break
                if len(data) >= 8:
                    arr = np.frombuffer(data, dtype='<u8')
                    idx = np.nonzero(arr == np.uint64(va))[0]
                    for i in idx[:max(0, limit - len(out))]:
                        out.append((start + o + int(i) * 8, name))
                o += n8
    return out

# procurar ponteiros para a string "Roxforge.Inventory|Item" no metadata (0xa849a3)
target = md_start + 0xa849a3
print(f'alvo {target:#x}')
ptrs = scan_ptr_to(target)
print(f'ponteiros: {len(ptrs)}')
for a, name in ptrs[:10]:
    print(f'  {a:#x}  ({name})')

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

def cstr(a, limit=80):
    if a < 0x10000: return None
    b = read(a, limit); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    if not s or any(ord(c) < 32 for c in s): return None
    return s

for a, name in ptrs[:4]:
    print(f'\n=== ptr @ {a:#x} ===')
    blob = read(a - 0x60, 0x140)
    base = a - 0x60
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        s = cstr(v)
        mark = ' <== alvo' if base + k == a else ''
        line = f'  {base+k:#014x} rel {k-0x60:+#07x}: {v:#018x}'
        if s: line += f'  "{s}"'
        print(line + mark)
