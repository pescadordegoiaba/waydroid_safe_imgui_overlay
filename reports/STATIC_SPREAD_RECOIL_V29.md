# STATIC_SPREAD_RECOIL_V29 — spread e recoil por disassembly estatico

lib instalada: `.../x86_64/libil2cpp.so` (Unity 6000.3.29f1, sha ac4084e4d443...).
Convencao: RVA == VA, secao `il2cpp` (VA 0x14E1270). Toda linha "confirmado" tem
bytes de prologue + call site. Nada foi patchado; analise 100% estatica + leitura do ELF/metadata.

---

## 0) Tecnica nova usada (vale para V30+)

Nomes de tipo/metodo/campo estao hasheados (`O424CD340C`), mas **string literals continuam legiveis**.
Cadeia para resolver literal -> slot -> xref de codigo:

1. slot de literal em `.data` guarda um dword codificado: `kind = v>>29`, `idx = (v>>1)&0x0FFFFFFF`.
   `kind == 5` = string literal.
2. `dataIndex = u32(global-metadata.dat + 0x17C + 4*idx)`; texto = blob em `+0x1A4FC + dataIndex`
   (tabela 0 = offsets, tabela 1 = blob UTF-8; as entradas sao sufixos concatenados, cuidado com prefixos).
3. Achar o slot = varrer `.data` por `v&1 && kind==5 && idx==alvo`.
4. Xref do slot = `48/4C 8D /r [rip+disp]` apontando pro slot (helper `find_rip_refs(opcodes=(0x8d,))`).

Exemplo validado: literal 9851 -> slot 0x320DFA8 -> `MatchManager.StartMatchmaking() - continue {0}`
(bate com STATIC_RE_MAP_V28 0x17E4436).

Isso e o que permitiu achar o ToString do estado de spread/recoil (secao 3).

### Dica da V29 que NAO procede
`BloomSpread` (0xB4584/0x29D20B) e `_CF_BloomSpread_` = keyword de shader/lightmap;
`lengthSpread` (0x1CBB3C) = campo de `UnityEngine.ParticleSystemModule`. Nao tem relacao com arma.
Os literais de jogo reais sao: `aimSpread = {0}` (idx 20171), `rawSpread = {0}` (24415),
`rawRecoil = {0}` (24414), `recoilX = {0}` (24433), `recoilY = {0}` (24434),
`innaccuracy = {0}` (22802), `InvalidAngles = {0}, InvalidRecoils = {1})` (8604).

---

## 1) SPREAD — CONFIRMADO (patch pronto)

### 1.1 Caminho de tiro (todos confirmados por call site)

```
0x1B7F5CC  Fire do jogador local (tipo O57712C489, OA7F38CD5D.dll)
             monta Ray(origem = row3/row4 da matriz de Transform, direcao normalizada)
   0x1B4F52E  dispatch por tipo de ataque (rdx+0x48 == 5 -> melee 0x1B50FCE)
      0x1B4DB0C  SPREAD: loop por projetil/pellet (confirmado; ver 1.2)
         0x1B4E4CB  loop de owners (manager+0x48) -> repassa o Ray ja perturbado
            0x1B55B08  loop de hitboxes (owner+0x110)
               0x1A5D102  teste esfera/Geometry (hitbox entry+0x28)
```

Bytes de prologue:

| funcao | RVA | prologue |
|---|---|---|
| Fire (local player) | 0x1B7F5CC | `55 41 57 41 56 53 48 83 EC 68` |
| dispatch de ataque | 0x1B4F52E | `41 57 41 56 41 55 41 54 53 48 83 EC 20` |
| **aplica spread** | **0x1B4DB0C** | `55 48 89 E5 41 57 41 56 41 55 41 54 53 48 81 EC C8 01 00 00` |
| repasse a owners | 0x1B4E4CB | `55 41 57 41 56 41 55 41 54 53 48 83 EC 38` |
| loop de hitboxes | 0x1B55B08 | `55 41 57 41 56 41 55 41 54 53 48 81 EC D8 00 00 00` |
| teste de esfera | 0x1A5D102 | (entry point, chamado em 0x1B55BE3) |

