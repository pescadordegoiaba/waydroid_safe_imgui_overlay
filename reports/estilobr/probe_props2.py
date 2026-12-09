#!/usr/bin/env python3
# probe_props2.py — PropertyInfo stride 40: achar offsets de get/set
import os, struct

pid = 49016
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)
def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

ENGINE = 0x7facc1c37bf0
props_p = struct.unpack_from('<Q', pread(ENGINE, 0x120), 0x90)[0]
# MethodInfo ptrs conhecidos (do probe_methods2): get_Priority etc.
# get_Priority = 0x40002a0cbdc8, get_Output = 0x40002a0cbdd0
known = {0x40002a0cbdb4: 'get_GizmosColor', 0x40002a0cbdc8: 'get_Priority',
         0x40002a0cbdd0: 'get_Output', 0x40002a0cbdd8: 'set_Output',
         0x40002a0cbde0: 'get_Name', 0x40002a0cbde8: 'get_Specifications'}
for i in range(6):
    ent = pread(props_p + i * 40, 40)
    row = []
    for off in range(0, 40, 8):
        v = struct.unpack_from('<Q', ent, off)[0]
        tag = known.get(v, '')
        row.append(f'+{off:#x}:{v:#x}{(" " + tag) if tag else ""}')
    print(f'prop[{i}]: ' + ' '.join(row))
