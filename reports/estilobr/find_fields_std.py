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

blob = read(cls, 0x200)
print(f'classe @ {cls:#x}')
for k in range(0, 0x100, 8):
    v = struct.unpack_from('<Q', blob, k)[0]
    if v == 0: continue
    line = f'  +{k:#04x}: {v:#018x}'
    s = cstr(v)
    if s: line += f'  "{s}"'
    print(line)

# procura ponteiro para FieldInfo[]: array onde entrada+0x10 == cls e entrada+0x00 = string
print('\nprocurando FieldInfo[]...')
for k in range(0, 0x200, 8):
    v = struct.unpack_from('<Q', blob, k)[0]
    if v < 0x10000 or v > 0x7fffffffffff:
        continue
    arr = read(v, 0x20 * 6)
    ok = 0
    offs = []
    names = []
    for e in range(6):
        rec = arr[e*0x20:(e+1)*0x20]
        if len(rec) < 0x20: break
        fn = struct.unpack_from('<Q', rec, 0)[0]
        parent = struct.unpack_from('<Q', rec, 0x10)[0]
        off = struct.unpack_from('<I', rec, 0x18)[0]
        s = cstr(fn)
        if parent == cls and s and 0 < off < 0x2000:
            ok += 1
            offs.append(off)
            names.append(s)
    if ok >= 3:
        print(f'  +{k:#04x}: FieldInfo[] com {ok}+ campos validos!')
        for nm, off in zip(names, offs):
            print(f'      "{nm}" offset=0x{off:x} ({off})')
