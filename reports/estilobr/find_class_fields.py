import numpy as np, struct, sys
pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)
name = sys.argv[4] if len(sys.argv) > 4 else 'ItemCollection'
needle = name.encode() + b'\x00'

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]:
            continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

CH = 64 * 1024 * 1024
copies = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, rn in regions:
        if md_start <= start < md_end:
            continue
        size = end - start; o = 0
        while o < size and len(copies) < 200:
            n = min(CH, size - o)
            try:
                mem.seek(start + o); data = mem.read(n)
            except Exception:
                break
            i = data.find(needle)
            while i != -1 and len(copies) < 200:
                copies.append(start + o + i)
                i = data.find(needle, i + 1)
            o += n
print(f'copias de {name}: {len(copies)}')

tset = set(copies)
ptrs = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, rn in regions:
        if md_start <= start < md_end:
            continue
        size = end - start; o = 0
        while o < size and len(ptrs) < 200:
            n = min(CH, size - o); n8 = n - (n % 8)
            try:
                mem.seek(start + o); data = mem.read(n8)
            except Exception:
                break
            if len(data) < 8: break
            arr = np.frombuffer(data, dtype='<u8')
            idx = np.nonzero(np.isin(arr, np.array(list(tset), dtype='<u8')))[0]
            for i in idx:
                ptrs.append((start + o + int(i) * 8, int(arr[i])))
            o += n8
print(f'ponteiros: {len(ptrs)}')

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

# para cada ponteiro: le +0x28 (fieldCount) e +0x50/+0x58 (tabelas)
cand = []
for a, v in ptrs:
    b = read(a, 0x60)
    if len(b) < 0x60: continue
    fc = struct.unpack_from('<Q', b, 0x28)[0]
    t1 = struct.unpack_from('<Q', b, 0x50)[0]
    t2 = struct.unpack_from('<Q', b, 0x58)[0]
    if 1 <= fc <= 300 and 0x10000 < t1 < 0x7fffffffffff and 0x10000 < t2 < 0x7fffffffffff:
        cand.append((a, v, fc, t1, t2))

print(f'candidatos com fieldCount plausivel: {len(cand)}')
for a, v, fc, t1, t2 in cand[:5]:
    print(f'\n=== name_ptr={a:#x} -> {v:#x}  fieldCount={fc} tab1={t1:#x} tab2={t2:#x} ===')
    # tenta decodificar tab1 com varios strides, procura offsets crescentes
    blob = read(t1, 0x50 * fc + 0x50)
    for stride in (0x30, 0x40, 0x50, 0x60):
        # tenta offset em +0x20 do registro (como visto: 0xbe=190)
        okc = 0
        offs = []
        for i in range(fc):
            if (i + 1) * stride + 0x20 + 4 > len(blob): break
            val = struct.unpack_from('<I', blob, i * stride + 0x20)[0]
            offs.append(val)
            if 0 < val < 0x400: okc += 1
        if okc >= fc * 0.6:
            print(f'  stride {stride:#x}: {okc}/{fc} offsets plausiveis -> {offs[:16]}')
