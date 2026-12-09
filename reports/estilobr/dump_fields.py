import struct, sys
pid = int(sys.argv[1])
fields_ptr = int(sys.argv[2], 16)
count = int(sys.argv[3])
STRIDE = 0x50

def read(a, n):
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        try:
            mem.seek(a); return mem.read(n)
        except Exception:
            return b''

def cstr(a, limit=64):
    if a < 0x1000: return None
    b = read(a, limit); z = b.find(b'\x00')
    if z <= 0: return None
    try: s = b[:z].decode('utf-8')
    except Exception: return None
    if not s or any(ord(c) < 32 for c in s): return None
    return s

blob = read(fields_ptr, STRIDE * count)
print(f'campos lidos: {len(blob)//STRIDE}')
for i in range(len(blob)//STRIDE):
    rec = blob[i*STRIDE:(i+1)*STRIDE]
    v = [struct.unpack_from('<Q', rec, k)[0] for k in range(0, STRIDE, 8)]
    name = cstr(v[1])
    if name is None:
        name = cstr(v[0])
    off = v[4] & 0xffffffff
    print(f'  [{i:2d}] name={name!r:<32} +0x10={v[2] & 0xffffffff:<6} +0x18={v[3] & 0xffffffff:<6} offset=0x{off:x} ({off}) flags={v[5]}')
