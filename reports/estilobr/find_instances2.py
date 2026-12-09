#!/usr/bin/env python3
# find_instances2.py <pid> <classe: addr_hex ou "ns|Nome"> [validar_string_field]
# Acha instancias REAIS: obj[+0]==klass e obj[+8] nao e class-ptr da mesma tabela
# (valida seguindo o primeiro field string se existir no dump).
import os, re, struct, sys, numpy as np

pid = int(sys.argv[1])
target = sys.argv[2]          # "0x..." ou "Roxforge.Inventory|Item"
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError('range')
    return os.pread(fd, n, a)

def cstr(a, n=80):
    try:
        out = b''
        remaining = n
        addr = a
        while remaining > 0:
            # nao cruza fronteira de pagina (evita pread falhar inteiro)
            page_room = 0x1000 - (addr & 0xFFF)
            sz = min(remaining, page_room)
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
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.<>`/|]*', s) else None

def u64(a):
    return struct.unpack_from('<Q', pread(a, 8), 0)[0]

def klass_name(k):
    try:
        np_ = struct.unpack_from('<Q', pread(k, 0x20), 0x10)[0]
        return cstr(np_)
    except OSError:
        return None

# resolve klass addr
if target.startswith('0x'):
    klass = int(target, 16)
else:
    klass = 0
    with open('roxforge_records.txt') as f:
        for line in f:
            m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line.strip())
            if m and m.group(2) + '|' + m.group(3) == target:
                klass = int(m.group(1), 16)
                break
    if not klass:
        print('classe nao encontrada em roxforge_records.txt')
        sys.exit(1)
print(f'klass = {klass:#x} ({klass_name(klass)})')

# primeiro field string do dump (para validacao) — usa roxforge_dump.tsv
str_field_off = None
with open('roxforge_dump.tsv') as f:
    cur = ''
    for line in f:
        if line.startswith('C\t'):
            cur = line.split('\t')[3]
        elif line.startswith('F\t') and cur == target.split('|')[-1] if False else False:
            pass
# mais simples: le fields direto da classe
fields_p = u64(klass + 0x80)
str_off = None
if fields_p:
    for i in range(50):
        try:
            fi = pread(fields_p + i * 32, 32)
        except OSError:
            break
        par = struct.unpack_from('<Q', fi, 0x10)[0]
        if par != klass:
            break
        off = struct.unpack_from('<i', fi, 0x18)[0]
        tp = struct.unpack_from('<Q', fi, 8)[0]
        if tp:
            tenum = (struct.unpack_from('<I', pread(tp, 16), 8)[0] >> 16) & 0xFF
            if tenum == 14 and off >= 0x18:   # STRING
                str_off = off
                break
print(f'campo string para validacao: +{str_off:#x}' if str_off else 'sem campo string; valida por sanity')

# String klass: acha na heap um objeto cujo [0]=string_klass e length 1..64
# primeiro: descobre string_klass lendo o primeiro String* valido em qualquer instancia
def looks_like_string(sp):
    if not sp or sp <= (1 << 16) or sp > (1 << 47):
        return None
    try:
        raw = pread(sp, 0x80)
    except OSError:
        return None
    ln = struct.unpack_from('<i', raw, 0x10)[0]
    if not (0 < ln < 128):
        return None
    # primeiro char UTF-16 deve ser imprimivel e segundo byte do par == 0 (latin-1 chars)
    c0 = struct.unpack_from('<H', raw, 0x14)[0]
    if not (0x20 <= c0 < 0x7F or c0 in (0xE3, 0xE9, 0xF3, 0xE7, 0xE1, 0xED, 0xFA, 0xC3, 0xC2, 0xD3)):
        return None
    try:
        s = raw[0x14:0x14 + ln * 2].decode('utf-16-le')
    except UnicodeDecodeError:
        return None
    if not all(0x20 <= ord(ch) < 0x180 for ch in s):
        return None
    return s

# varre regioes procurando u64==klass (candidato a objeto)
regs = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
        if m:
            s, e = int(m.group(1), 16), int(m.group(2), 16)
            if 0x1000 <= e - s <= (1 << 27):
                regs.append((s, e))

insts = []
for s, e in regs:
    try:
        buf = os.pread(fd, e - s, s)
    except OSError:
        continue
    n = len(buf) // 8
    arr = np.frombuffer(buf[:n * 8], dtype='<u8')
    idx = np.nonzero(arr == np.uint64(klass))[0]
    for i in idx:
        p = s + i * 8
        try:
            hdr = pread(p, 0x60)
        except OSError:
            continue
        # objeto real: [0]=klass, [1]=monitor (nao e ponteiro de classe da tabela
        # de usages -> a tabela tem ponteiros de classes CONSECUTIVOS; exclui se
        # [1] tambem resolve como klass valido de outra classe)
        m2 = struct.unpack_from('<Q', hdr, 8)[0]
        if m2 and cstr(m2 + 0x10):
            continue  # [1] e class ptr -> tabela de usages, nao objeto
        if str_off is not None:
            sp = struct.unpack_from('<Q', hdr, str_off)[0]
            txt = looks_like_string(sp)
            if txt is None:
                continue
            insts.append((p, txt))
        else:
            insts.append((p, None))
    if len(insts) >= 30:
        break

print(f'instancias REAIS: {len(insts)}')
for p, txt in insts[:10]:
    if txt is None:
        print(f'  {p:#x}')
    else:
        print(f'  {p:#x}  name={txt!r}')
with open('instances_last.txt', 'w') as f:
    for p, txt in insts:
        f.write(f'{p:#x}\t{txt or ""}\n')
print('gravado instances_last.txt')
