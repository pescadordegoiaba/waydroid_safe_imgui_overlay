# STATIC_RE_MAP_V28 — RVAs pendentes (libil2cpp 6000.3.29f1, sha ac4084e4)

Convencao: RVA == VA, secao `il2cpp` em 0x14E1270. Metadados `-40` (nomes hasheados).
Toda linha "confirmado" tem prologue em bytes + call site. Fonte: disassembly da lib instalada.

## 1) MatchManager (tipo `OB19486754.dll` / `OE3783E7CC.O6819A0362`, 109 metodos)

| constante | RVA | bytes prologue | prova | confianca |
|---|---|---|---|---|
| RVA_MATCH_MANAGER_CTOR | 0x17E8445 | `55 41 56 53 48 83 EC 10 48 89 FB` | cria Reactive<bool> em +0xD8/+0xE0, copia `[TypeInfo(0x31AA398)+0xB8][0]` -> +0xE8, `call 0x1F0F823(this,[0x31CE718])`; espelha ctor antigo 0x16FD3E4 com +8 de deslocamento | confirmado |
| RVA_MATCH_START_MATCHMAKING | 0x17E4425 | `55 53 50 89 F5 48 89 FB` | `cmpq $0,0x40(%rbx)`; `call 0x17E51A7` (SetIsMatchmaking) com esi=0 e esi=1; `call 0x1AE920B`; `call 0x17E79B6(this)` + `call 0x1BDB7D1(obj,0)` (StartCoroutine); literal `MatchManager.StartMatchmaking() - continue {0}` em 0x17E4436/0x17E4461 | confirmado |
| (aux) SetIsMatchmaking | 0x17E51A7 | `53 50 48 89 FB ...` (grava this+0x28 e Reactive<bool> em this+0xD8 via 0x1ECD8BC) | chamado 2x por StartMatchmaking | confirmado |
| (aux) StartMatchmakingRoutine | 0x17E79B6 | — | retorno passado a StartCoroutine 0x1BDB7D1 | provavel (forte) |
| (aux) wrapper estatico | 0x17E441B | `BF 01 00 00 00 E9 63 2E 00 00` | `mov $1,%edi; jmp 0x17E7288` (overload sem args) | confirmado |
| RVA_MATCH_MANAGER_GET_INSTANCE | — | — | NAO CONFIRMADO: o shape antigo (`lea slot; mov rdi,[rax]; pop rax; jmp`) nao aparece na faixa do tipo; nao ha getter estatico de static field no tipo. Nao reutilizar 0x16EE3CD. H1: wrapper estatico fora da classe (helper tipo `Singleton<T>.Instance`) — 160 candidatos de shape, nenhum em 0x17Exxxx. H2: instancia vem pelo provider ja usado pelo runtime (slot 0x319F888 -> static_fields+0xB8 -> +0x8 -> +0x30) | nao confirmado |

## 2) Roster / registro de ator

| constante | RVA | bytes prologue | prova | confianca |
|---|---|---|---|---|
| RVA_REGISTER_ACTOR | 0x1B53B52 | `55 41 57 41 56 41 55 41 54 53 48 81 EC C8 00 00 00` | call site 0x1B53D7C `E8 C7 60 F9 FF` -> 0x1AE9E48 (Add dupla chave do mapa manager+0x70), args (esi=chaveB, edx=chaveA, rcx=PlayerData, r8=0) | confirmado |
| (nao usar) Add interno | 0x1AE9E48 | — | e o Add do mapa, nao o nivel de jogo | confirmado |

## 3) Ator: player id

| constante | RVA | bytes | prova | confianca |
|---|---|---|---|---|
| RVA_ACTOR_PLAYER_DATA (aux) | 0x1ABBF55 | `48 8B 87 38 01 00 00 C3` | getter de PlayerData (actor+0x138) do tipo base `O003DC937E`; sem null-check | confirmado |
| RVA_ACTOR_PLAYER_ID | — | — | NAO CONFIRMADO. Nao existe getter `actor->id`: o unico site `actor+0x138 -> pd+0x30` e 0x1B77C21 = **IsLocal** (`53 48 8B 87 38 01 00 00 48 85 C0 74 1A 48 8B 7F 60 48 85 FF 74 11 8B 58 30 31 F6 E8 A4 8A FD FF 39 C3 0F 94 C0 5B C3`), devolve bool. Manter inline `actor+0x138 -> pd+0x30` | nao confirmado |

## 4) PlayerData: dead (state+0xE8) e health (state+0x68)

