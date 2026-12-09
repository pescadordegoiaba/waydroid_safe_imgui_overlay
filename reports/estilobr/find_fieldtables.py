import struct, sys, re
pid = int(sys.argv[1])
start = int(sys.argv[2], 16)
size = int(sys.argv[3], 16)

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

data = read(start, size)
n = len(data)
print(f'varrendo {n} bytes')

# padrao candidato a campo: [u32 len 3..48][ascii ident][u32 off 0x8..0x2000] repetido >=4
# procura sequencias: para cada posicao, valida 4 entradas consecutivas com offsets crescentes
def valid_ident(b):
    try:
        s = b.decode('ascii')
    except Exception:
        return None
    if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{2,47}', s):
        return s
    return None

i = 0
found = []
while i < n - 64:
    ln = struct.unpack_from('<I', data, i)[0]
    if 3 <= ln <= 48:
        ident = valid_ident(data[i+4:i+4+ln])
        if ident:
            p = i + 4 + ln
            # offsets: ate 3 u32 antes do proximo [len]
            # tenta: [len][name][u32 off]
            if p + 8 <= n:
                off = struct.unpack_from('<I', data, p)[0]
                if 0x8 <= off <= 0x2000:
                    # valida a proxima entrada
                    j = p + 4
                    ok = 1
                    offs = [off]
                    while ok < 4 and j + 8 <= n:
                        ln2 = struct.unpack_from('<I', data, j)[0]
                        if not (3 <= ln2 <= 48):
                            break
                        id2 = valid_ident(data[j+4:j+4+ln2])
                        if not id2:
                            break
                        off2 = struct.unpack_from('<I', data, j+4+ln2)[0]
                        if not (0x8 <= off2 <= 0x2000):
                            break
                        offs.append(off2)
                        ok += 1
                        j = j + 4 + ln2 + 4
                    if ok >= 4:
                        found.append((start + i, ident, offs))
                        i = j
                        continue
    i += 1

print(f'sequencias de campo: {len(found)}')
for a, ident, offs in found[:25]:
    print(f'  {a:#x}  "{ident}"  offsets={offs}')
