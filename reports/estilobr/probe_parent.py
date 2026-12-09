#!/usr/bin/env python3
# probe_parent.py <pid> — cadeia de heranca de EngineSpecs e fields dos ancestrais
import os, struct, re, sys

pid = int(sys.argv[1]) if len(sys.argv) > 1 else 27831
fd = os.open(f'/proc/{pid}/mem', os.O_RDWR)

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
    if z <= 0:
        return None
    try:
        s = out[:z].decode('ascii')
    except UnicodeDecodeError:
        return None
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.|]*', s) else None

def fields_of(k):
    out = []
    fp = struct.unpack_from('<Q', pread(k, 0x110), 0x80)[0]
    if not fp or fp < 0x1000:
        return out
    for i in range(300):
        fi = pread(fp + i * 32, 32)
        par = struct.unpack_from('<Q', fi, 0x10)[0]
        if par != k:
            break
        nm = struct.unpack_from('<Q', fi, 0)[0]
        off = struct.unpack_from('<i', fi, 0x18)[0]
        name = page_cstr(nm) if nm else None
        if not name:
            break
        out.append((off, name))
    return out

ENGINE_SPECS = 0x7f59c1d6a400
k = ENGINE_SPECS
for depth in range(5):
    try:
        rec = pread(k, 0x110)
    except OSError:
        print(f'{k:#x}: ilegivel')
        break
    name_p = struct.unpack_from('<Q', rec, 0x10)[0]
    ns_p = struct.unpack_from('<Q', rec, 0x18)[0]
    name = page_cstr(name_p) if name_p else '?'
    ns = page_cstr(ns_p) if ns_p else '?'
    print(f'[{depth}] {ns}.{name} @ {k:#x}')
    fs = fields_of(k)
    for off, fn in fs:
        print(f'      +{off:#06x} {fn}')
    if not fs:
        print('      (sem fields declarados)')
    par = struct.unpack_from('<Q', rec, 0x58)[0]
    if not par or par == k:
        break
    k = par
