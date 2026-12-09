import re, subprocess, sys
SO = '/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/game/lib/arm64-v8a/libil2cpp.so'
out = subprocess.run(['readelf', '-W', '--dyn-syms', SO], capture_output=True, text=True).stdout
thunks = []
for line in out.splitlines():
    parts = line.split()
    if len(parts) < 8 or parts[2] == 'UND':
        continue
    addr_s, name = parts[1], parts[7]
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{9,13}', name):
        continue
    try:
        a = int(addr_s, 16)
    except Exception:
        continue
    if 0x3830000 <= a <= 0x3840000:
        thunks.append((a, name))
thunks.sort()
lo = min(a for a, _ in thunks)
hi = max(a for a, _ in thunks) + 8
dis = subprocess.run(['llvm-objdump', '-d', '--start-address', hex(lo), '--stop-address', hex(hi + 16), SO],
                     capture_output=True, text=True).stdout

targets = {}
last_addr = None
for line in dis.splitlines():
    if ':' not in line:
        continue
    m = re.match(r'\s*([0-9a-f]+):\s*(.*)$', line)
    if not m:
        continue
    addr = int(m.group(1), 16)
    last_addr = addr
    rest = m.group(2)
    # aceita '\tb\t0x... <...>' ou 'b 0x...'
    mm = re.search(r'b\s+(?:\t|\s)*([0-9a-f]{5,8})\b', rest)
    if mm:
        targets[addr] = int(mm.group(1), 16)

n = 0
with open('/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/thunks_map.txt', 'w') as f:
    for a, name in thunks:
        t = targets.get(a)
        if t:
            f.write(f'{name}\t{a:#x}\t{t:#x}\n')
            n += 1
print(f'thunks com alvo: {n} / {len(thunks)}')
# amostra
with open('/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/thunks_map.txt') as f:
    for i, line in enumerate(f):
        if i < 10: print(line.strip())
