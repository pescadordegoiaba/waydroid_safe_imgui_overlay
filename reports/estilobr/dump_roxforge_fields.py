#!/usr/bin/env python3
# dump_roxforge_fields.py <pid> [classe-alvo]
# Le Il2CppClass padrao v29+: fields ptr +0x80, field_count (uint16, calibrar posicao),
# FieldInfo stride 32: name +0x00, type +0x08, parent +0x10, offset +0x18, token +0x1C.
import sys, re, struct, json

pid = int(sys.argv[1])
target = sys.argv[2] if len(sys.argv) > 2 else None
mem_fd = None

def pread(addr, size):
    import os
    global mem_fd
    if mem_fd is None:
        mem_fd = __import__('os').open(f'/proc/{pid}/mem', os.O_RDONLY)
    if addr <= 0 or addr > (1 << 47):
        raise OSError('addr fora do range')
    return __import__('os').pread(mem_fd, size, addr)

def cstr(addr, maxlen=80):
    try:
        chunk = pread(addr, maxlen + 1)
    except OSError:
        return None
    z = chunk.find(b'\0')
    if z <= 0:
        return None
    try:
        s = chunk[:z].decode('ascii')
    except UnicodeDecodeError:
        return None
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.<>`\[\]/]*', s) else None

def hexdump(addr, size):
    d = pread(addr, size)
    for i in range(0, len(d), 16):
        v0, v1 = struct.unpack_from('<2Q', d, i)
        print(f'  +{i:#05x}: {v0:016x} {v1:016x}')

def dump_record(addr, name):
    rec = pread(addr, 0x120)
    print(f'=== {name} @ {addr:#x} (0x120 bytes) ===')
    hexdump(addr, 0x120)

# carrega records
records = []
with open('roxforge_records.txt') as f:
    for line in f:
        line = line.strip().replace('\\t', '\t')
        m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line)
        if m:
            records.append((int(m.group(1), 16), m.group(2), m.group(3)))
print(f'records: {len(records)}')

# se classe-alvo: so mostra o dump cru dela
if target:
    for p, ns, name in records:
        if ns == target.split('|')[0] and name == target.split('|')[1]:
            dump_record(p, f'{ns}|{name}')
            break
    sys.exit(0)

# calibracao: para 20 classes, tenta offsets de field_count no tail
# e valida lendo FieldInfo[0].name
FIELD_COUNT_OFFSETS = [0xF8, 0xFA, 0xFC, 0xFE, 0x100, 0x102, 0x104, 0xE8, 0xEA, 0xEC, 0xEE, 0xF0, 0xF2, 0xF4, 0xF6]
best = {}
sample = records[:20]
for fc_off in FIELD_COUNT_OFFSETS:
    ok = 0
    total = 0
    for p, ns, name in sample:
        try:
            rec = pread(p, 0x110)
            fields_p = struct.unpack_from('<Q', rec, 0x80)[0]
            fc = struct.unpack_from('<H', rec, fc_off)[0]
            if fields_p == 0 or fc == 0 or fc > 300:
                continue
            total += 1
            fi0 = pread(fields_p, 32)
            fname = struct.unpack_from('<Q', fi0, 0)[0]
            foff = struct.unpack_from('<i', fi0, 0x18)[0]
            if cstr(fname) and 0 <= foff < 0x10000:
                ok += 1
        except OSError:
            continue
    best[fc_off] = (ok, total)
    print(f'field_count@{fc_off:#x}: {ok}/{total} FieldInfo[0] validos')
