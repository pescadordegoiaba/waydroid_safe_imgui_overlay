# RUNTIME_ANALYSIS_V28 — leitura viva da partida (somente leitura)

Processo: **353515** (`ent.criticalops`, NSpid 13589), sem runtime injetado
(`libwaydroid_v25_runtime` ausente do maps), UnityMain ativo (26.9% CPU).
Acesso: `/proc/353515/mem` (read-only, root), heap scan por `klass->name`,
`Il2CppFieldInfo` em runtime, `objdump` do .so instalado.

**libil2cpp base = 0x7f0a45bba000** (correcao importante: nao `...be000`).
Regra usada: `addr = base + page_align(p_offset) + (p_vaddr - p_offset)`.
Com `...bba000` a prologue de `Transform.get_position` em `+0x2BD059A` casa byte a byte
com o arquivo e o slot `0x33FFFB0` contem `0x7f0a4d871a6e` (libunity). Com `...be000`
o mesmo slot devolve `0x0101010101` (fill) — base errada por 0x4000 invalida qualquer
ponteiro de icall/estatico.

## 1. Manager: cadeia do provider confirmada

```
[0x7f0a45bba000+0x319F888] = 0x7f0a12a8dc40
   +0xB8 -> 0x7f09aba34410     (static_fields)
   +0x008 -> 0x7f09a632cea0 [OD58C7AFCA]
   +0x030 -> 0x7f09a6d78800 [OFEF957E32]   <= MANAGER
```
O mesmo ponteiro foi achado de forma independente varrendo o heap por um objeto cujo
`+0x70` fosse o mapa `O55F2D63A7` (3 refs, so uma com klass legivel). Caminho alternativo
curto, util no hook: **`actor+0x60 == manager`** (verificado em 3 atores).

`OFEF957E32` e a classe dona de `get_actors 0x1B44E30`, `get_current 0x1B56016`,
`get_current_player_data 0x1B5313E` e do getter de id corrente `0x1B506E5`
(confirmado por `info_rva` → `OA7F38CD5D.dll :: OFEF957E32.*`).

