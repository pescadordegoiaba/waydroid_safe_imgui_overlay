import struct, sys
pid = int(sys.argv[1])
arr = 0x40002b29bc60
count = 228841
regions = [(0x40002b684000, 0x40002ba9b000), (0x7fd830000000, 0x7fd83a000000)]
hits = []
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for start, end in regions:
        size = end - start
        CH = 8 * 1024 * 1024
        o = 0
        while o < size:
            n = min(CH, size - o)
            try:
                mem.seek(start + o); data = mem.read(n)
            except Exception:
                break
            if len(data) < 8:
                break
            for i in range(0, len(data) - 7, 8):
                if struct.unpack_from('<Q', data, i)[0] == arr:
                    hits.append(start + o + i)
            o += n
print('hits:', [hex(h) for h in hits])
for a in hits[:6]:
    with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
        mem.seek(a - 0x40); blob = mem.read(0xc0)
    base = a - 0x40
    print(f'\n=== {a:#x} ===')
    for k in range(0, len(blob), 8):
        v = struct.unpack_from('<Q', blob, k)[0]
        note = '  <== count' if (v & 0xffffffff) == count else ''
        print(f'{base+k:#014x}  {v:#018x}{note}')