| constante | RVA | bytes | prova | confianca |
|---|---|---|---|---|
| RVA_ACTOR_DEAD | 0x1B9ADD5 | `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 E8 00 00 00 C3` | devolve o **Reactive<bool>** de state+0xE8 (nao o bool); chamado de 0x1A8AB84, 0x1A941DD, 0x1B4F17A (ator), 0x1C3D039; o ctor do state (0x1BBBE10) inicializa +0xE8 = false; PlayerData .ctor grava +0xE8 a partir de um bool (0x1B9B023 `mov rdi,[rax+0xE8] / 8A 84 24 80 00 00 00 / E8 ...`) | campo/ getter confirmado; semantica is_dead provavel (forte) |
| (aux) state+0xF8 bool | 0x1B9AE05 | `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 F8 00 00 00 C3` | terceiro bool do state; NAO usar como dead sem teste | provavel |
| RVA_HEALTH_VALUE | 0x1B9AB37 | `48 8B 87 A8 00 00 00 48 85 C0 74 05 48 8B 40 68 C3` | devolve o **Reactive<int>** de state+0x68; consumidor regen +1 em 0x1A8D2A2 (`41 8B 06 FF C0 48 8D 0D 2F E5 73 01` -> set_Value 0x1ECD8BC, slot 0x31CB850); reset =0 em 0x1B30015; leituras em 0x1AC5491/0x1AC65BF; wrapper get_health 0x162E8A1 (tipo Player O614D62D11) | campo/getter confirmado; semantica health provavel (forte) |
| (nota) state ctor | 0x1BBBE10 | — | inicializa +0x30/+0x38 string, +0x40 bool=1, +0x48 bool=0, +0x50..+0x68.. int=0; **+0x68 default 0** (nao 100) -> nao prova health por default | confirmado |

## 5) Error 8720

| constante | valor | prova | confianca |
|---|---|---|---|
| SLOT_ERROR8720_GLOBAL_CLASS | 0x319E1F8 | 0x15AE40E (`Update` de `OE911A0AA9`): `lea 0x319E1F8; mov rax,[rax]; mov rax,[rax+0xB8]; cmpq $0,(%rax); movb 0x21(%rbx),%al; cmpb $0x2,%al` -> 0x15AE6DB monta `System.Exception` (literal slot 0x3206AE0 + 0x31D14A0) e lanca | confirmado |
| SLOT_ERROR8720_SOURCE_CLASS | — | NAO CONFIRMADO: nao localizei a leitura `TypeInfo->static_fields[0]` que alimenta o setter (H1: 0x319C678, statics lidos em 0x15AE528; H2: slot anterior no mesmo Update) | nao confirmado |

## 6) Bomba / C4

| constante | valor | prova | confianca |
|---|---|---|---|
| RVA_BOMB_UPDATE | — | NAO CONFIRMADO. Literais `BombLogic.*` so aparecem em blocos de init de metadata (nao dao xref para o metodo). H1: achar o slot do literal por encoded 0xA0xxxxxx e depois o uso; H2: o estado da bomba chega por evento (`OnNetworkBombDeployed`) | nao confirmado |

## 7) Tabela pronta para o codigo (constante = valor)

```cpp
constexpr std::uintptr_t RVA_MATCH_MANAGER_CTOR          = 0x17E8445; // confirmado
constexpr std::uintptr_t RVA_MATCH_START_MATCHMAKING     = 0x17E4425; // confirmado
constexpr std::uintptr_t RVA_MATCH_SET_IS_MATCHMAKING    = 0x17E51A7; // confirmado (aux)
constexpr std::uintptr_t RVA_MATCH_START_MM_ROUTINE      = 0x17E79B6; // provavel (forte)
constexpr std::uintptr_t RVA_MATCH_START_MM_STATIC       = 0x17E441B; // confirmado (aux)
constexpr std::uintptr_t RVA_MATCH_MANAGER_GET_INSTANCE  = 0;        // NAO CONFIRMADO
constexpr std::uintptr_t RVA_REGISTER_ACTOR              = 0x1B53B52; // confirmado
constexpr std::uintptr_t RVA_ACTOR_PLAYER_DATA           = 0x1ABBF55; // confirmado (aux)
constexpr std::uintptr_t RVA_ACTOR_PLAYER_ID             = 0;        // NAO CONFIRMADO (usar inline +0x138/+0x30)
constexpr std::uintptr_t RVA_ACTOR_DEAD                  = 0x1B9ADD5; // provavel (forte)
constexpr std::uintptr_t RVA_HEALTH_VALUE                = 0x1B9AB37; // provavel (forte)
constexpr std::uintptr_t RVA_BOMB_UPDATE                 = 0;        // NAO CONFIRMADO
constexpr std::uintptr_t SLOT_ERROR8720_GLOBAL_CLASS     = 0x319E1F8; // confirmado
constexpr std::uintptr_t SLOT_ERROR8720_SOURCE_CLASS     = 0;        // NAO CONFIRMADO
```

### Regras de uso
- `RVA_ACTOR_DEAD` e `RVA_HEALTH_VALUE` devolvem **objetos Reactive**, nao o valor: precisa do
  `get_Value` (int 0x31CB830 / bool 0x31CB7F8 via 0x1ECDE25) como o runtime ja faz.
- Ler `state+0xE8` / `state+0x68` direto (pd+0xA8 -> +0xE8 / +0x68) continua valido e mais barato;
  o getter so agrega o null-check do state.
- `RVA_REGISTER_ACTOR` (0x1B53B52) exige `this` = manager do roster (o mesmo de get_actors).