Call sites da cadeia: 0x1B7F872 `E8 B7 FC FC FF` -> 0x1B4F52E; 0x1B4F5F9 `E8 0E E5 FF FF` -> 0x1B4DB0C;
0x1B4DEE8 `E8 DE 05 00 00` -> 0x1B4E4CB; 0x1B4E564 `E8 9F 75 00 00` -> 0x1B55B08; 0x1B55BE3 `E8 1A 75 F0 FF` -> 0x1A5D102.

### 1.2 Como a direcao e perturbada (0x1B4DB0C)

Contexto do tiro = 3o argumento (`r12`). Campos lidos nesta funcao:

| offset | tipo | leitura | papel |
|---|---|---|---|
| **+0x7C** | float | 0x1B4DE32 `F3 41 0F 10 44 24 7C` | **angulo de spread** (rad); usado como *half-angle* (x0.5) |
| +0x78 | int | 0x1B4DDF/0x1B4DD04 `41 8B 44 24 78` | numero de raios/pellets do disparo (loop) |
| +0x70 | float | 0x1B4DBEE `F3 41 0F 10 44 24 70` | escalar repassado ao registro de hit (0x1B2DED5, r9=10) |
| +0x48 | int | 0x1B4F5B3 `41 83 7E 48 05` | tipo de ataque (5 = ramo melee) |

Corpo por pellet (loop em 0x1B4DD38..0x1B4E1D3):

```
0x1B4DDC3..0x1B4DE2A  normaliza a direcao do Ray (eps 1e-5 em 0x88F8DC);
                       guarda dir normalizada em -0x1B0/-0x40(%rbp)
0x1B4DE32  movss 0x7c(%r12),%xmm0        ; angulo de spread
0x1B4DE40  call 0x2BBA7E5                ; UnityEngine.Random::get_onUnitSphere  -> eixo aleatorio
0x1B4DE4A  mulss 0x88F3C0 (=0.5)         ; half-angle
0x1B4DE52  store eixo em -0x130(%rbp)
0x1B4DE69  call 0x2BB321E                ; UnityEngine.Quaternion::Internal_AngleAxis(angle_rad, axis)
0x1B4DE6E..0x1B4DE7C
           call 0x2BB35CB                ; UnityEngine.Quaternion::op_Multiply(q, dir) -> direcao rodada
0x1B4DE81  movaps %xmm0,-0x70(%rbp)      ; NOVA direcao do pellet
0x1B4DEC0..0x1B4DEE8                     ; monta Ray(origem, nova direcao) e chama 0x1B4E4CB
```

Assinaturas resolvidas pela metadata (imagem `UnityEngine.CoreModule.dll`, nomes nao hasheados):

```
UnityEngine.Random::get_onUnitSphere   = 0x2BBA7E5   (prologue: chamado em 0x1B4DE40, edi=0)
UnityEngine.Random::get_value          = 0x2BBA749
UnityEngine.Random::Range(float,float) = 0x2BBA6A7
UnityEngine.Quaternion::Internal_AngleAxis = 0x2BB321E
UnityEngine.Quaternion::op_Multiply        = 0x2BB35CB
```

Nao existe segundo ponto de spread: nao ha outro consumidor de `Random` no caminho ate o raycast.
`Random.get_value` nao aparece nesta funcao (so `onUnitSphere`), logo o cone e simetrico e uniforme em eixo.

### 1.3 Ponto de patch (escolha uma)

**Opcao A (recomendada, 8 bytes, sem efeito colateral):** zerar o angulo lido.
```
RVA 0x1B4DE32  original: F3 41 0F 10 44 24 7C   (movss 0x7c(%r12),%xmm0)
               patch:    0F 57 C0 90 90 90 90 90  (xorps %xmm0,%xmm0 + 6x nop)
```
Com angulo 0, `Internal_AngleAxis(0, eixo)` = identidade e `op_Multiply` devolve a direcao intacta.
Um unico site cobre pistol/rifle/shotgun (o loop de pellets usa o mesmo calculo).

**Opcao B (5+3 bytes, preserva o load):** `0x1B4DE4A` `F3 0F 59 15 6E 15 D4 FE` (mulss 0.5) ->
`F3 0F 59 05 ...` apontando para uma constante 0.0 — nao vale a pena, a opcao A e menor.

