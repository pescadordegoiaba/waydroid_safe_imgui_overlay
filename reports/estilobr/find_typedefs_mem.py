import struct, sys, re
# Procura na memoria do processo: pares u32 consecutivos (V1, V2) onde ambos apontam
# para strings validas no metadata (md_start + V = offset de string ascii)
# Isso identifica a tabela de TypeDefinitions decriptada em memoria.

pid = int(sys.argv[1])
md_start = int(sys.argv[2], 16)
mdfile = sys.argv[3]

md = open(mdfile, 'rb').read()
# construir conjunto de offsets validos de string (todo byte onde comeca uma string ascii >= 3)
str_starts = set()
for m in re.finditer(rb'[A-Za-z_][A-Za-z0-9_.|`<>]{3,120}\x00', md):
    str_starts.add(m.start())
print(f'offsets de strings validos no metadata: {len(str_starts)}', flush=True)

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'w' not in p[1][:3] or 'r' not in p[1][:3]:
            continue
        a, b = p[0].split('-')
        name = p[5] if len(p) >= 6 else ''
        if name.startswith('/'):
            continue  # so anon
        regions.append((int(a, 16), int(b, 16), name))

print(f'regioes rw- anonimas: {len(regions)}', flush=True)

CH = 64 * 1024 * 1024
found_tables = []
ss = np_set = None
import numpy as np
ss_arr = np.array(sorted(str_starts), dtype=np.uint32)
print(f'ss_arr: {len(ss_arr)} elementos', flush=True)

with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end, name in regions:
        size = end - start
        if size > 600 * 1024 * 1024:
            continue
        o = 0
        while o < size:
            n = min(CH, size - o); n4 = n - (n % 4)
            try:
                mem.seek(start + o); data = mem.read(n4)
            except Exception:
                break
            if len(data) < 8:
                break
            arr = np.frombuffer(data, dtype='<u4')
            # valores que caem no range de strings do metadata
            lo = 0x800000
            hi = 0x1200000
            mask = (arr >= lo) & (arr <= hi)
            idx = np.nonzero(mask)[0]
            if len(idx) < 10:
                o += n4
                continue
            # validar: quantos desses valores apontam para strings reais?
            vals = arr[idx]
            valid = np.isin(vals, ss_arr)
            nv = int(np.sum(valid))
            if nv > 20:
                # encontrar o inicio da sequencia de validos
                first_valid = None
                for j in range(len(idx)):
                    if valid[j]:
                        first_valid = j
                        break
                if first_valid is not None:
                    va = start + o + int(idx[first_valid]) * 4
                    found_tables.append((va, nv, name))
                    print(f'  TABELA @ {va:#x}: {nv}/{len(idx)} valores validos ({name})', flush=True)
            o += n4

print(f'\ntabelas encontradas: {len(found_tables)}')
