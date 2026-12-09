import struct, sys
# inspeciona o 'record' que apontava para o heap e a região 0x7fad?? (nova sessão)
pid = int(sys.argv[1])
addrs = [int(x, 16) for x in sys.argv[2:]]

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

def cstr(a, limit=72):
    if a < 0x10000: return None
    b = read(a, limit); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    if not s or any(ord(c) < 32 for c in s): return None
    return s

for a in addrs:
    print(f'\n=== {a:#x} ===')
    blob = read(a, 0x100)
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        if v == 0: continue
        s = cstr(v)
        line = f'  +{k:#04x}: {v:#018x}'
        if s: line += f'  "{s}"'
        elif v < 0x10000000: line += f'  (={v})'
        print(line)
