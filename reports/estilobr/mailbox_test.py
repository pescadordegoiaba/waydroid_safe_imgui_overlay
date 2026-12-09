#!/usr/bin/env python3
# mailbox_test.py <host_pid> — roundtrip da mailbox: ping + chamada de metodo real
import os, re, struct, sys, time

pid = int(sys.argv[1])
MEM_MAGIC = 0xEB5BB001
MEMB_OFF = 0x3be0

fd = os.open(f'/proc/{pid}/mem', os.O_RDWR)

def pread(a, n):
    return os.pread(fd, n, a)

def pwrite(a, data):
    return os.pwrite(fd, data, a)

def rd_u32(a):
    return struct.unpack_from('<I', pread(a, 4), 0)[0]

# 1) acha libebbridge nas maps (base = start - fileoff)
base = None
mb = None
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        if 'libebbridge.so' not in line:
            continue
        m = re.match(r'([0-9a-f]+)-([0-9a-f]+) (\S+) (\S+)', line)
        if not m:
            continue
        s, e, perms, off = int(m.group(1), 16), int(m.group(2), 16), m.group(3), int(m.group(4), 16)
        if base is None:
            base = s - off
        if 'w' in perms and s <= base + MEMB_OFF < e:
            try:
                if rd_u32(base + MEMB_OFF) == MEM_MAGIC:
                    mb = base + MEMB_OFF
                    print(f'mailbox @ {mb:#x} (base {base:#x}, magic OK)')
                    break
            except OSError:
                pass

if base is None:
    print('libebbridge.so nao mapeada')
    sys.exit(1)
if mb is None:
    with open(f'/proc/{pid}/maps') as f:
        for line in f:
            if 'libebbridge.so' not in line:
                continue
            m = re.match(r'([0-9a-f]+)-([0-9a-f]+) (\S+) (\S+)', line)
            s, e, perms = int(m.group(1), 16), int(m.group(2), 16), m.group(3)
            if 'w' not in perms or e - s > (1 << 22):
                continue
            try:
                buf = pread(s, e - s)
            except OSError:
                continue
            idx = buf.find(struct.pack('<I', MEM_MAGIC))
            if idx >= 0:
                mb = s + idx
                print(f'mailbox achada por scan @ {mb:#x}')
                break
    if mb is None:
        print('magic nao encontrado nas regioes do bridge')
        sys.exit(1)

# 2) T-MB1: ping com method_ptr=0 -> status esperado EB_ERR_NO_FN (-1)
seq_req = rd_u32(mb + 8)
seq_done = rd_u32(mb + 12)
print(f'estado inicial: seq_req={seq_req} seq_done={seq_done}')
new_req = seq_req + 1
pwrite(mb + 16, struct.pack('<ii', -3, 0))   # status=em voo, ret_kind=VOID
pwrite(mb + 24, struct.pack('<Q', 0))        # method_ptr=0
pwrite(mb + 8, struct.pack('<I', new_req))   # dispara
deadline = time.time() + 2
cur = seq_done
while time.time() < deadline:
    cur = rd_u32(mb + 12)
    if cur == new_req:
        break
    time.sleep(0.01)
status = struct.unpack_from('<i', pread(mb + 16, 4), 0)[0]
print(f'T-MB1 ping: seq_done={cur} status={status} -> ' + ('PASS' if cur == new_req and status == -1 else 'FAIL'))

# 3) T-MB2: chamada REAL — get_Price de Item
target_method = None
klass = None
try:
    cur_cls = None
    for line in open('roxforge_dump.tsv'):
        line = line.rstrip('\n')
        if line.startswith('C\t'):
            klass = int(line.split('\t')[1], 16)
            cur_cls = line.split('\t')[3]
        elif line.startswith('M\t') and cur_cls == 'Item':
            nm, code = line.split('\t')[1:]
            if nm == 'get_Price':
                target_method = (cur_cls, int(code, 16))
                break
except FileNotFoundError:
    pass
print('metodo alvo: %s.get_Price @ %#x' % target_method if target_method else 'sem get_Price no dump')

if target_method:
    import numpy as np
    hits = []
    with open(f'/proc/{pid}/maps') as f:
        for line in f:
            m = re.match(r'([0-9a-f]+)-([0-9a-f]+) rw', line)
            if not m:
                continue
            s, e = int(m.group(1), 16), int(m.group(2), 16)
            if e - s > (1 << 27):
                continue
            try:
                buf = pread(s, e - s)
            except OSError:
                continue
            n = len(buf) // 8
            arr = np.frombuffer(buf[:n * 8], dtype='<u8')
            idx = np.nonzero(arr == np.uint64(klass))[0]
            for i in idx:
                p = s + i * 8
                try:
                    m2 = struct.unpack_from('<Q', pread(p, 16), 8)[0]
                except OSError:
                    continue
                if m2 == 0 or not (0x1000 < m2 < (1 << 47)):
                    hits.append(p)
            if len(hits) >= 8:
                break
    print(f'candidatos instancia: {len(hits)}')
    if hits:
        inst = hits[0]
        req2 = new_req + 1
        pwrite(mb + 16, struct.pack('<ii', -3, 1))   # ret_kind=I32
        pwrite(mb + 24, struct.pack('<QQQQ', target_method[1], inst, 0, 0))
        pwrite(mb + 8, struct.pack('<I', req2))
        deadline = time.time() + 3
        cur = new_req
        while time.time() < deadline:
            cur = rd_u32(mb + 12)
            if cur == req2:
                break
            time.sleep(0.01)
        st = struct.unpack_from('<i', pread(mb + 16, 4), 0)[0]
        ret = struct.unpack_from('<Q', pread(mb + 40, 8), 0)[0]
        i32 = ret & 0xFFFFFFFF
        s32 = i32 - (1 << 32) if i32 >> 31 else i32
        print(f'T-MB2 get_Price(inst={inst:#x}): ok={cur == req2} status={st} ret={ret:#x} (u32={i32}, s32={s32})')
        print('T-MB2: ' + ('PASS (metodo arm64 executado, retorno recebido)' if cur == req2 and st == 0 else 'FAIL'))
else:
    print('T-MB2: pulado (sem get_Price no dump)')