**Opcao C (por pct, sem patch de codigo):** escrever `0.0f` em `ctx+0x7C` no hook de 0x1B4DB0C
(`r12` no entry). Util para "no_spread_percent": `[ctx+0x7C] *= (1-pct)` no entry do hook.
Atencao: se o jogo reescreve +0x7C entre disparos, a escrita no entry vence sempre (o valor e lido depois).

---

## 2) Confirmacao do significado de +0x7C (nao e config estatica)

O valor nao e constante por arma: o vetor e sempre normalizado antes, e o angulo passa por
`x0.5` antes do `AngleAxis` (rad), ou seja o campo ja e o **semi-angulo efetivo do disparo**.
Um inteiro `+0x78` controla quantos raios saem com o mesmo angulo (shotgun/pellets) — o que so
faz sentido se +0x7C for o spread calculado *daquele* disparo. Verificacao de runtime na secao 5.

---

## 3) Estado de spread/recoil como value type (offsets confirmados por ToString)

Tipo `OE3783E7CC.O424CD340C` (imagem `OA7F38CD5D.dll`, 5 metodos, struct de 24 bytes = 6 floats).
Metodos: 0x1B3AB11 (op_Inequality), 0x1B3AB48 (Equals), **0x1B3ADD8 (ToString)**, 0x1B3AFE5 (GetHashCode).

`ToString` 0x1B3ADD8 — prologue `41 57 41 56 53 48 83 EC 20`.
Ordem literal->campo (cada literal e o rotulo do campo lido imediatamente antes):

| literal slot | literal | leitura | **offset** |
|---|---|---|---|
| 0x322A678 | `rawRecoil = {0}` | 0x1B3AEE4 `F3 0F 10 03` | **+0x00 rawRecoil** |
| 0x322A680 | `rawSpread = {0}` | 0x1B3AEAC `F3 0F 10 43 04` | **+0x04 rawSpread** |
| 0x322A710 | `recoilX = {0}` | 0x1B3AF1B `F3 0F 10 43 08` | **+0x08 recoilX** |
| 0x32221E0 | `aimSpread = {0}` | 0x1B3AE64 `F3 0F 10 43 0C` | **+0x0C aimSpread** |
| 0x322A718 | `recoilY = {0}` | 0x1B3AF53 `F3 0F 10 43 10` | **+0x10 recoilY** |
| 0x3227418 | `innaccuracy = {0}` | 0x1B3AF8B `F3 0F 10 43 14` | **+0x14 inaccuracy** |

Leitura de projeto: `raw*` = valor de configuracao; `aimSpread`/`recoilX`/`recoilY` = valor
**efetivo** ja misturado (config + bloom/recuo acumulado). Ou seja: o "bloom" nao e um campo
separado neste struct — ele e dobrado dentro de `aimSpread`/`recoil*` antes de virar estado.
`ToString` nao tem call site direto (chamado por vtable/boxing), entao esse tipo nao da xref util.

---

## 4) RECOIL — PARCIAL (candidato forte, NAO confirmado)

O que esta fechado:

1. O struct da secao 3 e o **produto** de um calculo de spread/recuo: `recoilX` (+0x08) e
   `recoilY` (+0x10) sao o kick de mira, em par, junto com `rawRecoil` (+0x00).
