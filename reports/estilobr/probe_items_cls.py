#!/usr/bin/env python3
# probe_items_cls.py <pid> — fields completos das classes de itens + pai
import os, struct, sys

pid = int(sys.argv[1])
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

def page_cstr(a, n=96):
    if a <= 0 or a > (1 << 47):
        return None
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
    return (out[:z].decode('ascii') if z > 0 else None) if z != 0 else None

def fields_of(k):
    out = []
    fp = struct.unpack_from('<Q', pread(k, 0x110), 0x80)[0]
    if not fp or fp < 0x1000:
        return out
    for i in range(200):
        fi = pread(fp + i * 32, 32)
        par = struct.unpack_from('<Q', fi, 0x10)[0]
        if par != k:
            break
        nm = struct.unpack_from('<Q', fi, 0)[0]
        off = struct.unpack_from('<i', fi, 0x18)[0]
        n = page_cstr(nm) if nm else None
        if not n:
            break
        out.append((off, n))
    return out

TARGETS = [('Motor', 0x7f59c211aec0), ('MotorItem', 0x7f59c1dd0640),
           ('TurboItem', 0x7f59c1ebb4c0), ('TireItem', 0x7f59c20d5520),
           ('PerformanceItem', 0x7f59c1c84640)]
for cls, k in TARGETS:
    fs = fields_of(k)
    print(f'== {cls} @ {k:#x} ({len(fs)} fields)')
    for off, fn in fs:
        print(f'   +{off:#06x} {fn}')
    par = struct.unpack_from('<Q', pread(k, 0x110), 0x58)[0]
    depth = 0
    while par > 0x1000 and par != k and depth < 4:
        try:
            np_ = struct.unpack_from('<Q', pread(par, 0x20), 0x10)[0]
            nsp = struct.unpack_from('<Q', pread(par, 0x20), 0x18)[0]
            pfs = fields_of(par)
            print(f'   herda: {page_cstr(nsp)}.{page_cstr(np_)} ({len(pfs)} fields)')
            for off, fn in pfs:
                print(f'      +{off:#06x} {fn}')
            par = struct.unpack_from('<Q', pread(par, 0x110), 0x58)[0]
        except OSError:
            break
        depth += 1
