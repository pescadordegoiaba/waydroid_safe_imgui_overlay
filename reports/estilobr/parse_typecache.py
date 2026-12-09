import struct, sys, re

# formato observado (cache serializado de tipos):
#   [u32 len][name bytes][pad? ate alinhamento?] ... na pratica: pares
#   [u32 len_name][name][u32 len_ns][ns][16 bytes hash]
# vistos consecutivamente na regiao.

pid = int(sys.argv[1])
start = int(sys.argv[2], 16)
size = int(sys.argv[3], 16)
outfile = sys.argv[4] if len(sys.argv) > 4 else None

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

data = read(start, size)
print(f'lidos {len(data)} bytes de {start:#x}')

pos = 0
entries = []
n = len(data)
while pos + 8 <= n:
    # tenta [len][name][len][ns][16 hash]
    ln = struct.unpack_from('<I', data, pos)[0]
    if 2 <= ln <= 120 and pos + 4 + ln + 4 <= n:
        name = data[pos+4:pos+4+ln]
        try:
            name_s = name.decode('ascii')
        except Exception:
            pos += 1
            continue
        if not re.fullmatch(r'[A-Za-z0-9_.`<>/+\-]+', name_s):
            pos += 1
            continue
        p2 = pos + 4 + ln
        ln2 = struct.unpack_from('<I', data, p2)[0]
        if 0 <= ln2 <= 120 and p2 + 4 + ln2 + 16 <= n:
            ns = data[p2+4:p2+4+ln2]
            try:
                ns_s = ns.decode('ascii')
            except Exception:
                ns_s = ''
            if re.fullmatch(r'[A-Za-z0-9_.`<>/+\-]*', ns_s):
                h = data[p2+4+ln2:p2+4+ln2+16]
                entries.append((name_s, ns_s, h.hex(), start + pos))
                pos = p2 + 4 + ln2 + 16
                continue
    pos += 1

print(f'entradas parseadas: {len(entries)}')
uniq = {}
for name_s, ns_s, h, addr in entries:
    key = (ns_s, name_s)
    if key not in uniq:
        uniq[key] = (h, addr)
print(f'unicas: {len(uniq)}')

if outfile:
    with open(outfile, 'w') as f:
        f.write('# cache serializado de tipos (name | namespace | hash16 | addr)\n')
        for (ns, nm), (h, addr) in sorted(uniq.items()):
            f.write(f'{nm}\t{ns}\t{h}\t{addr:#x}\n')
    print(f'gravado {outfile}')

inter = [(ns, nm, h) for (ns, nm), (h, a) in uniq.items()
         if re.search(r'Inventory|Customization|Vehicle|Car|Item|Parts|Tuning|Rim|Tire|Turbo|Engine|Shop|Store', ns + '|' + nm, re.I)]
print(f'interesse: {len(inter)}')
for ns, nm, h in sorted(inter)[:40]:
    print(f'  {ns}|{nm}  {h[:16]}')
