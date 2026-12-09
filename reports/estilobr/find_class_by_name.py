import struct, sys
pid = int(sys.argv[1]); md_start = int(sys.argv[2], 16); md_end = int(sys.argv[3], 16)
needle = sys.argv[4].encode() + b'\x00'

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]: continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

CH = 64 * 1024 * 1024
copies = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        if md_start <= start < md_end: continue
        size = end - start; o = 0
        while o < size:
            n = min(CH, size - o)
            try: mem.seek(start + o); data = mem.read(n)
            except Exception: break
            i = data.find(needle)
            while i != -1 and len(copies) < 40:
                copies.append(start + o + i); i = data.find(needle, i + 1)
            o += n
print(f'copias de {needle!r}: {len(copies)}')
for c in copies[:6]: print(f'  @ {c:#x}')

if not copies: sys.exit(0)
tset = set(copies)
ptrs = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start; o = 0
        while o < size:
            n = min(CH, size - o)
            try: mem.seek(start + o); data = mem.read(n)
            except Exception: break
            if len(data) < 8: break
            for i in range(0, len(data) - 7, 8):
                if struct.unpack_from('<Q', data, i)[0] in tset:
                    ptrs.append((start + o + i))
            o += n
print(f'ponteiros: {len(ptrs)}')

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try: mem.seek(a); return mem.read(n)
        except Exception: return b''
def cstr(a):
    b = read(a, 64); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    return s if all(ord(c) >= 32 for c in s) else None

for a in ptrs[:4]:
    print(f'\n=== ptr @ {a:#x} ===')
    blob = read(a - 0x60, 0x120); base = a - 0x60
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        s = cstr(v)
        mark = ' <==name' if base + k == a else ''
        print(f'  {base+k:#014x} (rel {k-0x60:+#06x}): {v:#018x}' + (f'  "{s}"' if s else '') + mark)
    break
