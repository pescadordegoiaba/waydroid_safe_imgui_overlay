#!/usr/bin/env bash
set -u
SO=/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/game/lib/arm64-v8a/libil2cpp.so
OUTDIR=/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr

python3 - <<'EOF'
import re, subprocess
SO='/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/game/lib/arm64-v8a/libil2cpp.so'
out = subprocess.run(['llvm-objdump','-T',SO], capture_output=True, text=True).stdout
thunks=[]
for line in out.splitlines():
    parts=line.split()
    if len(parts)<5: continue
    addr = parts[1]
    name = parts[-1]
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{9,13}', name): continue
    try: a=int(addr,16)
    except: continue
    if 0x3830000 <= a <= 0x3840000:
        thunks.append((a,name))
thunks.sort()
print(f'thunks no range: {len(thunks)}')
lo=min(a for a,_ in thunks); hi=max(a for a,_ in thunks)+4
dis=subprocess.run(['llvm-objdump','-d','--start-address',hex(lo),'--stop-address',hex(hi+16),SO],capture_output=True,text=True).stdout
targets={}
for line in dis.splitlines():
    m=re.match(r'\s*([0-9a-f]+):.*\tb\t([0-9a-f]+) <([^>]+)>',line)
    if m:
        targets[int(m.group(1),16)]=(int(m.group(2),16),m.group(3))
n=0
with open('/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/thunks_map.txt','w') as f:
    for a,name in thunks:
        t=targets.get(a)
        if t:
            f.write(f'{name}\t{a:#x}\t{t[0]:#x}\t{t[1]}\n')
            n+=1
print(f'gravados: {n}')
EOF
head -15 "$OUTDIR/thunks_map.txt"; wc -l "$OUTDIR/thunks_map.txt"