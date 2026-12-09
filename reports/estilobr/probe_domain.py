#!/usr/bin/env python3
# probe_domain.py — acha Il2CppDomain e valida assemblies→images→classes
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
    return s

# .bss anon logo apos o rw da view traduzida: s_GlobalMetadata @ 0x40002bab94f8
GM_ADDR = 0x40002bab94f8
try:
    val = struct.unpack_from('<Q', pread(GM_ADDR, 8), 0)[0]
    print(f's_GlobalMetadata @{GM_ADDR:#x} = {val:#x}')
except OSError as e:
    print(f's_GlobalMetadata ilegivel: {e}')

# varre .bss ao redor (±128KB) por candidatos a domain
lo = GM_ADDR - 0x20000
region_ok = []
for delta in range(0, 0x40000, 8):
    a = lo + delta
    try:
        v = struct.unpack_from('<Q', pread(a, 8), 0)[0]
    except OSError:
        continue
    if not (0x7f0000000000 < v < 0x800000000000):
        continue
    # valida: v+0x18 = GPtrArray {pdata, len}
    try:
        ga = struct.unpack_from('<Q', pread(v + 0x18, 8), 0)[0]
        if not (0x7f0000000000 < ga < 0x800000000000):
            continue
        pdata, ln = struct.unpack_from('<QQ', pread(ga, 16), 0)
        if ln <= 0 or ln > 200 or not (0x7f0000000000 < pdata < 0x800000000000):
            continue
        asm0 = struct.unpack_from('<Q', pread(pdata, 8), 0)[0]
        img = struct.unpack_from('<Q', pread(asm0, 8), 0)[0]
        nm = page_cstr(img)
        if nm and nm.endswith('.dll'):
            print(f'DOMAIN candidato @ rva {a-base:#x} (host {a:#x}): assemblies={ln} img0={nm}')
            region_ok.append(a)
    except OSError:
        continue
    if len(region_ok) >= 3:
        break

# para o melhor candidato: lista assemblies e imagens
if region_ok:
    d = region_ok[0]
    ga = struct.unpack_from('<Q', pread(d + 0x18, 8), 0)[0]
    pdata, ln = struct.unpack_from('<QQ', pread(ga, 16), 0)
    print(f'\nassemblies: {ln}')
    for i in range(min(ln, 12)):
        asm = struct.unpack_from('<Q', pread(pdata + i * 8, 8), 0)[0]
        img = struct.unpack_from('<Q', pread(asm, 8), 0)[0]
        nm = page_cstr(img)
        # image raw para achar typeDefinitions
        raw = pread(img, 0x80)
        print(f'  [{i}] {nm}')
        if i == 0:
            print('  image raw:')
            for o in range(0, 0x60, 16):
                a, b = struct.unpack_from('<2Q', raw, o)
                print(f'    +{o:#04x}: {a:016x} {b:016x}')
