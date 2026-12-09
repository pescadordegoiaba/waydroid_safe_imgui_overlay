import struct, sys
pid = int(sys.argv[1])
md_base = int(sys.argv[2], 16)

# .data/.bss do libil2cpp.so (view traduzida) - rw regions
# vamos escanear TODAS as rw- regioes que estao no espaço 0x4000... (translated)
regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'rw' not in p[1][:2]:
            continue
        a, b = p[0].split('-')
        sa, ea = int(a, 16), int(b, 16)
        # translated space: endereços que começam com 0x4000
        if sa >= 0x400000000000 and sa < 0x500000000000:
            regions.append((sa, ea, p[5] if len(p) >= 6 else ''))

print(f'regioes rw no espaço traduzido: {len(regions)}')
for sa, ea, name in regions[:10]:
    print(f'  {sa:#x}-{ea:#x} ({ea-sa:#x}) {name}')

# procurar o valor md_base como u64
target = struct.pack('<Q', md_base)
print(f'\nprocurando {target.hex()} (md_base={md_base:#x})...')

CH = 8 * 1024 * 1024
hits = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for sa, ea, name in regions:
        size = ea - sa
        o = 0
        while o < size:
            n = min(CH, size - o)
            try:
                mem.seek(sa + o); data = mem.read(n)
            except Exception:
                break
            i = data.find(target)
            while i != -1 and len(hits) < 50:
                hits.append((sa + o + i, name))
                i = data.find(target, i + 1)
            o += n

print(f'hit(s): {len(hits)}')
for a, name in hits[:20]:
    print(f'  {a:#x} ({name})')

# para cada hit, dumpar o entorno (o header de metadata decriptado estaria lá)
for a, name in hits[:5]:
    print(f'\n=== entorno de {a:#x} ===')
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a - 0x20); blob = mem.read(0x100)
        except Exception:
            continue
    base = a - 0x20
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        line = f'{base+k:#014x}  {v:#018x}'
        if base + k == a:
            line += '  <== md_base'
        print(line)
