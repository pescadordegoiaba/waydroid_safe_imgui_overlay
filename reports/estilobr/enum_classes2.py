import numpy as np, struct, sys

pid = int(sys.argv[1])
outfile = sys.argv[2] if len(sys.argv) > 2 else 'il2cpp_classes.txt'

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]:
            continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

CH = 64 * 1024 * 1024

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
    if not s or len(s) > 70 or any(ord(c) < 32 for c in s): return None
    return s

# varre rw- anon: procura pares adjacentes (name@+0x10, ns@+0x18) de ponteiros para strings validas
print('varrendo memoria rw- por pares (name, namespace)...', flush=True)
classes = {}
seen_ptrs = set()
for start, end, name in regions:
    if name:  # pula file-backed (so anon)
        continue
    size = end - start
    if size > 512 * 1024 * 1024:
        continue
    o = 0
    while o < size:
        n = min(CH, size - o); n8 = n - (n % 8)
        try:
            mem.seek(start + o); data = mem.read(n8)
        except Exception:
            break
        if len(data) < 16:
            break
        arr = np.frombuffer(data, dtype='<u8')
        # candidatos: dois u64 com bit alta setada (ponteiros de usuario)
        cand = (arr > 0x10000) & (arr < 0x7fffffffffff)
        idx = np.nonzero(cand[:-1] & cand[1:])[0]
        for i in idx:
            va_name = int(arr[i]); va_ns = int(arr[i + 1])
            nm = cstr(va_name)
            if not nm: continue
            ns = cstr(va_ns)
            if ns is None: continue
            cls = start + o + int(i) * 8 - 0x10
            if cls in seen_ptrs: continue
            seen_ptrs.add(cls)
            classes[(ns, nm)] = cls
        o += n8
    print(f'  {start:#x} ok (total {len(classes)})', flush=True)

print(f'classes unicas: {len(classes)}', flush=True)
with open(outfile, 'w') as f:
    for (ns, nm), cls in sorted(classes.items()):
        f.write(f'{cls:#x}\t{ns}\t{nm}\n')
print(f'gravado {outfile}')

# amostra de inventario
inv = [(ns, nm, cls) for (ns, nm), cls in classes.items()
       if 'Inventory' in ns or 'Customization' in ns or 'Vehicles' in ns]
print(f'\nclasses de inventario/carros: {len(inv)}')
for ns, nm, cls in sorted(inv)[:30]:
    print(f'  {ns}.{nm}  cls={cls:#x}')
