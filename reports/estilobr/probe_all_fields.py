#!/usr/bin/env python3
# probe_all_fields.py <pid> — enumera TODAS as classes validas e procura os
# campos de motor (volume/cylinders/torque/power/size/weight)
import os, re, struct, sys
import numpy as np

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
    if z <= 0:
        return None
    try:
        s = out[:z].decode('ascii')
    except UnicodeDecodeError:
        return None
    return s

TARGETS = re.compile(r'(?i)volume|cylinder|displacement|torque|power|weight|tyre|tire|turbo')

# 1) todas as classes (self-ptr) — reusa a assinatura do probe_roxforge
candidates = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
        if not m:
            continue
        s, e = int(m.group(1), 16), int(m.group(2), 16)
        if e - s > (1 << 30):
            continue
        try:
            buf = os.pread(fd, e - s, s)
        except OSError:
            continue
        n = len(buf) // 8
        arr = np.frombuffer(buf[:n * 8], dtype='<u8')
        idx = np.nonzero(arr == (np.uint64(s) + np.arange(n, dtype=np.uint64) * 8 - np.uint64(0x78)))[0]
        for i in idx:
            candidates.append(s + i * 8 - 0x78)
        del arr

print(f'candidatos: {len(candidates)}', flush=True)

records = []
seen = set()
NAME_OK = re.compile(r'[A-Za-z_][A-Za-z0-9_]*$')
for p in candidates:
    if p in seen:
        continue
    seen.add(p)
    try:
        rec = pread(p, 0x110)
    except OSError:
        continue
    name_p, ns_p = struct.unpack_from('<QQ', rec, 0x10)
    name = page_cstr(name_p) if name_p else None
    ns = page_cstr(ns_p) if ns_p else None
    if not name or not NAME_OK.fullmatch(name):
        continue
    if not ns or not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.]*', ns):
        continue
    records.append((p, ns, name))

print(f'classes validas: {len(records)}', flush=True)
with open('all_records.txt', 'w') as f:
    for p, ns, name in sorted(records, key=lambda r: (r[1], r[2])):
        f.write('%#x\t%s\t%s\n' % (p, ns, name))

# 2) procura os campos-alvo
found = {}
for p, ns, name in records:
    try:
        fp = struct.unpack_from('<Q', pread(p, 0x110), 0x80)[0]
    except OSError:
        continue
    if not fp or fp < 0x1000:
        continue
    for i in range(200):
        try:
            fi = pread(fp + i * 32, 32)
        except OSError:
            break
        par = struct.unpack_from('<Q', fi, 0x10)[0]
        if par != p:
            break
        nm = struct.unpack_from('<Q', fi, 0)[0]
        off = struct.unpack_from('<i', fi, 0x18)[0]
        fname = page_cstr(nm) if nm else None
        if not fname:
            break
        if TARGETS.search(fname):
            found.setdefault(f'{ns}.{name}', []).append((off, fname))

for cls, fl in sorted(found.items()):
    print(f'== {cls}: ' + ', '.join(f'{fn}@{off:#x}' for off, fn in fl[:10]))
with open('fields_motor.txt', 'w') as f:
    for cls, fl in sorted(found.items()):
        f.write(cls + '\n')
        for off, fn in fl:
            f.write(f'  {off:#x} {fn}\n')
