#!/usr/bin/env python3
# dump_full.py <pid> — gera roxforge_dump.json com classes+fields (offsets reais) do processo vivo.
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

# Il2CppTypeEnum (padrao il2cpp)
TYPE_NAMES = {1:'void',2:'bool',3:'char',4:'int8',5:'uint8',6:'int16',7:'uint16',
              8:'int32',9:'uint32',10:'int64',11:'uint64',12:'float',13:'double',
              14:'string',15:'ptr',16:'byref',17:'class',18:'valuetype',19:'var',
              20:'array',21:'genericinst',22:'szarray',23:'mvar',24:'ptr2',0xa:'int64'}
EDIT_TYPE = {2:'bool',4:'int32',5:'uint8',6:'int32',8:'int32',9:'uint32',10:'int64',
             11:'uint64',12:'float',13:'double'}

_cache = {}
def type_desc(tp):
    """tp = Il2CppType* -> (typename, edittype)"""
    if not tp or tp > (1 << 47):
        return ('?', 'unknown')
    if tp in _cache:
        return _cache[tp]
    try:
        raw = pread(tp, 16)
    except OSError:
        return ('?', 'unknown')
    data = struct.unpack_from('<Q', raw, 0)[0]
    word = struct.unpack_from('<I', raw, 8)[0]
    tenum = (word >> 16) & 0xFF
    out = None
    if tenum in (17, 18):  # class / valuetype -> Il2CppClass*
        name = cstr(data + 0x10) if data else None
        ns = cstr(data + 0x18) if data else None
        if name:
            out = ((ns + '.' if ns else '') + name, EDIT_TYPE.get(tenum, 'unknown'))
    elif tenum == 22:  # szarray
        out = (type_desc_name(data) + '[]', 'unknown') if data else ('T[]', 'unknown')
    elif tenum == 21:  # genericinst -> Il2CppGenericClass*; ->type @0 -> Il2CppType
        try:
            inner_tp = struct.unpack_from('<Q', pread(data, 8), 0)[0]
            out = (type_desc(inner_tp)[0] + '<T>', 'unknown')
        except OSError:
            out = ('T<>', 'unknown')
    elif tenum in TYPE_NAMES:
        out = (TYPE_NAMES[tenum], EDIT_TYPE.get(tenum, 'unknown'))
    if out is None:
        out = (f'kind{tenum}', 'unknown')
    _cache[tp] = out
    return out

def type_desc_name(data):
    return type_desc(data)[0] if data else 'T'

records = []
with open('roxforge_records.txt') as f:
    for line in f:
        line = line.strip()
        m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line)
        if m:
            records.append((int(m.group(1), 16), m.group(2), m.group(3)))
print(f'records: {len(records)}')

out = {'pid': pid, 'classes': []}
total_fields = 0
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
    fields = []
    if fields_p and fields_p > (1 << 16):
        for i in range(400):
            try:
                fi = pread(fields_p + i * 32, 32)
            except OSError:
                break
            fname_p = struct.unpack_from('<Q', fi, 0)[0]
            ftype_p = struct.unpack_from('<Q', fi, 8)[0]
            foff = struct.unpack_from('<i', fi, 0x18)[0]
            fname = cstr(fname_p) if fname_p else None
            if not fname or not (0 <= foff <= 0x8000):
                break
            tname, etype = type_desc(ftype_p)
            fields.append({'name': fname, 'offset': foff, 'type': tname, 'edit': etype})
            total_fields += 1
    out['classes'].append({'addr': f'{p:#x}', 'ns': ns, 'name': name,
                           'parent': parent, 'fields': fields})

print(f'classes: {len(out["classes"])}  fields: {total_fields}')
with open('roxforge_dump.json', 'w') as f:
    json.dump(out, f, indent=1)
print('gravado roxforge_dump.json')
# resumo das principais
for c in out['classes']:
    if c['name'] in ('Item', 'ItemCollection', 'Engine', 'EngineSpecs', 'Gearbox', 'Clutch',
                     'Brakes', 'TCU', 'BasicWheel', 'RimSize', 'PowertrainComponent',
                     'PowertrainComponentV2') and c['ns'].startswith('Roxforge'):
        print(f"== {c['ns']}.{c['name']} ({len(c['fields'])} fields)")
        for fl in c['fields'][:25]:
            print(f"   +{fl['offset']:#06x} {fl['name']}: {fl['type']} [{fl['edit']}]")