2. Controlador de mira/camera (tipo `OA7F38CD5D.O34E9A1639`, 31 metodos):
   - `LateUpdate` 0x1AA7BC8, `Update` **0x1AAB20B** (prologue `55 41 56 53 48 81 EC 90 00 00 00`).
   - objeto de mira em `this+0x50`; config em `this+0x30`.
   - estado de mira (no objeto `this+0x50`):
     | offset | uso | site |
     |---|---|---|
     | +0x40 | bool (ativo) | 0x1AAB3D7 |
     | +0x44..+0x54 | quaternion vindo de `this+0x20`+0xA0..0xB0 | 0x1AAB446/0x1AAB454 |
     | +0x5C | Vector3 alvo (movlps) | 0x1AAB3FC |
     | +0x64 | float alvo | 0x1AAB401 |
     | **+0x68/+0x6C/+0x70** | vetor suavizado (spring), escrito a cada Update | 0x1AAB92B, 0x1AAB938, 0x1AAB9B3/0x1AAB9B7 |
     | **+0x74/+0x78/+0x7C** | pitch/yaw/roll; +0x78 recebe o angulo com inversao de sinal | 0x1AAB4F4, 0x1AAB620, 0x1AAB648, 0x1AAB76B/0x1AAB76F |
   - aceleracao por tempo real: `call 0x2BCD5EA` = `Time.get_deltaTime` em 0x1AAB45E; fatores
     `min(1, dt/rate)` em 0x1AAB734 e 0x1AAB8C8 (rates nas tabelas 0x893428 / 0x892E58).
   - **acumulador com clamp vindo da config**: 0x1AAB905..0x1AAB92B
     ```
     0x1AAB912  mulss 0x88F31C          ; escala
     0x1AAB91A  movss 0xC4(%rcx),%xmm1  ; rcx = this+0x30 (config) -> +0xC4 = kick base
     0x1AAB922  maxss %xmm0,%xmm1
     0x1AAB926  addss 0x70(%rax),%xmm1  ; rax = this+0x50 -> +0x70 acumula
     0x1AAB92B  movss %xmm1,0x70(%rax)
     0x1AAB930  movsd 0xC4(%rcx),%xmm0  ; +0xC4/+0xC8 (par) copiado para +0x68
     0x1AAB938  movsd %xmm0,0x68(%rax)
     ```
     Isto e *add em +0x70 com piso `config+0xC4`* e decaimento por interpolacao em 0x1AAB95F..0x1AAB9B7
     (`x += (alvo - x) * min(1, dt*k)`), ou seja: acumulador com retorno suave ao alvo.
3. `Update` 0x1AAB20B contem a unica escrita de pitch com inversao de sinal
   (0x1AAB641 `xorps 0x892600` = mascara de sinal), coerente com "yaw espelhado" de recuo.

O que FALTA para fechar (e o que eu tentaria em seguida):
- Nao consegui provar estaticamente que **um disparo** escreve em +0x68/+0x70 ou +0x78.
  Nenhum call site do caminho de tiro (0x1B7F5CC / 0x1B4F52E / 0x1B4DB0C) toca esse controlador:
  a ligacao e por **evento/delegate** (os tres metodos do tiro nao tem `E8` caller: sao alvo de delegate
  resolvido por `method_ptrs`+relocation, nao por `lea`).
- Sem isso, `this+0x30`+0xC4 e `state+0x70` sao "candidatos", nao "confirmados". Nao inventei offset de
  patch de recoil para nao violar a regra de aceitacao.

Patch sugerido QUANDO confirmar: o par (state+0x68, state+0x70) e o lugar natural para escalar por (1-pct)
(escrever `delta *= (1-pct)` no hook de 0x1AAB20B, entre 0x1AAB90C e 0x1AAB92B, antes do `addss`).

---

## 5) O que pedir ao agente de runtime (1 rodada basta)

SPREAD (fecha 100% em 2 minutos):
1. hook em 0x1B4DB0C (entry): salvar `r12` (3o arg). Ler `float [r12+0x7C]` e `int [r12+0x78]`.
2. Disparar pistola/rifle/shotgun: esperar `[r12+0x78]` == 1 / >1 e `[r12+0x7C]` mudar entre armas
   e **entre disparos** da mesma arma (bloom) e **cair/repor** depois de parar de atirar.
   Se +0x7C variar por arma -> e o spread efetivo; se +0x7C mudar durante rajada -> bloom ja embutido ali.
3. Patch A em 0x1B4DE32 e confirmar agrupamento perfeito (buraco unico) — se sim, aceite final.

RECOIL (fecha o que falta):
1. Achar o escritor: hook em `0x1AAB20B` (Update do controlador de mira) e logar `this+0x50` (`state`)
   e `this+0x30` (`cfg`); ler `state+0x68/0x6C/0x70`, `state+0x74/0x78/0x7C`, `cfg+0xC4/0xC8`.
2. Atirar uma vez: se `state+0x70` (ou +0x78) der um salto no mesmo frame do tiro e depois voltar
   suavemente -> controle confirmado; guardar o delta (pitch kick) e o site de escrita.
