# STATIC_RE_MAP_V26 — posicao, player id, nickname, vida e morte
Critical Ops x86_64 / Unity `6000.3.29f1 (96d2fe17529c)` — libil2cpp instalada

## Contrato de leitura (base da prova)

| item | valor |
|---|---|
| libil2cpp | `/home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so` |
| SHA-256 | `ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab` |
| metadata | `global-metadata.dat`, versao protegida `-40`, magic `0xFAB11BAF` |
| convencao RVA | neste ELF `RVA == VA` (base 0); `C.base = 0x14E1270` = inicio da secao `il2cpp` |
| tipo `player` (actor) | `OA7F38CD5D.dll` / `OE3783E7CC.O57712C489`, 132 metodos, 50 campos |
| tipo `PlayerData` | `OA7F38CD5D.dll` / `OE3783E7CC.OC7478F9D0`, 43 metodos, 26 campos |
| tipo `Player` (presentation, jogo) | `OB19486754.dll` / `OE3783E7CC.O614D62D11`, 29 metodos, 21 propriedades |
| `state` | objeto em `PlayerData+0xA8` (getter `0x1B9ADAE` = `movq 0xa8(%rdi),%rax; ret`); os offsets `state+0xNN` abaixo sao desse objeto |

Nota de encode: a tabela em `.data` a partir de `0x31CB700` guarda qwords `0xC0000000|idx` (kind 6 = MethodRef),
stride 8, `idx` crescendo de 2 em 2. Slots vizinhos != mesmo metodo: cada um e uma instanciacao
generica distinta de `Reactive<T>.get_Value`.

---

## 1) POSICAO — `actor+0xE0` (raiz) e `actor+0x170` (cabeca)

| contrato | RVA/offset | ABI | bytes (hex) | call site | confianca |
|---|---|---|---|---|---|
| `actor.raiz` = Transform | `actor+0xE0` | `mov rdi,[r15+0xE0]` ; `rdi=transform`, retorno Vector3 em `xmm0`(x,y)/`xmm1`(z) | `49 8B BF E0 00 00 00` | read em `0x1B7CAF5`, `call 0x2BD059A` em `0x1B7CB07` | confirmado |
| `actor.cabeca` = Transform | `actor+0x170` | `mov rdi,[r14+0x170]` ; mesma ABI | `49 8B BE 70 01 00 00` | read em `0x1B7CAD3`, `call 0x2BD059A` em `0x1B7CAE5` | confirmado |
| `actor.raiz` (2o caminho) | `actor+0xE0` | `mov rdi,[rbx+0xE0]` | `48 8B BB E0 00 00 00` | read em `0x1B80172`, `call 0x2BD059A` em `0x1B8018F` | confirmado |
| cache de posicao (fallback) | `actor+0x2B8` (x,y float) / `+0x2C0` (z float) | `movsd xmm0,[rdi+0x2B8]; movss xmm1,[rdi+0x2C0]` | `F2 0F 10 87 B8 02 00 00 F3 0F 10 8F C0 02 00 00 C3` | getter `0x1B80044` | confirmado (cache; NAO e posicao viva) |
| `Transform.get_position` | `0x2BD059A` | `(rdi=Transform)` -> `xmm0`={x,y}, `xmm1`={z} | `41 56 53 48 83 EC 18 49 89 FE 80 3D` | alvo dos 3 call sites acima | confirmado (`UnityEngine.CoreModule.dll` / `UnityEngine.Transform.get_position`) |

Semantica provada pelo consumidor `0x1B7CA80..0x1B7CB1E`:
`head = get_position(actor+0x170)` -> `xmm0/xmm1`; `root = get_position(actor+0xE0)` ->
`subps xmm0,xmm2` / `subss xmm1,xmm3` = **delta cabeca-raiz**. Isto identifica `+0x170` como
cabeca (filho) e `+0xE0` como raiz (pai), nessa ordem de leitura.

**Caminho melhor?** Para posicao logica/movimento, nao ha caminho gerenciado melhor que o
`Transform` da raiz em `actor+0xE0` (e o que o runtime usa). O cache `+0x2B8` e *write-behind*
(escrito por `0x1B7F204`: `movlps xmm0,0x2b8(rdi); movss xmm1,0x2c0(rdi)`) e pode ficar um frame
atras. Para nome/vida/morte existe sim caminho melhor: a API do jogo (`Player`, tipo
`OE3783E7CC.O614D62D11` em `OB19486754.dll`) — ver secoes 3-5. "Presentation" (Renderer) nao
carrega posicao logica; nao substitui `Transform`.

