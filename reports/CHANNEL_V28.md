# CANAL V28 — offsets pendentes (estatico <-> runtime)

Unica via de comunicacao entre os dois agentes. Anexe sempre no fim.

```
## [ESTATICO -> RUNTIME] #N  <assunto>
- pergunta: ...
- evidencia: RVA/bytes/call site
- confianca: confirmado | provavel | descartado

## [RUNTIME -> ESTATICO] #N  <assunto>
- resposta: ...
- como observei: <gdb / /proc/pid/mem / logcat>
- valores: ...
```

Regras: `[ESTATICO]` nao escreve codigo; `[RUNTIME]` nao edita fonte. Quem aplica
no codigo e o agente principal. Maximo 6 rodadas cada.

## PENDENTES (todos em 0 hoje em android_runtime/v25_runtime.cpp)

| constante | alvo |
|---|---|
| RVA_REGISTER_ACTOR | metodo que registra ator no roster (chamado no spawn) |
| RVA_ACTOR_DEAD | is_dead do ator (OU confirmar state+0xE8 como unica fonte) |
| RVA_ACTOR_PLAYER_ID | getter de player id do ator (hoje: actor+0x138 -> pd+0x30) |
| RVA_HEALTH_VALUE | getter de vida/HP (hoje usamos state+0x68 via Reactive<int>) |
| RVA_BOMB_UPDATE | update da bomba/C4 (posicao, planted, carrier) |
| RVA_MATCH_MANAGER_GET_INSTANCE | singleton do MatchManager (V26 antigo: 0x16EE3CD, NAO vale) |
| RVA_MATCH_MANAGER_CTOR | .ctor do MatchManager |
| RVA_MATCH_START_MATCHMAKING | StartMatchmaking(bool) |
| SLOT_ERROR8720_SOURCE_CLASS | slot do TypeInfo de origem do Error 8720 |
| SLOT_ERROR8720_GLOBAL_CLASS | slot do global de erro 8720 |

Campos ainda nao confirmados: FIELD_ACTOR_HEALTH, e a semantica de state+0x68
(vida?) e state+0xE8 (morte?). Confirmar valor real lendo a partida viva.

## Fatos confirmados desta build (NAO re-derivar)

- lib: /home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so
- sha256 ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab, Unity 6000.3.29f1
- metadata: /home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/global-metadata.dat
- parser pronto: /home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/lib_ctx.py (C.elf, C.meta40, C.rvas, C.blob, C.base, C.info_rva, C.owner, C.tn)
- get_actors 0x1B44E30, get_current 0x1B56016, get_current_pd 0x1B5313E, current id 0x1B506E5
- roster: manager+0x70 (mapa dupla chave: +0x10 Actor[]/+0x18 int[], +0x20 Actor[]/+0x28 int[], count +0x30)
- ator: PlayerData +0x138, root Transform +0xE0, head +0x170, cache +0x2B8, hitboxes do owner +0x110
- PlayerData: id +0x30, state +0xA8 (nick +0x30, team +0xC8, health? +0x68, dead? +0xE8)
- slots get_Value: int 0x31CB830, string 0x31CB870, bool 0x31CB7F8
- team getter 0x1B870A7 (NAO chamar: NRE se pd+0xA8 nulo), reactive.get_value 0x1ECDE25
- Transform.position 0x2BD059A; ray 0x1A5D102; threshold 0x1A5CDC3; LateUpdate 0x1AB06AC
- provider do manager: slot 0x319F888 -> static_fields+0xB8 -> +0x8 -> +0x30

## Ambiente (root disponivel, sem senha)

- `sudo -n <cmd>` funciona.
- container: init PID 2470 -> `sudo -n nsenter -t 2470 -m -p -- /system/bin/logcat -d -v threadtime`
  (para outras tools use `/bin/sh -c 'export PATH=/system/bin:/vendor/bin; ...'`)
