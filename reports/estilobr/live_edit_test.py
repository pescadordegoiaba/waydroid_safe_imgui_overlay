#!/usr/bin/env python3
# live_edit_test.py <pid> — teste de edicao REAL com observacao de efeito.
# Usa Roxforge.UI.FPSDisplay (campo int exibido na tela se o overlay de FPS ativo)
# ou cai para roundtrip com delta+restore. Nunca deixa valor alterado no fim.
import os, re, struct, sys

pid = int(sys.argv[1])
fd = os.open(f'/proc/{pid}/mem', os.O_RDWR)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

# carrega dump
classes = {}
cur = None
with open('roxforge_dump.tsv') as f:
    for line in f:
        line = line.rstrip('\n')
        if line.startswith('C\t'):
            _, addr, ns, name, _p = line.split('\t', 4)
            cur = {'addr': int(addr, 16), 'name': name, 'fields': []}
            classes[f'{ns}.{name}'] = cur
        elif line.startswith('F\t'):
            _, off, fname, ftype, fedit, fstatic = line.split('\t', 5)
            cur['fields'].append({'offset': int(off), 'name': fname, 'type': ftype,
                                  'edit': fedit, 'static': fstatic == '1'})

import numpy as np

def scan(klass, limit=32):
    hits = []
    with open(f'/proc/{pid}/maps') as f:
        for line in f:
            m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
            if m:
                s, e = int(m.group(1), 16), int(m.group(2), 16)
                if 0x1000 <= e - s <= (1 << 30):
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
                            if 0x1000 < m2 < (1 << 47):
                                nm = struct.unpack_from('<Q', pread(m2, 24), 0x10)[0]
                                t = pread(nm, 8).split(b'\0')[0]
                                if t and re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_.]*', t):
                                    continue
                        except OSError:
                            continue
                        hits.append(p)
                        if len(hits) >= limit:
                            break
    return hits

# escolhe: classe com instancia viva + campo int32 editavel
cands = ['Roxforge.UI.FPSDisplay', 'Roxforge.UI.IntDisplay', 'Roxforge.UI.GearText',
         'Roxforge.EstiloBR.Vehicles.RaceStats']
done = False
for cn in cands:
    c = classes.get(cn)
    if not c:
        continue
    insts = scan(c['addr'], 8)
    if not insts:
        print(f'{cn}: 0 instancias, pulando')
        continue
    for fl in c['fields']:
        if fl['edit'] != 'int32' or fl['static']:
            continue
        a = insts[0] + fl['offset']
        try:
            old = struct.unpack('<i', pread(a, 4))[0]
        except OSError:
            continue
        if old == 0:
            continue
        # MUDA +1, ve se persiste 200ms, restaura
        newv = (old + 1) & 0x7FFFFFFF
        os.pwrite(fd, struct.pack('<i', newv), a)
        import time
        time.sleep(0.2)
        now = struct.unpack('<i', pread(a, 4))[0]
        os.pwrite(fd, struct.pack('<i', old), a)
        after = struct.unpack('<i', pread(a, 4))[0]
        stable = now == newv       # escreveu e o jogo nao sobrescreveu imediatamente
        restored = after == old
        print(f'{cn}.{fl["name"]} @+{fl["offset"]:#x}: {old} -> {newv} '
              f'(persistiu={stable}) restaurado={restored}')
        done = True
        break
    if done:
        break
if not done:
    print('nenhum alvo int32 com instancia viva — roda com o jogo numa corrida')
