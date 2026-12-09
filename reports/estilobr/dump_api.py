#!/usr/bin/env python3
# dump_api.py <pid> — dump no formato il2cpp_api:
# C=classe (addr, ns, name, image/assembly) F=field M=method P=property
import os, re, struct, sys

pid = int(sys.argv[1]) if len(sys.argv) > 1 else 49016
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
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.<>`/|]*', s) else None

def readptr(a):
    try:
        return struct.unpack_from('<Q', pread(a, 8), 0)[0]
    except OSError:
        return 0

PRIM = {1:'void',2:'bool',3:'char',4:'int8',5:'uint8',6:'int16',7:'uint16',
        8:'int32',9:'uint32',10:'int64',11:'uint64',12:'float',13:'double',14:'string'}
EDIT = {'float':'float','double':'double','int32':'int32','uint32':'int32','int8':'int32',
        'int16':'int32','uint16':'int32','int64':'int64','uint64':'int64','bool':'bool',
        'uint8':'uint8','char':'uint8','string':'string'}

_typecache = {}
def type_name(tp, depth=0):
    if not tp or tp > (1 << 47) or depth > 2:
        return 'ref'
    if tp in _typecache:
        return _typecache[tp]
    try:
        raw = pread(tp, 16)
    except OSError:
        return 'ref'
    data = struct.unpack_from('<Q', raw, 0)[0]
    tenum = (struct.unpack_from('<I', raw, 8)[0] >> 16) & 0xFF
    out = None
    if tenum in (17, 18):
        name = None
        try:
            cand = page_cstr(struct.unpack_from('<Q', pread(data, 0x20), 0x10)[0]) if data else None
            if not cand and data:
                cand = page_cstr(struct.unpack_from('<Q', pread(data, 0x30), 0x28)[0])
            name = cand
        except (OSError, struct.error):
            name = None
        out = name if name else f'kind{tenum}'
    elif tenum == 29 and data and depth < 2:
        try:
            cand = struct.unpack_from('<Q', pread(data, 8), 0)[0]
            out = type_name(cand, depth + 1) + '[]'
        except OSError:
            out = 'ref[]'
    elif tenum == 21 and data and depth < 2:
        try:
            inner = struct.unpack_from('<Q', pread(data, 8), 0)[0]
            out = type_name(inner, depth + 1) + '<>'
        except OSError:
            out = 'ref<>'
    else:
        out = PRIM.get(tenum, f'kind{tenum}')
    _typecache[tp] = out
    return out

def fields_of(k):
    out = []
    fp = readptr(k + 0x80)
    if not fp or fp < 0x1000:
        return out
    for i in range(500):
        try:
            fi = pread(fp + i * 32, 32)
        except OSError:
            break
        fp_, tp, par, off = struct.unpack_from('<QQQi', fi)
        if par != k:
            break
        nm = page_cstr(fp_) if fp_ else None
        if not nm:
            break
        tname = type_name(tp)
        static = 1 if off < 0x18 else 0
        if tname in EDIT:
            et = EDIT[tname]
        elif tname.startswith('kind17'):
            et = 'int32'
        else:
            et = 'ref'
        out.append((off, nm, tname, et, static))
    return out

# MethodInfo v31: code@0x00, name@0x18, klass@0x20
def methods_of(k, maxn=64):
    out = []
    mp = readptr(k + 0x98)
    if not mp or mp < 0x1000:
        return out
    for i in range(maxn):
        try:
            ma = struct.unpack_from('<Q', pread(mp + i * 8, 8), 0)[0]
            if not (0x1000 < ma < (1 << 47)):
                break
            mi = pread(ma, 0x40)
            nmv = struct.unpack_from('<Q', mi, 0x18)[0]
            nm = page_cstr(nmv) if nmv else None
            kl = struct.unpack_from('<Q', mi, 0x20)[0]
            code = struct.unpack_from('<Q', mi, 0x00)[0]
            if not nm or kl != k:
                break
            out.append((nm, code))
        except (OSError, struct.error):
            break
    return out

# PropertyInfo v31 stride 40: parent@0, name@8, get@0x10, set@0x18
def props_of(k, maxn=32):
    out = []
    pp = readptr(k + 0x90)
    if not pp or pp < 0x1000:
        return out
    for i in range(maxn):
        try:
            pi = pread(pp + i * 40, 40)
        except OSError:
            break
        par = struct.unpack_from('<Q', pi, 0x00)[0]
        if par != k:
            break
        nmv = struct.unpack_from('<Q', pi, 0x08)[0]
        nm = page_cstr(nmv) if nmv else None
        if not nm:
            break
        get = struct.unpack_from('<Q', pi, 0x10)[0]
        setv = struct.unpack_from('<Q', pi, 0x18)[0]
        def code_of(ma):
            if not (0x1000 < ma < (1 << 47)):
                return 0
            try:
                return struct.unpack_from('<Q', pread(ma, 8), 0)[0]
            except OSError:
                return 0
        out.append((nm, code_of(get), code_of(setv)))
    return out

records_file = sys.argv[2] if len(sys.argv) > 2 else 'roxforge_records.txt'
records = []
for line in open(records_file):
    m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line.strip())
    if m:
        records.append((int(m.group(1), 16), m.group(2), m.group(3)))

lines = []
imgcache = {}
nm = nf = np_ = 0
for k, ns, name in sorted(records, key=lambda r: (r[1], r[2])):
    try:
        img = readptr(k)
        if img in imgcache:
            imgname = imgcache[img]
        elif 0x1000 < img < (1 << 47):
            imgname = page_cstr(readptr(img)) or ''
            imgcache[img] = imgname
        else:
            imgname = ''
    except OSError:
        imgname = ''
    lines.append('C\t%#x\t%s\t%s\t%s' % (k, ns, name, imgname))
    for off, fname, tname, et, static in fields_of(k):
        lines.append('F\t%d\t%s\t%s\t%s\t%d' % (off, fname, tname, et, static))
        nf += 1
    for mname, code in methods_of(k):
        lines.append('M\t%s\t%#x' % (mname, code))
        nm += 1
    for pname, get, setv in props_of(k):
        lines.append('P\t%s\t%#x\t%#x' % (pname, get, setv))
        np_ += 1

open('roxforge_dump.tsv', 'w').write('\n'.join(lines) + '\n')
print(f'classes: {len(records)} fields: {nf} methods: {nm} properties: {np_}')
# amostra
for k, ns, name in records:
    if (ns, name) == ('Roxforge.Vehicles', 'Engine'):
        m = methods_of(k)
        p = props_of(k)
        print(f'Engine: {len(m)} methods, {len(p)} props')
        for mname, code in m[:6]:
            print(f'   M {mname} @ {code:#x}')
        for pname, get, setv in p[:4]:
            print(f'   P {pname} get={get:#x} set={setv:#x}')