3. Se o salto nao aparecer ai, procurar o escritor com watchpoint de escrita em `state+0x70` e `state+0x78`
   (o escritor vai cair num metodo do tipo O34E9A1639 ou num consumidor do struct da secao 3).
4. Entao patch = escalar o delta por (1-pct) no escritor identificado.

---

## 6) Tabela pronta para o codigo

```cpp
// ---- SPREAD (confirmado) ----
constexpr std::uintptr_t RVA_SPREAD_APPLY_PELLET   = 0x1B4DB0C; // 55 48 89 E5 41 57 41 56 41 55 41 54 53 48 81 EC C8 01 00 00
constexpr std::uintptr_t RVA_SPREAD_PATCH_ANGLE    = 0x1B4DE32; // F3 41 0F 10 44 24 7C -> 0F 57 C0 + 6x90
constexpr std::uintptr_t RVA_SPREAD_ANGLE_MULHALF  = 0x1B4DE4A; // F3 0F 59 15 6E 15 D4 FE (mulss 0.5)
constexpr std::uintptr_t RVA_SPREAD_RAND_AXIS      = 0x1B4DE40; // call UnityEngine.Random::get_onUnitSphere
constexpr std::uintptr_t RVA_SPREAD_ANGLEAXIS      = 0x1B4DE69; // call UnityEngine.Quaternion::Internal_AngleAxis
constexpr std::uintptr_t RVA_SPREAD_QUATMUL        = 0x1B4DE7C; // call UnityEngine.Quaternion::op_Multiply
constexpr std::size_t    OFF_SHOTCTX_SPREAD_RAD    = 0x7C;      // float, semi-angulo (rad)
constexpr std::size_t    OFF_SHOTCTX_RAY_COUNT     = 0x78;      // int
constexpr std::size_t    OFF_SHOTCTX_SCALAR        = 0x70;      // float
constexpr std::size_t    OFF_SHOTCTX_ATTACK_TYPE   = 0x48;      // int (5 = melee)

// ---- estado de spread/recoil (value type, offsets por ToString) ----
constexpr std::uintptr_t RVA_AIMRESULT_TOSTRING    = 0x1B3ADD8; // 41 57 41 56 53 48 83 EC 20
constexpr std::size_t    OFF_AIM_RAW_RECOIL        = 0x00;      // float
constexpr std::size_t    OFF_AIM_RAW_SPREAD        = 0x04;      // float
constexpr std::size_t    OFF_AIM_RECOIL_X          = 0x08;      // float
constexpr std::size_t    OFF_AIM_SPREAD            = 0x0C;      // float
constexpr std::size_t    OFF_AIM_RECOIL_Y          = 0x10;      // float
constexpr std::size_t    OFF_AIM_INACCURACY        = 0x14;      // float

// ---- RECOIL (candidato, NAO confirmado) ----
constexpr std::uintptr_t RVA_AIMCTRL_UPDATE        = 0x1AAB20B; // 55 41 56 53 48 81 EC 90 00 00 00
constexpr std::uintptr_t RVA_AIMCTRL_LATEUPDATE    = 0x1AA7BC8;
constexpr std::size_t    OFF_AIMCTRL_STATE         = 0x50;      // objeto de mira
constexpr std::size_t    OFF_AIMCTRL_CFG           = 0x30;      // config
constexpr std::size_t    OFF_AIMSTATE_SPRING       = 0x68;      // float[3] (+0x68/+0x6C/+0x70)
constexpr std::size_t    OFF_AIMSTATE_ANGLES       = 0x74;      // float[3] (+0x74/+0x78/+0x7C)
constexpr std::size_t    OFF_AIMCFG_KICK           = 0xC4;      // float (+0xC8 par)
```

Auxiliares uteis ja resolvidos (UnityEngine.CoreModule.dll, nomes legiveis):
`Time.get_deltaTime 0x2BCD5EA`, `Mathf.Sin 0x2BB4236`, `Mathf.Cos 0x2BB4292`, `Mathf.Clamp 0x2BB4B4D`,
`Quaternion.Euler 0x2BB3972/0x2BB39D9`, `Quaternion.Internal_FromEulerRad 0x2BB30C9`,
`Transform.position 0x2BD059A`, `Transform.rotation 0x2BD07C2`.
