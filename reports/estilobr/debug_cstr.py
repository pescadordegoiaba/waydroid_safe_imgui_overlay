#!/usr/bin/env python3
# debug_cstr.py
import os, re
pid = 49016
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def cstr(a, n=80):
    try:
        out = b''
        remaining = n
        addr = a
        while remaining > 0:
            page_room = 0x1000 - (addr & 0xFFF)
            sz = min(remaining, page_room)
            out += os.pread(fd, sz, addr)
            if b'\0' in out:
                break
            addr += sz
            remaining -= sz
    except OSError as e:
        print('OSError', e)
        return None
    z = out.find(b'\0')
    if z <= 0:
        return None
    s = out[:z].decode('ascii', errors='replace')
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.|]*', s):
        return 'REGEX_FAIL:' + s
    return s

print(repr(cstr(0x7faceca90a11)))
print(repr(cstr(0x7facecd70cbe)))
print(repr(cstr(0x7facc1e1ba40 + 0x10)))
