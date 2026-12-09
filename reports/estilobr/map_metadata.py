import struct, re, sys
data = open(sys.argv[1] if len(sys.argv) > 1 else 'gm_copy.dat', 'rb').read()
n = len(data)
print(f'tamanho: {n} ({n/1024/1024:.1f} MB)')
print(f'{"offset":>12} {"ascii%":>8} {"u32_small%":>10} {"zeros%":>8}  sample')
BLOCK = 0x1000
for off in range(0, min(n, 0x1400000), BLOCK):
    block = data[off:off+BLOCK]
    printable = sum(1 for b in block if 32 <= b < 127)
    zeros = sum(1 for b in block if b == 0)
    small = 0
    total_u32 = len(block) // 4
    for k in range(0, len(block) - 3, 4):
        v = struct.unpack_from('<I', block, k)[0]
        if 0 < v < 0x1200000:
            small += 1
    pct_a = printable * 100 / len(block)
    pct_z = zeros * 100 / len(block)
    pct_s = small * 100 / max(1, total_u32)
    strs = re.findall(rb'[ -~]{6,}', block[:128])
    sample = strs[0].decode()[:40] if strs else ''
    if off % 0x40000 == 0 or off < 0x2000:
        print(f'{off:#12x} {pct_a:8.1f} {pct_s:10.1f} {pct_z:8.1f}  {sample}')