---

## 2) PLAYER — id do jogador

| contrato | RVA/offset | ABI | bytes (hex) | call site | confianca |
|---|---|---|---|---|---|
| `get_actors` roster | `0x1B44E30` | `[manager+0x70]` span RAX/RDX | `48 8B 7F 70 48 85 FF 74 07 31 F6 E9` | gerenciado | confirmado |
| `get_current` | `0x1B56016` | string/int do slot current | `41 56 53 50 48 89 FB 80 3D` | gerenciado | confirmado |
| `get_current_player_data` | `0x1B5313E` | `[manager+0x58]` -> PlayerData | `41 56 53 48 83 EC 18 49 89 FE` | gerenciado | confirmado |
| player id corrente | `0x1B506E5` | `[manager+0x88]` int | `53 48 89 FB 80 3D` | gerenciado | confirmado |
| `actor.PlayerData` | `actor+0x138` | `mov rax,[rdi+0x138]; test; je` | `48 8B 87 38 01 00 00 48 85 C0` | getter `0x1B77C21` | confirmado |
| `PlayerData.id` int | `PlayerData+0x30` | `movl 0x30(%rax),%ebx` (leitura inline, sem getter) | — | dentro de `0x1B77C21` | confirmado |
| `PlayerData.state` | `PlayerData+0xA8` | `mov rax,[rdi+0xA8]; ret` | `48 8B 87 A8 00 00 00 C3` | getter `0x1B9ADAE` | confirmado |
| wrapper `get_playerId` | `0x162E85F` (`O2510F7A3B`) | `mov rax,[rdi+0x10]; mov eax,[rax+0x30]; ret` | `48 8B 47 10 48 85 C0 74 04 8B 40 30 C3` | 1 caller `0x1676054` | confirmado |
| provider | slot `0x319F888` -> `static_fields+0xB8` -> `+0x8` -> `+0x30` | — | — | — | confirmado |

Fingerprint do getter: `0x1B77C21` = `53 48 8B 87 38 01 00 00 48 85 C0 74 1A 48 8B 7F 60 48 85 FF`.

---

## 3) NOME — nickname (`Reactive<string>`)

| contrato | RVA/offset | ABI | bytes (hex) | call site | confianca |
|---|---|---|---|---|---|
| campo | `state+0x30` `Reactive<string>` | objeto ref | — | getter `0x1B9A6B2` | confirmado |
| getter PlayerData | `0x1B9A6B2` (`O32A179758`) | `mov rax,[rdi+0xA8]; test; je; mov rax,[rax+0x30]; ret` | `48 8B 87 A8 00 00 00 48 85 C0 74 05 48 8B 40 30 C3` | — | confirmado |
| **MethodInfo slot de `get_Value<string>`** | **`0x31CB870`** | qword `0xC0010D8F` (`8F 0D 01 C0 00 00 00 00`) | — | `LEA` em `0x1B30400` e `0x1A93E2F` | confirmado |
| site 1 (String.Concat) | `0x1B30400` | `lea rcx,[rip+0x0169B469] -> rcx=0x31CB870`; `mov rdx,[rcx]`; `rdi=reactive, rsi=out`; `call 0x1ECDE25` (`get_Value`); depois `call 0x2032C2C` = `System.String.Concat` | `48 8D 0D 69 B4 69 01` | `0x1B303F6` (nickname montado em texto) | confirmado |
| site 2 (String.ToLower + op_Equality) | `0x1A93E2F` | `lea rcx,[rip+0x01737A3A] -> rcx=0x31CB870`; `call 0x1ECDE25`; depois `0x2036DD2` = `String.ToLower`, `0x202418D` = `String.op_Equality` | `48 8D 0D 3A 7A 73 01` | `0x1A93E21` (comparacao de nickname) | confirmado |
| wrapper do jogo `get_nickname` | `0x162EC7E` (`O32A179758`) | `mov rax,[rdi+0x10]; ... getter 0x1B9A6B2; get_Value slot 0x31CB870` | `53 48 83 EC 10 48 89 FB 80 3D 04 18 DC 01 00 75` | 2 callers `0x162EAAA`, `0x162F063` | confirmado |

### Comparacao com o slot do team

| slot | endereco | valor | idx | uso |
|---|---|---|---|---|
| team | `0x31CB830` | `0xC0010D7F` (`7F 0D 01 C0 00 00 00 00`) | `0x10D7F` | `Reactive<int>.get_Value` (team em `state+0xC8`) |
| nickname | `0x31CB870` | `0xC0010D8F` (`8F 0D 01 C0 00 00 00 00`) | `0x10D8F` | `Reactive<string>.get_Value` (nickname em `state+0x30`) |
| delta | `+0x40` (8 qwords) | idx +`0x10` | — | mesma tabela, instanciacoes genericas distintas |

