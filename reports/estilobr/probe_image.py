#!/usr/bin/env python3
# probe_image.py — valida image via class+0x00 e monta assemblies
import os, struct, re, json

pid = 49016
fd = os.open(f'/proc/{pid}/mem', os.O_RDONLY)

def pread(a, n):
    if a <= 0 or a > (1 << 47):
        raise OSError
    return os.pread(fd, n, a)

def page_cstr(a, n=128):
    try:
        out = b''
        addr = a
        remaining = n
        while remaining > 0:
            sz = min(remaining, 0x1000 - (addr & 0xFFF))
            out += os.pread(fd, sz, addr)
            if b'\0' in out:
                break
            addr += sz
            remaining -= sz
    except OSError:
        return None
    z = out.find(b'\0')
    if z <= 0:
        return None
    try:
        return out[:z].decode('ascii')
    except UnicodeDecodeError:
        return None

records = []
for line in open('roxforge_records.txt'):
    m = re.match(r'(0x[0-9a-f]+)\t(.+)\t(.+)', line.strip())
    if m:
        records.append((int(m.group(1), 16), m.group(2), m.group(3)))

images = {}
for p, ns, name in records[:200]:
    try:
        img = struct.unpack_from('<Q', pread(p, 0x20), 0x00)[0]
    except OSError:
        continue
    if not (0x1000 < img < (1 << 47)):
        continue
    if img not in images:
        try:
            raw = pread(img, 0x60)
        except OSError:
            continue
        nmptr = struct.unpack_from('<Q', raw, 0x00)[0]
        nm = page_cstr(nmptr) if 0x1000 < nmptr < (1 << 47) else None
        images[img] = nm

print(f'images distintas: {len(images)}')
for img, nm in list(images.items())[:8]:
    print(f'  {img:#x}: {nm!r}')

# valida assembly: image -> assembly (image+0x10 em v31?)
img0 = next(iter(images))
raw = pread(img0, 0x60)
print(f'image {img0:#x} raw:')
for o in range(0, 0x60, 16):
    a, b = struct.unpack_from('<2Q', raw, o)
    print(f'  +{o:#04x}: {a:016x} {b:016x}')
