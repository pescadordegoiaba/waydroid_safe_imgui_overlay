#!/usr/bin/env python3
# mailbox_call2.py <host_pid> <classe> <metodo> [ret_kind]
# Acha instancia viva da classe e chama o metodo via mailbox il2cpp nativa.
import os, re, struct, sys, time
import numpy as np

pid = int(sys.argv[1])
cls_name = sys.argv[2]
method_name = sys.argv[3]
ret_kind = int(sys.argv[4]) if len(sys.argv) > 4 else 1  # 1=i32 2=i64 3=f32 4=f64 5=ptr
MEM_MAGIC = 0xEB5BB001
MEMB_OFF = 0x3be0

fd = os.open(f'/proc/{pid}/mem', os.O_RDWR)

def pread(a, n):
    return os.pread(fd, n, a)

def pwrite(a, d):
    return os.pwrite(fd, d, a)

def rd_u32(a):
    return struct.unpack_from('<I', pread(a, 4), 0)[0]

# mailbox
mb = None
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        if 'libebbridge.so' not in line:
            continue
        m = re.match(r'([0-9a-f]+)-([0-9a-f]+) (\S+) (\S+)', line)
        s, e, perms, off = int(m.group(1), 16), int(m.group(2), 16), m.group(3), int(m.group(4), 16)
        if 'w' in perms and e - s <= (1 << 22):
            try:
                buf = pread(s, e - s)
            except OSError:
                continue
            idx = buf.find(struct.pack('<I', MEM_MAGIC))
            if idx >= 0:
                mb = s + idx
                break
if mb is None:
    print('mailbox nao encontrada')
    sys.exit(1)
print(f'mailbox @ {mb:#x}')

# metodo + klass
klass = None
code = None
cur = None
for line in open('roxforge_dump.tsv'):
    line = line.rstrip('\n')
    if line.startswith('C\t'):
        cur = line.split('\t')[3]
        if cur == cls_name:
            klass = int(line.split('\t')[1], 16)
    elif line.startswith('M\t') and cur == cls_name and line.split('\t')[1] == method_name:
        code = int(line.split('\t')[2], 16)
if klass is None or code is None:
    print(f'classe/metodo nao achado: {cls_name}.{method_name}')
    sys.exit(1)
print(f'{cls_name}.{method_name}: klass={klass:#x} code={code:#x} ret_kind={ret_kind}')

# instancias (klass @ obj+0, monitor sanity: m2 nao pode ser ponteiro de classe)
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
        for i in np.nonzero(arr == np.uint64(klass))[0]:
            p = s + i * 8
            try:
                m2 = struct.unpack_from('<Q', pread(p, 16), 8)[0]
            except OSError:
                continue
            if m2 != 0 and (0x1000 < m2 < (1 << 47)):
                continue
            hits.append(p)
        if len(hits) >= 16:
            break
print(f'instancias: {len(hits)}')
if not hits:
    sys.exit(0)

inst = hits[0]
req = rd_u32(mb + 8) + 1
pwrite(mb + 16, struct.pack('<ii', -3, ret_kind))
pwrite(mb + 24, struct.pack('<QQQQ', code, inst, 0, 0))
pwrite(mb + 8, struct.pack('<I', req))
deadline = time.time() + 3
done = rd_u32(mb + 12)
while time.time() < deadline:
    done = rd_u32(mb + 12)
    if done == req:
        break
    time.sleep(0.01)
st = struct.unpack_from('<i', pread(mb + 16, 4), 0)[0]
ret = struct.unpack_from('<Q', pread(mb + 40, 8), 0)[0]
alive = os.path.exists(f'/proc/{pid}')
names = {1: 'i32', 2: 'i64', 3: 'f32', 4: 'f64', 5: 'ptr'}
if ret_kind == 1:
    u = ret & 0xFFFFFFFF
    val = u - (1 << 32) if u >> 31 else u
elif ret_kind == 3:
    val = struct.unpack('<f', struct.pack('<I', ret & 0xFFFFFFFF))[0]
elif ret_kind == 4:
    val = struct.unpack('<d', struct.pack('<Q', ret))[0]
else:
    val = ret
print(f'resultado: done={done == req} status={st} ret={ret:#x} ({names.get(ret_kind)}={val}) processo_vivo={alive}')
print('VEREDICTO: ' + ('PASS' if done == req and st == 0 and alive else 'FAIL'))