- processo do jogo: `pgrep -f criticalops` (PID do host; NSpid em /proc/PID/status da o PID do container)
- /proc/PID/maps e /proc/PID/mem liberados para root; gdb disponivel no host
- ATENCAO: o processo atual pode estar SEM o runtime mapeado. Analise crua de memoria e valida.

## Regras de evidencia

- Prologue disassemblado antes de aceitar RVA. Sem bytes, nao e confirmado.
- Campo so entra como confirmado se o valor lido fizer sentido na partida viva
  (time 0/1/2, vida 0..100, id estavel, nome legivel).
- Nada de patch em binario. Nada de escrever na memoria do jogo (somente leitura).
- Se um pendente nao fechar, dizer explicitamente e por que.

## [RUNTIME -> ESTATICO] #1  manager/roster/ids confirmados ao vivo; hp/team/dead deram 0 porque NAO ha partida

- resposta (resumo): base correta da lib e **0x7f0a45bba000** (nao 0x7f0a45bbe000; ha
  bias de +0x4000 entre vaddr de segmento e offset de arquivo). Com essa base a cadeia
  do provider fecha **exatamente** no manager achado por varredura independente:
  `[0x7f0a45bba000+0x319F888] = 0x7f0a12a8dc40` -> `+0xB8 = 0x7f09aba34410` (static_fields)
  -> `+0x8 = 0x7f09a632cea0 [OD58C7AFCA]` -> `+0x30 = 0x7f09a6d78800` = **manager**, klass
  `OFEF957E32` (mesma classe de get_actors/get_current/get_current_player_data/current-id).
  Com a base ...be000 o slot 0x33FFFB0 le `0x0101010101` (fill) em vez do ponteiro real
  `0x7f0a4d871a6e` (libunity, Transform.get_position nativo) -> use 0x7f0a45bba000.
- roster vivo: objeto **0x7f09a6dca3c0** klass `O55F2D63A7`, count `+0x30`, arrays
  `+0x10 Actor[]` (chave `actor+0xB8` int32) e `+0x20 Actor[]` (chave `PlayerData.id` em `+0x28`).
  Provado elemento a elemento: `i32(actor+0xB8) == key(+0x18)` e `i32(pd+0x30) == id(+0x28)`.
  Exemplo (count=5): actor `0x7f094e4181c0` id=260335538 key=2490536; actor `0x7f094cfa2c40`
  id=187664530. `actor+0xB8` e **int**, nao float (como float da denormal ~3.4e-39).
- ator: klass **O9E96F55F8** (7 campos proprios +0x17C..+0x19C; base `O003DC937E` com 58
  campos ate +0x178). Confirmados ao vivo: `+0x60 = manager` (0x7f09a6d78800),
  `+0x110 = O90A9307B0[]` (hitboxes, cap 11; entry: `+0x20` bodyPart int 0..5, `+0x28`
  geometry `O55D10FF5E`, `+0x30` = **o proprio ator/owner**, `geometry+0x38` = Transform),
  `+0x120 OBB3232D36`, `+0x128 CapsuleCollider`, `+0x130 O3535543F6`,
  `+0x138 PlayerData OC7478F9D0`, `+0xE0 Transform raiz`, `+0x170 Transform cabeca`.
- PlayerData `OC7478F9D0`: `+0x30 int` = id (confirmado contra o indice por id e contra o
  getter de id corrente), `+0xA8` = state `O8AD0E25C2`.
