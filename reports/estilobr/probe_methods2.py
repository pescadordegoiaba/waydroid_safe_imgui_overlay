#!/usr/bin/env python3
# probe_methods2.py — layout v31: name@+0x18, klass@+0x20, methodptr@+0x00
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

def dump_methods(klass_addr, label, maxn=40):
    rec = pread(klass_addr, 0x120)
    methods_p = struct.unpack_from('<Q', rec, 0x98)[0]
    print(f'--- {label}: methods@{methods_p:#x}')
    out = []
    if not methods_p:
        return out
    for i in range(maxn):
        try:
            maddr = struct.unpack_from('<Q', pread(methods_p + i * 8, 8), 0)[0]
            if not (0x1000 < maddr < (1 << 47)):
                break
            mi = pread(maddr, 0x40)
            nmv = struct.unpack_from('<Q', mi, 0x18)[0]
            nm = page_cstr(nmv) if nmv else None
            kl = struct.unpack_from('<Q', mi, 0x20)[0]
            mp = struct.unpack_from('<Q', mi, 0x00)[0]
            if not nm:
                break
            if kl != klass_addr and kl != maddr:
                # metodo herdado ou proximo — para no primeiro estranho
                break
            out.append((nm, mp))
            if i < 8:
                print(f'  [{i}] {nm} code={mp:#x}')
        except (OSError, struct.error):
            break
    print(f'  total: {len(out)}')
    return out

def dump_props(klass_addr, label, strides=(32, 24, 16, 40), maxn=20):
    rec = pread(klass_addr, 0x120)
    props_p = struct.unpack_from('<Q', rec, 0x90)[0]
    print(f'--- {label}: properties@{props_p:#x}')
    if not props_p:
        return
    for stride in strides:
        names = []
        for i in range(maxn):
            try:
                ent = pread(props_p + i * stride, stride + 8)
            except OSError:
                break
            got = None
            for off in range(0, 24, 8):
                v = struct.unpack_from('<Q', ent, off)[0]
                if 0x1000 < v < (1 << 47):
                    s = page_cstr(v)
                    if s:
                        got = (off, s)
                        break
            if not got:
                break
            names.append(got)
        if len(names) >= 2:
            print(f'  stride {stride}: {names[:5]}')

dump_methods(0x7facc1c37bf0, 'Engine')
dump_methods(0x7facc1e1ba40, 'Item')
dump_props(0x7facc1c37bf0, 'Engine')
