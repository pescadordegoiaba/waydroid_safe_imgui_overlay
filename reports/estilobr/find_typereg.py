import struct, sys
pid = int(sys.argv[1])
# regiao do heap que contem os tipos (onde ficam name_ptr e registros)
start = int(sys.argv[2], 16)
size = int(sys.argv[3], 16)
name_ptr = int(sys.argv[4], 16)   # endereco que aponta para "ItemCollection"
field_count = int(sys.argv[5])

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

# procura a struct de tipo: ponteiro para name_ptr em +-0x200 ao redor
data = read(start, size)
print(f'lidos {len(data)} bytes; procurando ponteiro {name_ptr:#x}')

tp = struct.pack('<Q', name_ptr)
i = data.find(tp)
found = []
while i != -1 and len(found) < 20:
    found.append(start + i)
    i = data.find(tp, i + 1)
print(f'ocorrencias do ponteiro: {len(found)}')

for a in found:
    print(f'\n=== ptr @ {a:#x} ===')
    blob = read(a - 0x40, 0x120)
    base = a - 0x40
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        note = ''
        if v == field_count: note = ' <== fieldCount?'
        print(f'  {base+k:#014x} rel {k-0x40:+#07x}: {v:#018x}{note}')
