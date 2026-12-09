#!/usr/bin/env python3
# validate_stack.py <pid> — valida o stack de edicao completo:
# 1) achar instancias de Inventory.Item (objeto[0] == klass*)
# 2) ler _name (string in-place: length@+0x10, chars@+0x14)
# 3) round-trip de escrita na string (mesmo valor)
# 4) editar _price int32 (+0x40) e restaurar
import os, struct, re, sys, numpy as np

pid = int(sys.argv[1])
ITEM_KLASS = 0x7facc1e1ba40
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError('range')
    return os.pread(fd, n, a)

def regions():
    out = []
    with open(f'/proc/{pid}/maps') as f:
        for line in f:
            m = re.match(r'([0-9a-f]+)-([0-9a-f]+) (rw)', line)
            if m:
                s, e = int(m.group(1), 16), int(m.group(2), 16)
                if 0x1000 <= e - s <= (1 << 27):
                    out.append((s, e))
    return out

# 1) instancias
hits = []
for s, e in regions():
    try:
        buf = os.pread(fd, e - s, s)
    except OSError:
        continue
    n = len(buf) // 8
    arr = np.frombuffer(buf[:n * 8], dtype='<u8')
    idx = np.nonzero(arr == np.uint64(ITEM_KLASS))[0]
    for i in idx:
        hits.append(s + i * 8)
print(f'instancias de Item: {len(hits)}')
insts = []
for h in hits[:40]:
    try:
        rec = pread(h, 0x60)
    except OSError:
        continue
    insts.append(h)
    name_p = struct.unpack_from('<Q', rec, 0x20)[0]
    price = struct.unpack_from('<i', rec, 0x40)[0]
    stackable = rec[0x38]
    info = f'inst={h:#x} price={price} stackable={stackable}'
    if name_p:
        try:
            raw = pread(name_p, 0x80)
            slen = struct.unpack_from('<i', raw, 0x10)[0]
            if 0 < slen < 60:
                s = raw[0x14:0x14 + slen * 2].decode('utf-16-le', errors='replace')
                info += f' name={s!r}'
        except OSError:
            pass
    print(' ', info)
    if len(insts) >= 5:
        break

if not insts:
    print('SEM INSTANCIAS — nada a validar')
    sys.exit(0)

# 2/3) round-trip na string da primeira instancia
inst = insts[0]
rec = pread(inst, 0x60)
name_p = struct.unpack_from('<Q', rec, 0x20)[0]
raw = pread(name_p, 0x80)
slen = struct.unpack_from('<i', raw, 0x10)[0]
old = raw[0x14:0x14 + slen * 2]
print(f'string: len={slen} bytes[0:8]={old[:8].hex()}')
# escreve o MESMO valor de volta
os.lseek(fd, 0, 0)
w = os.pwrite(fd, old, name_p + 0x14)
print(f'pwrite round-trip: {w} bytes (esperado {len(old)})')
chk = pread(name_p, 0x14 + len(old))[0x14:]
print('round-trip OK' if chk == old else 'round-trip FALHOU')

# 4) edita _price e restaura
old_price = struct.unpack_from('<i', pread(inst, 0x44), 0x40)[0]
new_price = old_price + 1000
os.pwrite(fd, struct.pack('<i', new_price), inst + 0x40)
chk = struct.unpack_from('<i', pread(inst, 0x44), 0x40)[0]
print(f'price: {old_price} -> escreveu {new_price} -> leu {chk}: ' + ('OK' if chk == new_price else 'FALHOU'))
os.pwrite(fd, struct.pack('<i', old_price), inst + 0x40)
chk = struct.unpack_from('<i', pread(inst, 0x44), 0x40)[0]
print(f'restaurou para {old_price}: ' + ('OK' if chk == old_price else 'FALHOU'))

# 5) statics: quais classes do dump tem static_fields validos?
records = []
with open('roxforge_records.txt') as f:
    for line in f:
        m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line.strip())
        if m:
            records.append((int(m.group(1), 16), m.group(2), m.group(3)))
nstat = 0
for p, ns, name in records:
    try:
        r = pread(p, 0xC0)
        sfp = struct.unpack_from('<Q', r, 0xB8)[0]
        if sfp and sfp > (1 << 16):
            nstat += 1
            if nstat <= 8:
                print(f'static_fields OK: {ns}.{name} @ {sfp:#x}')
    except OSError:
        pass
print(f'classes com static_fields: {nstat}/{len(records)}')
