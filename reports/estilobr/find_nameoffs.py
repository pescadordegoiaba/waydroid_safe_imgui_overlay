import numpy as np, struct, sys
pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
md_end = int(sys.argv[3], 16)

# offsets de nomes conhecidos no arquivo (uint32)
name_offs = {
    0xa849a3: 'Roxforge.Inventory|Item',
    0xa1452a: 'ItemCollection',
    0xa1467b: 'RimItem',
    0xa14613: 'CustomData',
}

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]:
            continue
        a, b = p[0].split('-')
        regions.append((int(a, 16), int(b, 16), p[5] if len(p) >= 6 else ''))

CH = 64 * 1024 * 1024
results = {}
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start; o = 0
        while o < size:
            n = min(CH, size - o); n4 = n - (n % 4)
            try:
                mem.seek(start + o); data = mem.read(n4)
            except Exception:
                break
            if len(data) < 4:
                break
            arr = np.frombuffer(data, dtype='<u4')
            for off, label in name_offs.items():
                idx = np.nonzero(arr == np.uint32(off))[0]
                for i in idx[:5]:
                    va = start + o + int(i) * 4
                    results.setdefault(label, []).append((va, name))
            o += n4

for label, hits in results.items():
    print(f'{label}: {len(hits)}')
    for va, name in hits[:6]:
        print(f'   {va:#x}  ({name})')
if not results:
    print('nenhum offset de nome encontrado em memoria')
