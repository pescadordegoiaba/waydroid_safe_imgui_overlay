#!/usr/bin/env python3
# probe_roxforge.py <pid>
# Procura Il2Classpec (layout padrao v29+: name +0x10, ns +0x18, klass self-ptr +0x78)
# em todas as regioes rw do processo, valida com strings, filtra ns Roxforge.
import sys, re, struct, numpy as np

pid = int(sys.argv[1])

def read_regions():
    regs = []
    with open(f'/proc/{pid}/maps') as f:
        for line in f:
            m = re.match(r'([0-9a-f]+)-([0-9a-f]+) (rw)', line)
            if m:
                s, e = int(m.group(1), 16), int(m.group(2), 16)
                if e - s <= (1 << 30):
                    regs.append((s, e))
    return regs

mem_fd = None
def pread(addr, size):
    import os
    global mem_fd
    if mem_fd is None:
        mem_fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)
    return os.pread(mem_fd, size, addr)

def cstr_at(addr, maxlen=64):
    try:
        if addr <= 0 or addr > (1 << 47):
            return None
        chunk = pread(addr, maxlen + 1)
    except OSError:
        return None
    z = chunk.find(b'\0')
    if z <= 0:
        return None
    s = chunk[:z]
    try:
        t = s.decode('ascii')
    except UnicodeDecodeError:
        return None
    return t if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.]*', t) else None

NAME_RE = re.compile(r'[A-Za-z_][A-Za-z0-9_]*$')

heap_ranges = []
regs = read_regions()
total = sum(e - s for s, e in regs)
print(f'regions rw: {len(regs)} total {total/1e6:.1f} MB', flush=True)

candidates = []
for (s, e) in regs:
    size = e - s
    try:
        buf = pread(s, size)
    except OSError:
        continue
    if len(buf) < 0x80:
        continue
    n = len(buf) // 8
    arr = np.frombuffer(buf[:n*8], dtype='<u8')
    offs = np.arange(n, dtype=np.uint64) * 8 + np.uint64(s)   # endereco do slot u64[i]
    # klass self-ptr: valor em P+0x78 == P  => slot addr = P+0x78, valor P
    idx = np.nonzero(arr == offs - np.uint64(0x78))[0]
    for i in idx:
        p = int(offs[i]) - 0x78
        if p < s or p + 0x110 > e:
            continue
        candidates.append(p)
    del arr, offs

print(f'candidatos self-ptr klass: {len(candidates)}', flush=True)

valid = 0
classes = []
seen = set()
for p in candidates[:200000]:
    if p in seen:
        continue
    seen.add(p)
    try:
        rec = pread(p, 0x110)
    except OSError:
        continue
    name_p, ns_p = struct.unpack_from('<QQ', rec, 0x10)
    name = cstr_at(name_p) if name_p else None
    ns = cstr_at(ns_p) if ns_p else None
    if not name or not NAME_RE.fullmatch(name):
        continue
    if ns is None or not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.]*', ns):
        continue
    valid += 1
    classes.append((p, ns, name))

print(f'registros validos (name+ns strings): {valid}', flush=True)
rx = [c for c in classes if c[1].startswith('Roxforge')]
print(f'classes Roxforge: {len(rx)}', flush=True)

with open('roxforge_records.txt', 'w') as f:
    f.write('# addr\tns\tname\n')
    for p, ns, name in sorted(rx, key=lambda c: (c[1], c[2])):
        f.write('%#x\t%s\t%s\n' % (p, ns, name))
print('gravado roxforge_records.txt')
