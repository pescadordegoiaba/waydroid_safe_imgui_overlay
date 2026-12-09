#!/usr/bin/env python3
# probe_enum.py — resolve kind17 (VALUETYPE) com page-aware cstr
import os, struct, re

pid = 49016
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

def page_cstr(a, n=96):
    try:
        out = b''
        addr = a
        remaining = n
        while remaining > 0:
            sz = min(remaining, 0x1000 - (addr & 0xFFF))
            out += os.pread(fd, sz, addr)
            if b'\0' in out:
                break
            addr += sz
            remaining -= sz
    except OSError:
        return None
    z = out.find(b'\0')
    if z <= 0:
        return None
    try:
        s = out[:z].decode('ascii')
    except UnicodeDecodeError:
        return None
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.|]*', s) else None

def name_of_class(k):
    try:
        return page_cstr(struct.unpack_from('<Q', pread(k, 0x20), 0x10)[0])
    except OSError:
        return None

def parent_of_class(k):
    try:
        par = struct.unpack_from('<Q', pread(k, 0x70), 0x58)[0]
        if not par:
            return None
        return (page_cstr(struct.unpack_from('<Q', pread(par, 0x20), 0x10)[0]),
                page_cstr(struct.unpack_from('<Q', pread(par, 0x20), 0x18)[0]))
    except OSError:
        return None

brakes = 0x7facc1c23b80
fields_p = struct.unpack_from('<Q', pread(brakes, 0x110), 0x80)[0]
fi = pread(fields_p, 32)
tp = struct.unpack_from('<Q', fi, 8)[0]
raw = pread(tp, 16)
data = struct.unpack_from('<Q', raw, 0)[0]
tenum = (struct.unpack_from('<I', raw, 8)[0] >> 16) & 0xFF
print(f'Brakes._type kind={tenum} data={data:#x} odd={data & 1}')
if data & 1:
    print('  low bits:', bin(data & 7))
    for shift in (1, 2, 3, 4):
        idx = data >> shift
        print(f'  data>>{shift} = {idx:#x}')
else:
    print('  name:', name_of_class(data), ' parent:', parent_of_class(data))
    # fields do tipo (value__?)
    try:
        pf = struct.unpack_from('<Q', pread(data, 0x110), 0x80)[0]
        fi0 = pread(pf, 32)
        vn = struct.unpack_from('<Q', fi0, 0)[0]
        vo = struct.unpack_from('<i', fi0, 0x18)[0]
        print(f'  field[0]={page_cstr(vn)} off={vo}')
    except OSError:
        pass
