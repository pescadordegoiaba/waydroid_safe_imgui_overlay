#!/usr/bin/env python3
import struct, sys
pid = int(sys.argv[1])
addrs = [int(x, 16) for x in sys.argv[2:]]
with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
    for a in addrs:
        base = a - 0x40
        mem.seek(base)
        blob = mem.read(0x100)
        print(f'\n=== {a:#x} (contexto -0x40) ===')
        # hexdump 16 por linha
        for off in range(0, len(blob), 16):
            row = blob[off:off+16]
            hx = ' '.join(f'{b:02x}' for b in row)
            asc = ''.join(chr(b) if 32 <= b < 127 else '.' for b in row)
            print(f'{base+off:#014x}  {hx:<47}  {asc}')