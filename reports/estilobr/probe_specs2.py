#!/usr/bin/env python3
# probe_specs2.py <pid> — EngineSpecs sem terminador + instancias reais dele
import os, struct, re, sys
import numpy as np

pid = int(sys.argv[1])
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
    return s

ES = 0x7f59c1d6a400
rec = pread(ES, 0x110)
fields_p = struct.unpack_from('<Q', rec, 0x80)[0]
print(f'EngineSpecs fields array @ {fields_p:#x}')
# raw: primeiras 12 entradas SEM terminador parent==klass
for i in range(12):
    try:
        fi = pread(fields_p + i * 32, 32)
    except OSError:
        break
    nm = struct.unpack_from('<Q', fi, 0)[0]
    tp = struct.unpack_from('<Q', fi, 8)[0]
    par = struct.unpack_from('<Q', fi, 0x10)[0]
    off = struct.unpack_from('<i', fi, 0x18)[0]
    name = page_cstr(nm) if nm else None
    pname = None
    if par > 0x1000:
        try:
            pname = page_cstr(struct.unpack_from('<Q', pread(par, 0x20), 0x10)[0])
        except OSError:
            pass
    print(f'  [{i}] name={name!r} off={off:#x} parent={pname}')

# procura subclasses de EngineSpecs? varre self-ptr classes cujo parent == ES
# (rapido: usa roxforge_records? records so tem Roxforge; subclass pode nao ser Roxforge)
# procura instancias de EngineSpecs e ve o layout
insts = []
with open(f'/proc/{pid}/maps') as f:
    regs = []
    for line in f:
        m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
        if m:
            s, e = int(m.group(1), 16), int(m.group(2), 16)
            if 0x1000 <= e - s <= (1 << 27):
                regs.append((s, e))
for s, e in regs:
    try:
        buf = os.pread(fd, e - s, s)
    except OSError:
        continue
    n = len(buf) // 8
    arr = np.frombuffer(buf[:n * 8], dtype='<u8')
    for i in np.nonzero(arr == np.uint64(ES))[0]:
        p = s + i * 8
        try:
            m2 = struct.unpack_from('<Q', pread(p, 16), 8)[0]
        except OSError:
            continue
        if m2 != 0 and not (0x1000 < m2 < (1 << 47)):
            insts.append(p)
        if len(insts) >= 5:
            break
    if len(insts) >= 5:
        break
print(f'instancias EngineSpecs: {len(insts)}')
for p in insts[:3]:
    d = pread(p, 0x60)
    print(f'  {p:#x}: ' + ' '.join(f'{v:012x}' for v in struct.unpack_from('<6Q', d, 0)))