Campos vivos do manager: `+0x48` = `O003DC937E[]` cap 20 (owners), `+0x58` = map
id→PlayerData (`OFA2099E6B`2`, `+0x10 PlayerData[]`, `+0x18 Entry[]`, `+0x28 count`),
`+0x70` = roster, `+0x80` = float `-1.0`, `+0x88` = holder do id corrente, `+0xB0` = int.

## 2. Roster (mapa `O55F2D63A7`, objeto 0x7f09a6dca3c0)

| campo | tipo (runtime FI) | leitura |
|---|---|---|
| +0x10 | `O90A9307B0[]`/Actor[] | array A, chave `actor+0xB8` |
| +0x18 | int[] | chaves A (`i32(actor+0xB8)`) |
| +0x20 | Actor[] | array B, chave `PlayerData.id` |
| +0x28 | int[] | chaves B (`i32(pd+0x30)`) |
| +0x30 | int | count |

Prova elemento a elemento (count=5): `i32(actor+0xB8) == int[](+0x18)` em 5/5 e
`i32(pd+0x30) == int[](+0x28)` em 5/5. Exemplos: actor `0x7f094e4181c0` id 260335538
key 2490536; actor `0x7f094cfa2c40` id 187664530 key 3866753.
`actor+0xB8` e **int**; lido como float da denormal (`3.49e-39`), o que explica
qualquer confusao anterior.

## 3. Ator `O9E96F55F8` (7 campos proprios +0x17C..+0x19C)

Hierarquia: `O9E96F55F8` → `O003DC937E` (58 campos ate +0x178) → `MonoBehaviour` →
`Behaviour` → `Component` → `Object`. Offsets vivos:

| offset | valor observado | classe |
|---|---|---|
| +0x60 | 0x7f09a6d78800 | `OFEF957E32` (manager) |
| +0x110 | array cap 11 | `O90A9307B0[]` (hitboxes) |
| +0x120 | 0x7f09a63900e0 | `OBB3232D36` |
| +0x128 | 0x7f094e5a57c0 | `CapsuleCollider` |
| +0x130 | 0x7f09a0707180 | `O3535543F6` |
| +0x138 | 0x7f09a652fa80 | `OC7478F9D0` (PlayerData) |
| +0xE0 | 0x7f094e5a5240 | `Transform` (raiz) |
| +0x170 | 0x7f094cdeb380 | `Transform` (cabeca) |
| +0x17C/17D/17E/198 | bools; em uma amostra so **um** ator tinha +0x17D=1 | — (candidato `isLocal`) |
| +0x19C | float 0.000106812 em todos | — |

Hitbox entry (`actor+0x110` → array): `+0x20` = bodyPart **int** (0,1,2,3,4,5),
`+0x28` = geometry `O55D10FF5E`, `+0x30` = **o proprio ator** (owner),
`geometry+0x20` = Vector3 center `(0,0,0)` no lobby, `geometry+0x38` = `Transform`.

## 4. PlayerData `OC7478F9D0` e state `O8AD0E25C2`

`pd+0x30` = **int** id; `pd+0xA8` = state `O8AD0E25C2` (27 campos `Reactive<T>` de
+0x30 a +0x100). Tipos por campo obtidos do `Il2CppFieldInfo` (klass+0x80):

```
+0x30 gen<string>  +0x38 gen<string>  +0x40/0x48 gen<byte>
+0x50 gen<int>     +0x58 gen<long>    +0x60/0x68/0x70/0x78/0x80 gen<int>
+0x88/0x90 gen<long>  +0x98/0xA0 gen<bool>  +0xA8..0xC0 gen<int>
+0xC8 gen<int>  (getter team 0x1B870A7)
+0xD0/0xD8 gen<byte>  +0xE0 gen<int[][]>  +0xE8 gen<bool> (getter 0x1B9ADD5)
+0xF0/0xF8 gen<byte>  +0x100 gen<bool>
```

Valor do `Reactive<T>`: `get_Value 0x1ECDE25` = `movups 0x18(%r13)` + `mov 0x28(%r13)` +
memcpy(sizeof(T)) → **valor inline em +0x18**. Provado com `state+0x30` (string):
`+0x18` aponta para objeto `String` e lemos `'John Wick-Sniper'`, `'Mestre_geovane'`,
`'Brxnu____ sx'`, `'sjhdhr7itjjfbfb'`.

## 5. Valores vivos (exemplos reais, snapshot 14:51–14:57)

```
actor              id           nick
0x7f094a6988c0     240543810    Tizi912
0x7f094e5a6000     256729434    nyc capa 22 2
0x7f0949a56e00     229270320    Mestre_geovane
0x7f0949a56000     209895728    Fuma 1
0x7f094e5a6380     256789912    GuiIhermy
```
- **id**: estavel por ator e unico; tambem validado contra o getter de id corrente
  (260963698 → `PlayerData 0x7f094bfe11c0` com `pd+0x30 = 260963698`).
- **nick**: legivel, UTF-16 em `String (+0x10 len, +0x14 data)`.
- **team (+0xC8) = 0, hp (+0x68) = 0, dead (+0xE8) = 0** em **todos** os atores e em
  **todas as 41 instancias de PlayerData**. Nao sao offsets errados: os mesmos objetos
  devolvem id e nick corretos. O count do roster oscilou 15→8→6→3→2→1→14 em 8 min, todas
  as instancias de `O57712C489` tem `+0x2B8=(0,0,0)`: **o jogo nao estava em partida**
  (lobby/fila) durante a janela. Sem partida nao houve dano nem morte para correlacionar.
- **posicao**: NAO observada numericamente. Ver §6.

## 6. `+0x2B8` nao e posicao do ator (achado que corrige o AGENTS.md)

- Ultimo campo da hierarquia do ator: `+0x19C`. O proximo header de objeto esta em
  `actor+0x1C0` (e outro ator em `+0x380` → tamanho 0x1C0). Portanto `actor+0x2B8` esta
  **fora do objeto**: le memoria do objeto vizinho. Isso explica `(0,0,-1)`,
  `+0x2C0=(-1,0,0)` e as denormals observadas.
- O getter `0x1B80044` (`movsd 0x2b8(%rdi),%xmm0; movss 0x2c0(%rdi),%xmm1; ret`) pertence a
  classe **`O57712C489`** (50 campos, `+0x2B8` declarado, instancias ≥ 0x320 bytes), nao ao
  ator do roster.
- Fonte real de posicao: `Transform` em `+0xE0`/`+0x170` via `0x2BD059A`, que le `[tr+0x10]`
  (objeto nativo) e chama o ponteiro de icall resolvido em `base+0x33FFFB0` =
  `0x7f0a4d871a6e` (libunity RVA 0x5CDA6E → `call 0x7BAD10`). **Nao chamei** o getter
  (risco de injetar chamada em processo vivo); por isso nao ha valor numerico de posicao
  nesta rodada.

## 7. Pendentes: o que fecha e o que nao fecha

| pendente | veredito nesta rodada |
|---|---|
| RVA_ACTOR_PLAYER_ID | **fechado**: `actor+0x138 -> pd+0x30 (int)`, validado contra o indice por id e contra o getter de id corrente |
| RVA_MATCH_MANAGER (caminho) | **fechado no runtime**: slot 0x319F888 → +0xB8 → +0x8 → +0x30 = manager; atalho `actor+0x60` |
| owner das hitboxes | `manager+0x48` = `O003DC937E[]` cap 20 (populado); `*(manager+0x38)+0x48` vazio (cap 0); por ator `actor+0x110` |
| state+0xC8 = team | tipo e getter (`0x1B870A7`) confirmados; **valor nao observado** (0 em todos, lobby) |
| state+0xE8 = dead | tipo bool + getter `0x1B9ADD5` confirmados; **transicao nao observada** (lobby) |
| state+0x68 = vida | tipo `Reactive<int>` confirmado; **semantica nao confirmada** por valor. Nao existe getter `pd+0xA8 -> +0x68`; candidatos em `0x1B9AB09/0x1B9AB20/0x1B9AB37` |
| RVA_HEALTH_VALUE / RVA_ACTOR_DEAD | nao fechados (nada de valor vivo); getters existentes sao `0x1B870A7` (0xC8) e `0x1B9ADD5` (0xE8) |
| posicao viva | nao provada numericamente; `+0x2B8` descartado como campo do ator |

## 8. Notas para quem aplicar no codigo

1. Corrigir a base para `base = map_start - 0x12C4000` (ou `- 0x30A5000` no segmento rw com
   o bias de 0x4000) — um erro de 0x4000 invalida slots de icall.
2. `plausible_ptr` do ator: usar limite de tamanho 0x1C0; qualquer leitura em `+0x2B8`
   deve ser removida do fallback (le memoria alheia).
3. `get_current` só devolve ator se o id corrente estiver no roster; na janela observada o
   id corrente (260963698) tinha PlayerData no map `+0x58` mas **nao** estava no roster
   (count 1..3) — reforca a regra de nao depender de local_pos para publicar.
4. Hitbox: `entry+0x30` e o **owner** (ator), nao a definicao; `entry+0x20` e o bodyPart int.
