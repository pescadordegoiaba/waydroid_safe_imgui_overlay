#!/usr/bin/env python3
# probe_methods.py — descobre layout MethodInfo/PropertyInfo no processo vivo
import os, struct, re

pid = 49016
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

def page_cstr(a, n=64):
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
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.<>]*', s) else None

ENGINE = 0x7facc1c37bf0
rec = pread(ENGINE, 0x120)
methods_p = struct.unpack_from('<Q', rec, 0x98)[0]
props_p = struct.unpack_from('<Q', rec, 0x90)[0]
print(f'Engine: methods@{methods_p:#x} properties@{props_p:#x}')

# MethodInfo raw
if methods_p:
    mi = pread(struct.unpack_from('<Q', pread(methods_p, 8), 0)[0], 0x40)
    print('MethodInfo[0] raw:')
    for i in range(0, 0x40, 16):
        a, b = struct.unpack_from('<2Q', mi, i)
        print(f'  +{i:#04x}: {a:016x} {b:016x}')
    # nome em +0x10?
    for off in (0x10, 0x08, 0x18):
        v = struct.unpack_from('<Q', mi, off)[0]
        s = page_cstr(v) if v else None
        if s:
            print(f'  name @+{off:#x}: {s}')

# PropertyInfo raw
if props_p:
    pi = pread(struct.unpack_from('<Q', pread(props_p, 8), 0)[0], 0x30)
    print('PropertyInfo[0] raw:')
    for i in range(0, 0x30, 16):
        a, b = struct.unpack_from('<2Q', pi, i)
        print(f'  +{i:#04x}: {a:016x} {b:016x}')
    for off in (0x00, 0x08):
        v = struct.unpack_from('<Q', pi, off)[0]
        s = page_cstr(v) if v else None
        if s:
            print(f'  name @+{off:#x}: {s}')

# quantos methods? anda o array MethodInfo** ate nome invalido
n = 0
if methods_p:
    for i in range(80):
        try:
            maddr = struct.unpack_from('<Q', pread(methods_p + i * 8, 8), 0)[0]
            if not maddr or maddr <= 0x1000 or maddr > (1 << 47):
                break
            mi = pread(maddr, 0x40)
            nm = struct.unpack_from('<Q', mi, 0x10)[0]
            s = page_cstr(nm) if nm else None
            if not s:
                break
            mp = struct.unpack_from('<Q', mi, 0)[0]
            if i < 6:
                print(f'  method[{i}] {s} ptr={mp:#x}')
            n += 1
        except (OSError, struct.error):
            break
    print(f'total methods: {n}')
