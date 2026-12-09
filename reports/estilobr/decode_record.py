import struct, sys
pid = int(sys.argv[1])
base = int(sys.argv[2], 16)
n = int(sys.argv[3]) if len(sys.argv) > 3 else 4
stride = 0x40

def read_at(addr, size):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(addr); return mem.read(size)
        except Exception:
            return b''

def cstr(addr, limit=80):
    b = read_at(addr, limit)
    z = b.find(b'\x00')
    if z < 0:
        return None
    s = b[:z]
    try:
        s = s.decode('utf-8')
    except Exception:
        return None
    if not s or any(ord(c) < 32 for c in s):
        return None
    return s

with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    mem.seek(base); blob = mem.read(stride * n)

for r in range(n):
    rec = blob[r*stride:(r+1)*stride]
    print(f'\n=== record #{r} @ {base + r*stride:#x} ===')
    for k in range(0, stride, 8):
        v = struct.unpack_from('<Q', rec, k)[0]
        if v == 0:
            continue
        line = f'  +{k:#04x}: {v:#018x}'
        s = cstr(v)
        if s:
            line += f'  -> "{s}"'
        else:
            # talvez seja um valor pequeno
            if v < 0x1000000:
                line += f'  (={v})'
        print(line)
