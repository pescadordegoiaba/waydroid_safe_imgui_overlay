import re, sys, collections

path = sys.argv[1]
out = sys.argv[2]
data = open(path, 'rb').read()

# strings ASCII imprimiveis com >= 2 chars
raw = re.findall(rb'[ -~]{2,120}', data)
types = collections.OrderedDict()      # ns|name
plain = collections.Counter()

for b in raw:
    try:
        s = b.decode('ascii')
    except Exception:
        continue
    if '|' in s:
        ns, _, nm = s.partition('|')
        if ns and nm and re.fullmatch(r'[A-Za-z0-9_.`<>]+', ns) and re.fullmatch(r'[A-Za-z0-9_`<>]+', nm):
            types.setdefault((ns, nm), 0)
            types[(ns, nm)] += 1
    elif re.fullmatch(r'[A-Za-z_][A-Za-z0-9_`<>]{2,60}', s):
        plain[s] += 1

print(f'strings tipo "ns|Classe": {len(types)}')
print(f'strings simples: {len(plain)}')

with open(out, 'w') as f:
    f.write('# Tipos (namespace|classe) extraidos do blob de strings do global-metadata.dat\n')
    f.write(f'# total: {len(types)}\n\n')
    for (ns, nm) in sorted(types):
        f.write(f'{ns}|{nm}\n')

# filtro de interesse
interest = [k for k in types if re.search(r'Inventory|Customization|Vehicle|Car|Item|Shop|Store|Market|Parts|Tuning|Paint|Rim|Tire|Turbo|Engine', k[0] + '|' + k[1], re.I)]
print(f'tipos de interesse (itens/carros): {len(interest)}')
with open(out.replace('.txt', '_interesse.txt'), 'w') as f:
    for ns, nm in sorted(interest):
        f.write(f'{ns}|{nm}\n')
for ns, nm in sorted(interest)[:40]:
    print(f'  {ns}|{nm}')
