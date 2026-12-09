#!/usr/bin/env python3
# dump_full2.py <pid> — roxforge_dump.tsv definitivo (terminador FieldInfo.parent == classe)
import os, re, struct, json, sys

pid = int(sys.argv[1]) if len(sys.argv) > 1 else 49016
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError('range')
    return os.pread(fd, n, a)

def cstr(a, n=80):
    try:
        c = pread(a, n)
    except OSError:
        return None
    z = c.find(b'\0')
    if z <= 0:
        return None
    try:
        s = c[:z].decode('ascii')
    except UnicodeDecodeError:
        return None
    return s if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.<>\[\]`/]*', s) else None

EDIT = {2:'bool',4:'int32',5:'uint8',6:'int32',8:'int32',9:'uint32',10:'int64',
        11:'uint64',12:'float',13:'double'}
PRIM = {1:'void',2:'bool',3:'char',4:'int8',5:'uint8',6:'int16',7:'uint16',
        8:'int32',9:'uint32',10:'int64',11:'uint64',12:'float',13:'double',14:'string'}

_cache = {}
def type_name(tp, depth=0):
    if not tp or tp > (1 << 47) or depth > 2:
        return 'ref'
    if tp in _cache:
        return _cache[tp]
    try:
        raw = pread(tp, 16)
    except OSError:
        return 'ref'
    data = struct.unpack_from('<Q', raw, 0)[0]
    tenum = (struct.unpack_from('<I', raw, 8)[0] >> 16) & 0xFF
    if tenum in (17, 18):  # VALUETYPE / CLASS -> Il2CppClass* OU type-record custom
        name = None
        try:
            # caminho 1: Il2CppClass padrao (name ptr @+0x10)
            cand = cstr(struct.unpack_from('<Q', pread(data, 0x20), 0x10)[0]) if data else None
            # caminho 2: type-record custom do build endurecido (name ptr @+0x28)
            if not cand and data:
                cand = cstr(struct.unpack_from('<Q', pread(data, 0x30), 0x28)[0])
            name = cand
        except (OSError, struct.error):
            name = None
        out = name if name else f'kind{tenum}'
    elif tenum == 29 and data and depth < 2:  # SZARRAY
        try:
            cand = struct.unpack_from('<Q', pread(data, 8), 0)[0]
            out = type_name(cand, depth + 1) + '[]'
        except OSError:
            out = 'ref[]'
    elif tenum == 21 and data and depth < 2:  # GENERICINST -> Il2CppGenericClass
        try:
            inner = struct.unpack_from('<Q', pread(data, 8), 0)[0]
            out = type_name(inner, depth + 1) + '<>'
        except OSError:
            out = 'ref<>'
    else:
        out = PRIM.get(tenum, f'kind{tenum}')
    _cache[tp] = out
    return out

records = []
with open('roxforge_records.txt') as f:
    for line in f:
        m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line.strip())
        if m:
            records.append((int(m.group(1), 16), m.group(2), m.group(3)))

lines = []
classes_out = []
nf = 0
for p, ns, name in sorted(records, key=lambda r: (r[1], r[2])):
    try:
        rec = pread(p, 0x110)
    except OSError:
        continue
    fields_p = struct.unpack_from('<Q', rec, 0x80)[0]
    parent_p = struct.unpack_from('<Q', rec, 0x58)[0]
    parent = ''
    try:
        if parent_p and parent_p != p:
            parent = cstr(parent_p + 0x10) or ''
    except OSError:
        pass
    lines.append('C\t%#x\t%s\t%s\t%s' % (p, ns, name, parent))
    fields = []
    if fields_p and fields_p > (1 << 16):
        for i in range(500):
            try:
                fi = pread(fields_p + i * 32, 32)
            except OSError:
                break
            fp, tp, par, off = struct.unpack_from('<QQQi', fi)
            if par != p:            # terminador exato
                break
            fname = cstr(fp) if fp else None
            if not fname:
                break
            tname = type_name(tp)
            static = 1 if off < 0x18 else 0
            # mapeamento de edicao: primitives diretos; string in-place;
            # kind17 (struct/enum inline) editavel como int32 bruto; refs como ponteiro.
            if tname in ('string',):
                etype = 'string'
            elif tname == 'float':
                etype = 'float'
            elif tname == 'double':
                etype = 'double'
            elif tname in ('int64', 'uint64'):
                etype = 'int64'
            elif tname == 'bool':
                etype = 'bool'
            elif tname in ('uint8', 'char'):
                etype = 'uint8'
            elif tname in ('int32', 'uint32', 'int8', 'int16', 'uint16'):
                etype = 'int32'
            elif tname.startswith('kind17'):
                etype = 'int32'          # struct/enum: storage inline, edita bruto
            else:
                etype = 'ref'            # class ptr / array / generic: ponteiro
            lines.append('F\t%d\t%s\t%s\t%s\t%d' % (off, fname, tname, etype, static))
            fields.append({'offset': off, 'name': fname, 'type': tname,
                           'edit': etype, 'static': static})
            nf += 1
    classes_out.append({'addr': f'{p:#x}', 'ns': ns, 'name': name,
                        'parent': parent, 'fields': fields})

with open('roxforge_dump.tsv', 'w') as f:
    f.write('\n'.join(lines) + '\n')
with open('roxforge_dump.json', 'w') as f:
    json.dump({'pid': pid, 'classes': classes_out}, f, indent=1)
print(f'classes: {len(classes_out)} fields: {nf}')
for c in classes_out:
    if (c['ns'], c['name']) in [('Roxforge.Inventory', 'Item'),
                                ('Roxforge.Vehicles', 'Engine'),
                                ('Roxforge.Vehicles', 'Gearbox'),
                                ('Roxforge.Vehicles', 'Brakes')]:
        print(f"== {c['ns']}.{c['name']} ({len(c['fields'])} fields) parent={c['parent']}")
        for fl in c['fields']:
            st = ' STATIC' if fl['static'] else ''
            print(f"   +{fl['offset']:#06x} {fl['name']}: {fl['type']} [{fl['edit']}]{st}")
