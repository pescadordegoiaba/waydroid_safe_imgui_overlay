import struct, re, sys

SO = '/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/game/lib/arm64-v8a/libil2cpp.so'
data = open(SO, 'rb').read()

# --- ELF64: mapa VA -> file offset ---
e_phoff = struct.unpack_from('<Q', data, 0x20)[0]
e_phentsize = struct.unpack_from('<H', data, 0x36)[0]
e_phnum = struct.unpack_from('<H', data, 0x38)[0]
loads = []
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    p_type, p_flags = struct.unpack_from('<II', data, off)
    p_offset, p_vaddr = struct.unpack_from('<QQ', data, off + 8)
    p_filesz = struct.unpack_from('<Q', data, off + 32)[0]
    if p_type == 1:  # PT_LOAD
        loads.append((p_vaddr, p_offset, p_filesz))

def va2off(va):
    for vaddr, offset, filesz in loads:
        if vaddr <= va < vaddr + filesz:
            return offset + (va - vaddr)
    return None

# --- simbolos exportados com nome ofuscado ---
syms = []
out = subprocess_out = None
import subprocess
out = subprocess.run(['readelf', '-W', '--dyn-syms', SO], capture_output=True, text=True).stdout
for line in out.splitlines():
    parts = line.split()
    if len(parts) < 8 or parts[2] == 'UND':
        continue
    addr_s, name = parts[1], parts[7]
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{9,13}', name):
        continue
    try:
        a = int(addr_s, 16)
    except Exception:
        continue
    if 0x3830000 <= a <= 0x3840000:
        syms.append((a, name))
syms.sort()
print(f'thunks: {len(syms)}')

# --- decodifica B (opcode 000101, imm26) ---
def decode_b(va):
    off = va2off(va)
    if off is None:
        return None
    insn = struct.unpack_from('<I', data, off)[0]
    if (insn >> 26) != 0b000101:
        return None
    imm26 = insn & 0x03FFFFFF
    if imm26 & 0x02000000:
        imm26 -= 0x04000000
    return va + (imm26 << 2)

rows = []
for a, name in syms:
    t = decode_b(a)
    if t:
        rows.append((name, a, t))

print(f'thunks B validos: {len(rows)}')
with open('/home/gullin/Downloads/stable-match-hub-v26/reports/estilobr/thunks_map.txt', 'w') as f:
    for name, a, t in rows:
        f.write(f'{name}\t{a:#x}\t{t:#x}\n')
for name, a, t in rows[:10]:
    print(f'{name:16s} {a:#x} -> {t:#x}')
