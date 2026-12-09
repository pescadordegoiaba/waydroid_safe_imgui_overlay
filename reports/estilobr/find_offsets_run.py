import struct, sys
pid = int(sys.argv[1])
regions_spec = sys.argv[2]  # ex: 0x7facb0000000:0x1000000,0x7face0000000:0x2000000
nptr = int(sys.argv[3], 16)  # endereco do nome "ItemCollection"
fc = int(sys.argv[4])

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

def cstr(a, limit=48):
    if a < 0x10000: return None
    b = read(a, limit); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    if not s or any(ord(c) < 32 for c in s): return None
    return s

for spec in regions_spec.split(','):
    sa, ss = spec.split(':')
    start = int(sa, 16); size = int(ss, 16)
    data = read(start, size)
    n = len(data)
    print(f'varrendo {start:#x} ({n} bytes)')
    # procura runs de >=8 u32 crescentes em [8,0x800] com passo 4 ou 8
    i = 0
    runs = []
    while i < n - 40:
        v0 = struct.unpack_from('<I', data, i)[0]
        if 8 <= v0 <= 0x800:
            # tenta passo 4 e 8
            for step in (4, 8, 1):
                vals = [v0]
                j = i
                ok = True
                for k in range(1, 10):
                    nv = vals[-1] + step
                    j2 = j + 4 if step != 8 else j + 8
                    if j2 + 4 > n:
                        ok = False; break
                    v2 = struct.unpack_from('<I', data, j2)[0]
                    if v2 != nv:
                        ok = False; break
                    vals.append(v2)
                    j = j2
                if ok and len(vals) >= 10:
                    runs.append((start + i, step, vals))
                    i = j
                    break
        i += 4
    for a, step, vals in runs[:10]:
        print(f'  run @ {a:#x} step={step} vals={vals[:10]}...')
    if runs:
        # para o primeiro run, procura ponteiros para strings perto (nome dos campos)
        a0, step, vals = runs[0]
        lo = max(0, (a0 - start) - 0x400)
        hi = min(n, (a0 - start) + 0x400 + step * fc)
        print(f'  entorno do run {a0:#x}:')
        for k in range(lo, hi, 8):
            v = struct.unpack_from('<I', data, k)[0]
            v64 = struct.unpack_from('<Q', data, k)[0]
            s = cstr(v64)
            if s and 3 <= len(s) <= 40:
                print(f'    +{k - (a0 - start):+#06x} ({a0 - start + k:#x}): "{s}"')