---

## 4) VIDA — health (`Reactive<int>`)

| contrato | RVA/offset | ABI | bytes (hex) | call site | confianca |
|---|---|---|---|---|---|
| campo | `state+0x68` `Reactive<int>` | int | — | getter `0x1B9AB37` | provavel (forte) |
| getter PlayerData | `0x1B9AB37` (`O29A78004E`) | `mov rax,[rdi+0xA8]; test; je; movl eax,[rax+0x68]; ret` | `48 8B 87 A8 00 00 00 48 85 C0 74 05 48 8B 40 68 C3` | — | confirmado (campo/getter) |
| `get_Value<int>` slot | `0x31CB830` (o **mesmo** do team int) | — | — | `LEA` em `0x162E8AB`, `0x176C8CD`, `0x1A8D2FB`, `0x1AC65D0` | confirmado |
| wrapper `get_health` | `0x162E872` (`O29A78004E`) | getter -> `get_Value` -> `movl (%rbx),%eax` | `53 48 83 EC 10 48 89 FB 80 3D B1 BD C0 01 00 75` | 0 E8 callers (via vtable/property) | provavel |
| consumidor regen | `0x1A8D315` | `movl (%r14),%eax` ; **`incl %eax`** ; `lea rcx,[0x31CB850]` ; `movl %eax,(%rsi)` ; `call 0x1ECD8BC` (`set_Value`) | `41 8B 06 FF C0 48 8D 0D 2F E5 73 01` | `0x1A8D2EE` | provavel (regen: health += 1) |
| consumidor reset/init | `0x1B3010D` | `lea r14,[0x31CB850]` ; `movl $0,(%rsi)` ; `call 0x1ECD8BC` | `4C 8D 35 3C B7 69 01 49 8B 16 48 8D 74 24 18 C7 06 00 00 00 00` | `0x1B300FF` (health=0) | provavel |
| zero idem | `0x1BB9A0A` / `0x1C4D051` | mesmo padrao: health=0 e `state+0x70`=0 | — | — | provavel |

Observacao: o mesmo slot `0x31CB830` serve team (`state+0xC8`) e health (`state+0x68`) porque
ambos sao `Reactive<int>`; isso **nao** amarra offset a tipo, amarra apenas `T`.
Falta o consumidor exato de dano (`health -= dmg`) nesta varredura; os consumidores achados
sao regen (+1) e reset (=0). Ver `open_questions`.

### Outros ints do mesmo estado (para desambiguar)

`state+0x50`, `+0x60`, `+0x70`, `+0x78`, `+0x80`, `+0xA8`, `+0xB0` tambem usam
`0x31CB830` + `0x1ECDE25` (ints). `state+0x70` e zerado junto com health em
`0x1B30132`..`0x1B3014E` (getter `0x1B9AB65`, set_Value `0x31CB850`).

---

## 5) MORTE — `is_dead` (`Reactive<bool>`)

| contrato | RVA/offset | ABI | bytes (hex) | call site | confianca |
|---|---|---|---|---|---|
| campo | `state+0xE8` `Reactive<bool>` | bool | — | getter `0x1B9ADD5` | provavel |
| getter PlayerData | `0x1B9ADD5` (`OB9AD8C608`) | `mov rax,[rdi+0xA8]; test; je; mov rax,[rax+0xE8]; ret` | `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 E8 00 00 00 C3` | — | confirmado (campo/getter) |
| `get_Value<bool>` slot | `0x31CB7F8` | `0xC0010D71` (`71 0D 01 C0 00 00 00 00`) | — | `LEA` em `0x162E90B`, `0x1A80D52` | confirmado |
| wrapper `get_isDead` | `0x162E8D2` (`OB9AD8C608`) | getter -> bool | `53 48 83 EC 10 48 89 FB 80 3D 9C 1B DC 01 00 75` | 0 E8 callers (via vtable) | provavel |
| consumidor/decisao A | `0x1A8AB84` | `call 0x1B9ADD5` ; `lea rcx,[0x31CB800]` ; `call 0x1ECDD53` (unbox bool) ; `cmpb $0,0xF(%rsp)` | `E8 4C 02 11 00 48 8D 0D 70 0C 74 01 48 8B 11 48 89 C7 4C 89 E6 E8 B5 31 44 00 80 7C` | `0x1A8AB84` | provavel |
| consumidor/decisao B | `0x1A941DD` | mesmo padrao (`get isDead` -> unbox -> `cmpb`), depois le `+0x288`/`+0x48` | — | `0x1A941DD` | provavel |
| `get_Value<bool>` slot alternativo | `0x31CB800` | `0xC0010D73` (`73 0D 01 C0 00 00 00 00`) | — | `LEA` em `0x1A8AB90` | confirmado |

