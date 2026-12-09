#!/usr/bin/env python3
# acceptance.py <pid> — CRITERIOS DE ACEITACAO do Libtool_RE no match_hub
# T1 dump parse: classes/fields/edits
# T2 scanner: replicado do C++ (klass header + monitor sanity)
# T3 leitura/gravacao de campo com restore (seguro)
# T4 string in-place round-trip
# T5 statics resolviveis
# T6 jogo vivo sem crash
import os, re, struct, sys, json

pid = int(sys.argv[1])
fd = os.open(f'/proc/{pid}/mem', os.O_RDWR)
ok = lambda b: 'PASS' if b else 'FAIL'
results = []

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

# T1: dump
classes = {}
cur = None
with open('roxforge_dump.tsv') as f:
    for line in f:
        line = line.rstrip('\n')
        if line.startswith('C\t'):
            _, addr, ns, name, parent = line.split('\t', 4)
            cur = {'addr': int(addr, 16), 'ns': ns, 'name': name, 'fields': []}
            classes[f'{ns}.{name}'] = cur
        elif line.startswith('F\t'):
            _, off, fname, ftype, fedit, fstatic = line.split('\t', 5)
            cur['fields'].append({'offset': int(off), 'name': fname, 'type': ftype,
                                  'edit': fedit, 'static': fstatic == '1'})
n_edit = sum(1 for c in classes.values() for fl in c['fields'] if fl['edit'] != 'ref')
t1 = len(classes) == 497 and n_edit > 200
results.append(('T1 dump parse', t1, f'{len(classes)} classes, {n_edit} editaveis'))

# T2: scanner replica (Heartbeat deve achar >= 1 instancia real)
def scan(klass, limit=512):
    regs = []
    with open(f'/proc/{pid}/maps') as f:
        for line in f:
            m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
            if m:
                s, e = int(m.group(1), 16), int(m.group(2), 16)
                if 0x1000 <= e - s <= (1 << 30):
                    regs.append((s, e))
    import numpy as np
    hits = []
    for s, e in regs:
        try:
            buf = os.pread(fd, e - s, s)
        except OSError:
            continue
        n = len(buf) // 8
        arr = np.frombuffer(buf[:n * 8], dtype='<u8')
        for i in np.nonzero(arr == np.uint64(klass))[0]:
            p = s + i * 8
            try:
                m2 = struct.unpack_from('<Q', pread(p, 16), 8)[0]
            except OSError:
                continue
            if m2 > 0x1000 and m2 < (1 << 47):
                try:
                    nm = struct.unpack_from('<Q', pread(m2, 24), 0x10)[0]
                    c = pread(nm, 8)
                    t = c.split(b'\0')[0]
                    if t and re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_.]*', t):
                        continue
                except OSError:
                    pass
            hits.append(p)
            if len(hits) >= limit:
                break
        if len(hits) >= limit:
            break
    return hits

hb = classes.get('Roxforge.EstiloBR.Authentication.Heartbeat')
insts = scan(hb['addr']) if hb else []
t2 = len(insts) >= 1
results.append(('T2 scanner instancias', t2, f'Heartbeat: {len(insts)}'))

# T3: leitura+gravacao segura em field de Heartbeat (escreve o MESMO valor:
# round-trip sem mudar nada no jogo).
target_inst = insts[0] if insts else None
t3 = False
t3_info = 'sem instancia'
if target_inst:
    for fl in hb['fields']:
        if fl['static'] or fl['edit'] not in ('float', 'int32', 'bool', 'uint8'):
            continue
        size = {'float': 4, 'int32': 4, 'bool': 1, 'uint8': 1}[fl['edit']]
        a = target_inst + fl['offset']
        try:
            old = pread(a, size)
        except OSError:
            continue
        if old == b'\x00' * size:
            continue  # skip zeros (nao valida)
        os.pwrite(fd, old, a)
        chk = pread(a, size)
        t3 = chk == old
        t3_info = f'{fl["name"]} [{fl["edit"]}] @+{fl["offset"]:#x} roundtrip={t3}'
        break
results.append(('T3 gravacao roundtrip', t3, t3_info))

# T4: string in-place — UM passe de memoria sobre todas as classes com campo string
t4 = False
t4_info = 'sem string legivel'
str_targets = [(c['addr'], c['name'], fl['offset'], fl['name'])
               for c in classes.values() for fl in c['fields']
               if fl['edit'] == 'string' and not fl['static']]
import numpy as np
klass_set = {a: (nm, off, fn) for a, nm, off, fn in str_targets}
regs = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
        if m:
            s, e = int(m.group(1), 16), int(m.group(2), 16)
            if 0x1000 <= e - s <= (1 << 30):
                regs.append((s, e))
for s, e in regs:
    try:
        buf = os.pread(fd, e - s, s)
    except OSError:
        continue
    n = len(buf) // 8
    arr = np.frombuffer(buf[:n * 8], dtype='<u8')
    # verifica cada klass candidato de forma barata: intersecao de valores unicos
    vals = np.unique(arr)
    for kaddr in klass_set:
        if np.searchsorted(vals, np.uint64(kaddr)) < len(vals) and vals[
                np.searchsorted(vals, np.uint64(kaddr))] == np.uint64(kaddr):
            nm, soff, fname = klass_set[kaddr]
            idx = np.nonzero(arr == np.uint64(kaddr))[0]
            for i in idx[:5]:
                p = s + i * 8
                try:
                    m2 = struct.unpack_from('<Q', pread(p, 16), 8)[0]
                    if 0x1000 < m2 < (1 << 47):
                        nmv = struct.unpack_from('<Q', pread(m2, 24), 0x10)[0]
                        t = pread(nmv, 8).split(b'\0')[0]
                        if t and re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_.]*', t):
                            continue
                    sp = struct.unpack_from('<Q', pread(p + soff, 8), 0)[0]
                    if not (0x1000 < sp < (1 << 47)):
                        continue
                    raw = pread(sp, 0x60)
                    ln = struct.unpack_from('<i', raw, 0x10)[0]
                    if not (1 < ln < 60):
                        continue
                    old = raw[0x14:0x14 + ln * 2]
                    os.pwrite(fd, old, sp + 0x14)
                    chk = pread(sp, 0x14 + len(old))[0x14:]
                    t4 = chk == old
                    txt = old.decode('utf-16-le', errors='replace')[:30]
                    t4_info = f'{nm}.{fname}={txt!r} len={ln}'
                except OSError:
                    continue
            if t4:
                break
    if t4:
        break
results.append(('T4 string in-place', t4, t4_info))

# T5: statics
n_static = 0
for c in classes.values():
    try:
        sfp = struct.unpack_from('<Q', pread(c['addr'], 0xC0), 0xB8)[0]
        if 0x1000 < sfp < (1 << 47):
            n_static += 1
    except OSError:
        pass
t5 = n_static > 0
results.append(('T5 statics resolviveis', t5, f'{n_static} classes com static_fields'))

# T6: jogo vivo
try:
    os.kill(pid, 0)
    alive = True
except OSError:
    alive = False
results.append(('T6 processo vivo', alive, f'pid={pid}'))

print()
allok = True
for name, okb, info in results:
    print(f'{ok(okb)}  {name}: {info}')
    allok &= okb
print()
print('VEREDICTO:', 'APROVADO' if allok else 'FALHAS PRESENTES')
sys.exit(0 if allok else 1)