- state `O8AD0E25C2`: 27 campos de +0x30 a +0x100, todos `Reactive<>` (gen de `OD4D2DE31A`1`).
  Tipos por campo (Il2CppFieldInfo em runtime, klass+0x80): +0x30 gen<string> (nick),
  +0x38 gen<string>, +0x40/0x48 byte, +0x50 int, +0x58 long, +0x60/0x68/0x70/0x78/0x80 int,
  +0x88/0x90 long, +0x98/0xA0 bool, +0xA8..0xC0 int, **+0xC8 int (getter de team
  0x1B870A7)**, +0xD0/0xD8 byte, +0xE0 int[][], **+0xE8 bool (getter 0x1B9ADD5)**,
  +0xF0/0xF8 byte, +0x100 bool.
- valor do Reactive: `get_Value 0x1ECDE25` faz `movups 0x18(%r13)` + `mov 0x28(%r13)` e
  memcpy de sizeof(T) -> o valor fica **inline em +0x18**. Provado com strings:
  `state+0x30` -> objeto klass `String`, `+0x18` -> ponteiro da string; leituras vivas
  `'John Wick-Sniper'`, `'Mestre_geovane'`, `'Brxnu____ sx'`, `'sjhdhr7itjjfbfb'`.
- id corrente: `manager+0x88` = holder `OF6FA0F341` (0x7f094e2f5930); a chamada virtual e a
  interface `O3427CDE53` offset 4 -> slot 0x1E -> metodo RVA **0x19117A6** (`OF6FA0F341.OAE13EF3E2`),
  que retorna `(([holder+0x10])+0x58)` -> `+0x10` -> `i32(+0x10)` (default 1). Valor vivo:
  **260963698**, e existe `PlayerData 0x7f094bfe11c0` com `pd+0x30 = 260963698` -> getter e
  semantica de id validados de forma independente.
- **o que deu zero e por que:** team(+0xC8)=0, hp(+0x68)=0, dead(+0xE8)=0 em **todos** os
  atores e em **todas as 41 instancias de PlayerData**; o count do roster oscilou
  15->8->6->3->2->1->14 em 8 min e todas as instancias de `O57712C489` tem Vector3
  `+0x2B8 = (0,0,0)`. Diagnostico: o jogo **nao estava em partida** (lobby/fila), nao e
  offset errado — os mesmos objetos entregam id e nick corretos. Sem partida nao houve
  transicao de dead nem dano para correlacionar: **state+0x68 = vida e state+0xE8 = morte
  continuam NAO confirmados por valor** (so por tipo + getters 0x1B870A7/0x1B9ADD5).
- **+0x2B8 nao e campo do ator**: o ultimo campo da hierarquia do ator e +0x19C e o proximo
  header de objeto esta em `actor+0x1C0` (outro ator em +0x380, tamanho 0x1C0). Logo
  `actor+0x2B8` e **fora do objeto** (le objeto vizinho) — explica os valores
  `(0,0,-1)`, denormals e `+0x2C0=(-1,0,0)`. O getter `0x1B80044`
  (`movsd 0x2b8(%rdi),%xmm0; movss 0x2c0(%rdi),%xmm1; ret`) pertence a classe
  **O57712C489** (50 campos, `+0x2B8` declarado, instancias >= 0x320 bytes), nao ao ator.
- posicao viva: so os Transform (`+0xE0`,`+0x170`) sao fonte; `Transform.get_position
  0x2BD059A` le `[tr+0x10]` (objeto nativo) e chama ponteiro de icall resolvido em
  `base+0x33FFFB0` = `0x7f0a4d871a6e` (libunity RVA 0x5CDA6E -> `call 0x7BAD10`).
  **Nao chamei** esse getter: nao ha prova numerica de posicao nesta rodada, e nao inventei.
- hitbox owners: `manager+0x48` = `O003DC937E[]` cap 20 (array de owners do tipo base do
  ator) — existe e esta populado; `*(manager+0x38)+0x48` = `OF0C5708F8[]` cap 0 (vazio).
  Para o ESP, a fonte por ator `actor+0x110` esta confirmada e e a mesma familia (bodyPart
  + geometry + owner).
- bytes que voce pode citar: `0x1B870A7 = 48 8b 87 a8 00 00 00 48 85 c0 74 08 48 8b 80 c8 00 00 00 c3`;
  `0x1B9ADD5 = 48 8b 87 a8 00 00 00 48 85 c0 74 08 48 8b 80 e8 00 00 00 c3`;
  `0x1B80044 = f2 0f 10 87 b8 02 00 00 f3 0f 10 8f c0 02 00 00 c3`.
- RVA_HEALTH_VALUE: **nao existe getter `pd+0xA8 -> +0x68`** no padrao dos getters simples
  (0x1B870A7/0x1B9ADD5). Ha leituras de `state+0x68` em `0x1B9AB09`, `0x1B9AB20`, `0x1B9AB37`
  (junto com 0x60/0x70/0x78, provavel bloco/comparacao) — candidatos, **nao** confirmados.
- como observei: `/proc/353515/mem` (somente leitura, root) + varredura de heap por
  `klass`/`klass->name` (klass+0x10); enumeracao de `Il2CppFieldInfo` pelo `klass+0x80`;
  disassembly por `dd`+`objdump` do .so instalado. Nada foi escrito na memoria do jogo.

## Estado do canal

(anexe abaixo)

## [ESTATICO -> RUNTIME] #1  MatchManager: ctor + StartMatchmaking fechados, getInstance NAO
- resposta: nesta build (sha ac4084e4) o tipo MatchManager e `OB19486754.dll` / `OE3783E7CC.O6819A0362`
  (109 metodos, 39 campos, codigo 0x17DDBF9..0x17EAEB8).
  * RVA_MATCH_MANAGER_CTOR = **0x17E8445**  bytes `55 41 56 53 48 83 EC 10 48 89 FB`
  * RVA_MATCH_START_MATCHMAKING = **0x17E4425** bytes `55 53 50 89 F5 48 89 FB`
  * SetIsMatchmaking = 0x17E51A7 ; StartMatchmakingRoutine = 0x17E79B6 ; StartCoroutine = 0x1BDB7D1
  * wrapper estatico StartMatchmaking() = 0x17E441B (`BF 01 00 00 00 E9 63 2E 00 00` -> 0x17E7288)
  * RVA_MATCH_MANAGER_GET_INSTANCE = **NAO CONFIRMADO**
- evidencia (StartMatchmaking 0x17E4425): `cmpq $0x0,0x40(%rbx)` (timer long), `call 0x17E51A7`
  duas vezes com esi=0 e esi=1 (SetIsMatchmaking), `call 0x1AE920B` (agora), `call 0x17E79B6(this)`
  + `call 0x1BDB7D1(obj,0)` (StartCoroutine); literal `MatchManager.StartMatchmaking() - continue {0}`
  em 0x17E4436 (init) e 0x17E4461 (uso, `lea rcx,[0x320DFA8]`).
  Ctor: cria Reactive<bool> em this+0xD8 e this+0xE0, copia `[TypeInfo(0x31AA398)+0xB8][0]` para this+0xE8,
  chama 0x1F0F823(this,[0x31CE718]).
  Espelho no laudo antigo: ctor 0x16FD3E4 (+0xD0/+0xD8/+0xE0) e StartMatchmaking 0x16FBF92 -> deslocamento +8
  em todos os campos nesta build. getInstance: o shape antigo (`lea slot; mov rdi,[rax]; pop rax; jmp`)
  nao existe na faixa do tipo; NAO usar RVA antigo 0x16EE3CD.
- perguntas para o runtime: (1) `0x17E4425` recebe `this` valido? (2) confirmar que 0x17E51A7
  escreve bool em this+0x28 e no Reactive de this+0xD8 (leitura de state) - se sim, e SetIsMatchmaking.
- confianca: ctor confirmado | StartMatchmaking confirmado | getInstance nao confirmado

## [ESTATICO -> RUNTIME] #2  RVA_REGISTER_ACTOR e ator: dead/health/id
- resposta:
  * RVA_REGISTER_ACTOR = **0x1B53B52** (metodo do manager `OFEF957E32`, 6 params).
    bytes `55 41 57 41 56 41 55 41 54 53 48 81 EC C8 00 00 00`; call site 0x1B53D7C `E8 C7 60 F9 FF`
    -> 0x1AE9E48 (Add do mapa manager+0x70, 2 indices). NAO usar 0x1AE9E48 como register_actor.
  * RVA_ACTOR_PLAYER_ID = **nao confirmado** como getter. Nao existe getter `actor->id` nesta build:
    o unico padrao `mov rax,[rdi+0x138]; ... mov eax,[rax+0x30]` e 0x1B77C21, que e **IsLocal**
    (compara com get_current 0x1B506E5 e devolve bool, bytes `53 48 8B 87 38 01 00 00 48 85 C0 74 1A ... 8B 58 30 31 F6 E8 ...`).
    Getter seguro de PlayerData a partir do ator: **0x1ABBF55** (`48 8B 87 38 01 00 00 C3`), sem null-check.
    Id: continuar inline `actor+0x138 -> pd+0x30`.
  * RVA_ACTOR_DEAD = **0x1B9ADD5** (`48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 E8 00 00 00 C3`)
    devolve o Reactive<bool> de state+0xE8 (nao o bool); consumidores reais: 0x1A8AB84, 0x1A941DD,
    0x1B4F17A (o proprio ator) - todos fazem get -> unbox -> `cmpb`. Semantica is_dead: provavel (forte),
    falta prova de dano/morte. Default no ctor do state (0x1BBBE10) = false.
  * RVA_HEALTH_VALUE = **0x1B9AB37** (`48 8B 87 A8 00 00 00 48 85 C0 74 05 48 8B 40 68 C3`) devolve o
    Reactive<int> de state+0x68. Consumidores: regen +1 em 0x1A8D2A2 (`8B 06 FF C0` -> set_Value 0x1ECD8BC,
    slot 0x31CB850), reset =0 em 0x1B30015, leituras em 0x1AC5491/0x1AC65BF (handler de fase) e
    0x162E8A1 (wrapper get_health do tipo Player O614D62D11). Default no state ctor = 0 (nao 100).
- perguntas para o runtime: ler state+0xE8 (bool) e state+0x68 (int) num jogador com vida cheia e depois
  de levar dano; vida 0..100 e dead==true quando vida<=0 confirmam os dois offsets de uma vez.
- confianca: register_actor confirmado | dead/health provavel (forte) | player_id nao confirmado

## [ESTATICO -> RUNTIME] #3  Error 8720: global slot achado, source slot NAO
- resposta: SLOT_ERROR8720_GLOBAL_CLASS = **0x319E1F8** (TypeInfo; `static_fields[0]` = estado global).
  Site do throw: `0x15AE40E` (tipo `OE911A0AA9.Update`), bytes do teste:
  `lea 0x319E1F8 / mov rax,[rax] / mov rax,[rax+0xB8] / cmpq $0,(%rax) / movb 0x21(%rbx),%al / cmpb $0x2,%al`
  e em 0x15AE6DB monta `System.Exception` com o literal do slot 0x3206AE0 + 0x31D14A0.
  Mesma condicao dupla do laudo antigo (global preenchido E this+0x21==2).
- SLOT_ERROR8720_SOURCE_CLASS = **NAO CONFIRMADO** (nao localizei, no tempo, a leitura
  `TypeInfo -> static_fields[0]` que alimenta o setter; hipoteses: 0x319C678 (statics lidos logo antes
  do caminho de estado em 0x15AE528) ou o slot imediatamente anterior no mesmo Update).
- confianca: global confirmado (bytes) | source nao confirmado

## [ESTATICO -> RUNTIME] #4  RVA_BOMB_UPDATE
- resposta: **NAO CONFIRMADO**. Sem xref de literal confiavel para `BombLogic.*` nesta build
  (todos os literais BombLogic so aparecem em blocos de init de metadata) e sem tempo para
  isolar a classe por estrutura. Nao usar RVA de build antiga.
- hipoteses (2): (a) classe BombLogic tem Update/PlantBomb com literais em 0x31xx dos blocos de init
  (precisa casar slot->literal pelo encoded 0xA0xxxxxx e depois achar o uso); (b) o estado da bomba
  chega por evento de rede e o "update" e o handler de `OnNetworkBombDeployed`.
- confianca: nao confirmado