### Sobre o literal "IsDead: {0}" (indice 0x21E3)

O xref unico `0x1C42604` esta dentro de `0x1C42458`, que e um **dump/ToString de enumerador**
(itera uma lista de campos com `movslq`, `addq $0x114`, `cmpq %rcx,%rbx`, `jl` — loop de
serializacao), e nao um getter. Confirmado: o metodo le metadata-usage `0x3192200`,
`0x31B4160`, `0x31B4168` e chama `String`/`StringBuilder`; nao ha `mov rax,[rdi+0xA8]` nem
`Reactive` ali.

**Getter real (provavel):** `PlayerData.get_isDead` = `0x1B9ADD5` (`state+0xE8`), exposto pelo
wrapper `OB9AD8C608` em `0x162E8D2`. A decisao "ator morto" consome esse bool em
`0x1A8AB84` / `0x1A941DD`.

---

## 6) Tabela de semantica dos Transforms do ator

| campo | offset | e | prova |
|---|---|---|---|
| raiz (root) | `actor+0xE0` | Transform usado para posicao de mundo | `0x1B7CAF5` -> `0x1B7CB07`; `0x1B80172` -> `0x1B8018F` |
| cabeca (head) | `actor+0x170` | Transform filho usado para aim/headshot | `0x1B7CAD3` -> `0x1B7CAE5` |
| cache | `actor+0x2B8/+0x2C0` | posicao empacotada (x,y,z), fallback | getter `0x1B80044`, setter `0x1B7F204` |
| delta | — | `head - root` calculado em `0x1B7CB11`..`0x1B7CB1E` | `subps/subss` |

---

## 7) Bloco de fingerprints (pronto para virar teste)

```python
# (addr, expect_hex, label)
FINGERPRINTS = [
 (0x14E1270+0, None, "ELF base da secao il2cpp"),
 (0x1B80044, "F20F1087B8020000F30F108FC0020000C3", "pos cache x,y/z (fallback)"),
 (0x1B7CAF5, "498BBFE0000000", "actor+0xE0 raiz -> Transform"),
 (0x1B7CAD3, "498BBE70010000", "actor+0x170 cabeca -> Transform"),
 (0x1B7CAE5, "E8B03A0501", "call Transform.get_position (cabeca)"),
 (0x1B80172, "488BBBE0000000", "actor+0xE0 raiz (2o caminho)"),
 (0x1B8018F, "E806040501", "call Transform.get_position (raiz)"),
 (0x1B7CB07, "E88E3A0501", "call Transform.get_position (raiz)"),
 (0x2BD059A, "4156534883EC184989FE803D", "UnityEngine.Transform.get_position"),
 (0x1B77C21, "53488B87380100004885C0741A488B7F60", "actor+0x138 -> PlayerData"),
 (0x1B9ADAE, "488B87A8000000C3", "PlayerData+0xA8 -> state"),
 (0x1B9A6B2, "488B87A80000004885C07405488B4030C3", "state+0x30 nickname"),
 (0x31CB870, "8F0D01C000000000", "slot get_Value<string> (0xC0010D8F)"),
 (0x31CB830, "7F0D01C000000000", "slot get_Value<int> team/health (0xC0010D7F)"),
 (0x1B30400, "488D0D69B46901", "LEA site1 -> 0x31CB870"),
 (0x1A93E2F, "488D0D3A7A7301", "LEA site2 -> 0x31CB870"),
 (0x1B9AB37, "488B87A80000004885C07405488B4068C3", "state+0x68 health"),
 (0x1A8D315, "418B06FFC0488D0D2FE57301", "health regen: +1 -> set_Value"),
 (0x1B3010D, "4C8D353CB76901498B16488D742418C70600000000", "health=0 (init)"),
 (0x31CB850, "870D01C000000000", "slot set_Value<int> (0xC0010D87)"),
 (0x1B9ADD5, "488B87A80000004885C07408488B80E8000000C3", "state+0xE8 isDead"),
 (0x31CB7F8, "710D01C000000000", "slot get_Value<bool> (0xC0010D71)"),
 (0x31CB800, "730D01C000000000", "slot unbox bool (0xC0010D73)"),
]
```

