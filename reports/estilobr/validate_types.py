import struct, sys
pid = int(sys.argv[1])
table_b = int(sys.argv[2], 16)
count = int(sys.argv[3])
maxshow = int(sys.argv[4]) if len(sys.argv) > 4 else 8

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

blob = read(table_b, 0x50 * count)
shown = 0
for i in range(count):
    rec = blob[i*0x50:(i+1)*0x50]
    vals = [struct.unpack_from('<Q', rec, k)[0] for k in range(0, 0x50, 8)]
    # nome: +0x20
    nm = cstr(vals[4])
    sub = vals[3]
    if not nm or sub < 0x10000:
        continue
    subblob = read(sub, 0x50 * 8)
    svals = [struct.unpack_from('<Q', subblob, k)[0] for k in range(0, 0x50 * 8, 8)]
    # imprime os primeiros valores +0x10,+0x18,+0x20 das 8 primeiras entradas
    triples = []
    for e in range(4):
        base = e * 0x50
        if base + 0x28 > len(subblob): break
        a10 = struct.unpack_from('<Q', subblob, base + 0x10)[0]
        a18 = struct.unpack_from('<Q', subblob, base + 0x18)[0]
        a20 = struct.unpack_from('<Q', subblob, base + 0x20)[0]
        triples.append(f'({a10},{a18},{a20})')
    print(f'[{i:3d}] {nm[:44]:<44} sub={sub:#x} entradas: {" ".join(triples)}')
    shown += 1
    if shown >= maxshow:
        break
