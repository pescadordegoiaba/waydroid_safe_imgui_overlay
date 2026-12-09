import struct, sys
pid = int(sys.argv[1])
cls = int(sys.argv[2], 16)

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

def cstr(a, limit=64):
    if a < 0x10000: return None
    b = read(a, limit); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    if not s or any(ord(c) < 32 for c in s): return None
    return s

blob = read(cls, 0x110)
print(f'classe @ {cls:#x} ({len(blob)} bytes)')
for k in range(0, len(blob), 8):
    v = struct.unpack_from('<Q', blob, k)[0]
    if v == 0:
        continue
    line = f'  +{k:#04x}: {v:#018x}'
    s = cstr(v)
    if s:
        line += f'  "{s}"'
    elif v < 0x10000:
        line += f'  (={v})'
    print(line)