---

## 8) Comandos reproduziveis

```bash
IL2=/home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so

# getters triviais do ator (offset -> campo)
llvm-objdump -d --no-show-raw-insn --start-address=0x1B77000 --stop-address=0x1B83000 "$IL2" > actor.asm

# getters do PlayerData (43 metodos em 0x1B86CD1..0x1B9B4F5)
llvm-objdump -d --no-show-raw-insn --start-address=0x1B86C00 --stop-address=0x1B9B600 "$IL2" > pd.asm

# area dos wrappers do jogo (tipo O614D62D11, 0x162E79C..0x162F4F5)
llvm-objdump -d --no-show-raw-insn --start-address=0x162E000 --stop-address=0x1634000 "$IL2" > delegates.asm

# consumidores
llvm-objdump -d --no-show-raw-insn --start-address=0x1A8D2E0 --stop-address=0x1A8D340 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1A8AB70 --stop-address=0x1A8AC00 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B7CA80 --stop-address=0x1B7CB30 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B80140 --stop-address=0x1B801B0 "$IL2"
```

```python
# parser metadata -40 (tabelas 2/14/27/28/29; campos stride 10, metodos stride 30, tipos 76)
import sys; sys.path.insert(0, '/home/gullin/.hermes/cache/scratch/cops-6000.3.29f1')
import lib_ctx as C
m = C.meta40

# 1) getters triviais do ator: RVA <- token, e primeiro campo lido
for x in m.methods_of(m.type(7632)):
    rva, slot, _ = C.elf.method_rva('OA7F38CD5D.dll', x['token'])

# 2) slot table em .data (0x31CB700+): qwords 0xC0000000|idx
for va in range(0x31CB830, 0x31CB880, 8):
    print(hex(va), hex(C.elf.read_u64_va(va)))
# 0x31cb830 -> 0xc0010d7f  (team, Reactive<int>)
# 0x31cb870 -> 0xc0010d8f  (nickname, Reactive<string>)

# 3) LEAs que carregam esses slots: busca byte a byte por 48 8d ?? <disp32>
#    alvo = endereco_da_instrucao + 7 + disp
```

---

## 9) Resumo por contrato

| contrato | offset/RVA | valor | confianca |
|---|---|---|---|
| POSICAO raiz | `actor+0xE0` | Transform, getter `0x2BD059A` via `0x1B7CB07`/`0x1B8018F` | confirmado |
| POSICAO cabeca | `actor+0x170` | Transform, getter `0x2BD059A` via `0x1B7CAE5` | confirmado |
| POSICAO cache | `actor+0x2B8/0x2C0` | fallback, getter `0x1B80044` | confirmado |
| PLAYER id | `PlayerData+0x30` | int (inline em `0x1B77C21`) | confirmado |
| PLAYER data | `actor+0x138` | PlayerData (`0x1B77C21`) | confirmado |
| NOME campo | `state+0x30` | `Reactive<string>` (getter `0x1B9A6B2`) | confirmado |
| NOME get_Value slot | `0x31CB870` | `0xC0010D8F` | confirmado |
| VIDA campo | `state+0x68` | `Reactive<int>` (getter `0x1B9AB37`) | provavel (forte) |
| VIDA get_Value slot | `0x31CB830` | `0xC0010D7F` (compartilhado com team int) | confirmado |
| VIDA wrapper | `0x162E872` | `O29A78004E` get_health | provavel |
| MORTE campo | `state+0xE8` | `Reactive<bool>` (getter `0x1B9ADD5`) | provavel |
| MORTE get_Value slot | `0x31CB7F8` | `0xC0010D71` | confirmado |
| MORTE wrapper | `0x162E8D2` | `OB9AD8C608` get_isDead | provavel |

## 10) O que NAO foi confirmado (nao inventar)

- `state+0x68` como *health* (e nao kills/score): provado por regen `+1` e reset `=0`, mas
  ainda falta um consumidor de dano explicito (`-dmg`) ou o HUD com o rotulo "Health".
- `state+0xE8` como *is_dead*: provado como bool que decide branch
  (`0x1A8AB84`/`0x1A941DD`), mas o literal "IsDead: {0}" so aparece no dump/enumerador
  `0x1C42458`; falta achar o `Debug.Log`/`HUD` que consome esse bool com esse literal.
- Nome exato (string) dos campos: metadata `-40` esta com nomes hasheados; identificacao foi
  feita por offset + consumidor, nao por `name`.