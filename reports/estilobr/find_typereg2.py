import struct, sys
pid = int(sys.argv[1])
name_ptr = int(sys.argv[2], 16)   # endereco que aponta para "ItemCollection"
field_count = int(sys.argv[3])

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]: continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

tp = struct.pack('<Q', name_ptr)
CH = 64 * 1024 * 1024
found = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, rn in regions:
        size = end - start; o = 0
        while o < size and len(found) < 30:
            n = min(CH, size - o)
            try:
                mem.seek(start + o); data = mem.read(n)
            except Exception:
                break
            i = data.find(tp)
            while i != -1 and len(found) < 30:
                found.append(start + o + i)
                i = data.find(tp, i + 1)
            o += n
print(f'ocorrencias do ponteiro: {len(found)}')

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

for a in found[:4]:
    print(f'\n=== ptr @ {a:#x} ===')
    blob = read(a - 0x80, 0x140)
    base = a - 0x80
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        s = cstr(v)
        note = ' <== fieldCount' if v == field_count else ''
        line = f'  {base+k:#014x} rel {k-0x80:+#07x}: {v:#018x}'
        if s: line += f'  "{s}"'
        print(line + note)
