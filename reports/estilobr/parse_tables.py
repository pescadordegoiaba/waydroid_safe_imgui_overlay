import struct, re, sys
data = open(sys.argv[1] if len(sys.argv) > 1 else 'gm_copy.dat', 'rb').read()
n = len(data)

# Mapeamento observado:
# 0x000000-0x91a000: região de alta entropia (possivelmente cifrada)
# 0x91a000-0x92c000: transição
# 0x92c000-0x93a000+: tabelas binárias (u32, 100% small, 50% zeros)
# 0x9c0000-0xa40000: strings (nomes de tipos ns|Classe)
# 0xa40000-0xa80000: strings (paths de source .cs)
# 0xa80000-0xac0000: strings + zeros (fontes)
# 0xac0000-0xdc0000: tabelas binárias (u32)
# 0xdc0000-0xe00000: tabela sequencial de u32 pequenos
# 0xe00000+: ponteiros/tabelas com valores grandes

print('=== layout identificado ===')
print('0x92c000: tabela binária (tripletas)')
print('0x93c000: tabela binária continua')

# Parsear a tabela em 0x92c000: tripleta (a, b, c) repetida
# Padrão: [6d a0 00 00] [d1 02 00 00] [b5 02 00 00] - valores ~0xa06d, 0x2d1, 0x2b5
# 0xa06d está no range de strings (0x9c0000-0xa80000)!
# Vamos verificar: 0xa06d + base? Se stringOffset = 0x9c0000, então 0x9c0000 + 0xa06d?

# Na verdade, vamos tentar outra interpretação: os valores são offsets absolutos ou índices
# Vamos ler a tabela 0x92c000 e verificar se os valores apontam para strings

print('\n=== tabela @ 0x92c000: verificando apontamentos ===')
for off_start in [0x9c0000, 0x91a000, 0x800000, 0x900000]:
    print(f'\n--- hipótese: base strings = {off_start:#x} ---')
    ok = 0
    total = 0
    for i in range(30):
        pos = 0x92c000 + i * 12  # tripleta de 12 bytes
        if pos + 12 > len(data): break
        a, b, c = struct.unpack_from('<III', data, pos)
        # a aponta para uma string?
        if off_start + a < len(data):
            s = data[off_start + a:off_start + a + 30]
            z = s.find(b'\x00')
            if z > 0:
                try:
                    txt = s[:z].decode('ascii')
                    if all(32 <= ord(ch) < 127 for ch in txt):
                        ok += 1
                        if i < 5:
                            print(f'  [{i}] a={a:#x} -> "{txt}"  b={b:#x} c={c:#x}')
                except:
                    pass
        total += 1
    print(f'  ok: {ok}/{total}')

# também verificar a tabela @ 0x93c000 que tem padrão diferente
print('\n=== tabela @ 0x93c000: padrão (a, b, constante) ===')
for i in range(10):
    pos = 0x93c000 + i * 12
    a, b, c = struct.unpack_from('<III', data, pos)
    print(f'  [{i}] a={a:#x} b={b:#x} c={c:#x}')
    # verificar se a aponta para string
    for str_base in [0x9c0000]:
        if str_base + a < len(data):
            s = data[str_base + a:str_base + a + 40]
            z = s.find(b'\x00')
            if z > 0:
                try:
                    txt = s[:z].decode('ascii')
                    if all(32 <= ord(ch) < 127 for ch in txt) and len(txt) > 2:
                        print(f'       -> "{txt}"')
                except:
                    pass
