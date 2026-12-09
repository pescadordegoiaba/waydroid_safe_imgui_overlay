#!/usr/bin/env python3
# poc_api.py <pid> — prova de conceito: enum resolve, statics, string layout
import os, struct, re, sys

pid = int(sys.argv[1])
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError('range')
    return os.pread(fd, n, a)

def cstr(a, n=80):
    try:
        c = pread(a, n)
    except OSError:
        return None
    z = c.find(b'\0')
    if z <= 0:
        return None
    try:
        s = c[:z].decode('ascii')
    except UnicodeDecodeError:
        return None
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.<>\[\]`/]*', s) else None

def type_info(tp):
    raw = pread(tp, 16)
    data = struct.unpack_from('<Q', raw, 0)[0]
    tenum = (struct.unpack_from('<I', raw, 8)[0] >> 16) & 0xFF
    return data, tenum

# 1) Brakes._type: VALUETYPE -> enum?
brakes = 0x7facc1c23b80
rec = pread(brakes, 0x110)
fields_p = struct.unpack_from('<Q', rec, 0x80)[0]
sf = struct.unpack_from('<Q', rec, 0xB8)[0]
print(f'Brakes: fields@{fields_p:#x} static_fields@{sf:#x}')
fi = pread(fields_p, 32)
tp = struct.unpack_from('<Q', fi, 8)[0]
cls_p, tenum = type_info(tp)
print(f'_type: kind={tenum} cls={cls_p:#x} name={cstr(cls_p+0x10)} ns={cstr(cls_p+0x18)}')
par = struct.unpack_from('<Q', pread(cls_p, 0x70), 0x58)[0]
print(f'  parent: {cstr(par+0x10) if par else None} / {cstr(par+0x18) if par else None}')
# fields do enum
pf = struct.unpack_from('<Q', pread(cls_p, 0x110), 0x80)[0]
if pf:
    fi0 = pread(pf, 64)
    for i in range(2):
        vn = struct.unpack_from('<Q', fi0, i*32)[0]
        vt = struct.unpack_from('<Q', fi0, i*32+8)[0]
        vo = struct.unpack_from('<i', fi0, i*32+0x18)[0]
        kind = (struct.unpack_from('<I', pread(vt, 16), 8)[0] >> 16) & 0xFF if vt else -1
        print(f'  enum field[{i}]: {cstr(vn)} off={vo} kind={kind}')

# 2) Engine statics
engine = 0x7facc1c37bf0
rec_e = pread(engine, 0x110)
sf_e = struct.unpack_from('<Q', rec_e, 0xB8)[0]
print(f'Engine static_fields @ {sf_e:#x}')
if sf_e:
    raw = pread(sf_e, 16)
    f0, f8 = struct.unpack_from('<2f', raw, 0)
    print(f'  @0 as float = {f0}, @4 = {f8}')

# 3) static_fields de outras classes (Item/EngineSpecs/PowertrainComponentV2)
for name, addr in [('Item', 0x7facc1e1ba40), ('EngineSpecs', 0x7facc1d6a400),
                   ('PowertrainComponentV2', 0x7facc1c37df0)]:
    r = pread(addr, 0x110)
    s = struct.unpack_from('<Q', r, 0xB8)[0]
    print(f'{name}: static_fields = {s:#x}' if s else f'{name}: static_fields = 0')
