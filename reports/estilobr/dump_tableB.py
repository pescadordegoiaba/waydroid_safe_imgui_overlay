import struct, sys
pid = int(sys.argv[1])
# registro da classe ItemCollection: base do registro +0x28 = fieldCount
# o campo +0x50 e +0x58 apontam para duas tabelas; a A (44 x 0x50) tem repeticoes.
# Hipotese: tabela A = fields; campo de offset em +0x20 do registro de 0x50.
# Ja vimos: 44 entradas iguais [ptrA, ptrB, 44, 95, 190, 1, hash...]
# ptrB pode ser a tabela de campos REAL (44 x 0x50) — o 190/0xbe seria "offset do tipo".
# Vamos desmontar as 44 entradas de ptrB e ver se ha nomes la.
# Melhor: dumpar 44*0x50 de ptrB em hex+ascii e procurar nomes.

start = int(sys.argv[2], 16)
fc = int(sys.argv[3])

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

blob = read(start, 0x50 * fc)
print(f'dump de {start:#x} ({len(blob)} bytes)')
import re
for k in range(0, len(blob), 0x50):
    rec = blob[k:k+0x50]
    strs = re.findall(rb'[ -~]{3,60}', rec)
    if strs:
        print(f'  +{k:#06x}: ' + ' | '.join(s.decode() for s in strs))
    else:
        vals = struct.unpack_from('<4Q', rec, 0)
        print(f'  +{k:#06x}: {vals[0]:#x} {vals[1]:#x} {vals[2]:#x} {vals[3]:#x}')
