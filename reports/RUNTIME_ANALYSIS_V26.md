# RUNTIME_ANALYSIS_V26 — ESP sem movimento de caixas + crash no fim da partida

Alvo: `com.criticalforceentertainment.criticalops`, Waydroid x86_64, Unity
`6000.3.29f1 (96d2fe17529c)`, processo do jogo uid 10147.
Runtime: `libwaydroid_v25_runtime.so` recompilado em `20261205-131111`
(manifest confere: `v25_runtime_source_sha256=da9837d1…`).
Sessao de analise: **somente leitura**; nenhum binario, APK, `libunity.so` ou
`libil2cpp.so` foi modificado. Root nao disponivel — os passos que precisam de
root estao isolados no probe (secao 8).

Identidade verificada nesta maquina:

| Artefato | SHA256 |
|---|---|
| `…/lib/x86_64/libil2cpp.so` (instalado) | `ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab` |
| `payloads/x86_64/libwaydroid_v25_runtime.so` | `927d3d8200cd908705ec7d1d0dc10d42ef8338feb9c8dafa40c6ed57719ca180` |
| `payloads/x86_64/AndKittyInjector` | `034acb62e09d51a83c2a0ff5584ffb5e5840ada2eb2a25cf6dd5de616f6ba4e5` |

Contrato do bloco compartilhado (host-sim T6, `offsetof` real):

```
sizeof(RuntimeSharedBlock)=1698288  sizeof(RuntimeSnapshot)=8776
sizeof(RuntimeStatus)=1352          sizeof(RuntimeControl)=80
sizeof(ActorSnapshot)=136           kRuntimeVersion=19
control_revision=+16  control=+24  snapshot_revision=+104  snapshot=+112
status=+8888          log_write_seq=+10728  log_events=+10736
```

---

## 1. Fluxo de dados real (quem escreve o que)

```
overlay (modding.cpp)                       runtime injetado (v25_runtime.cpp)
-------------------------                   --------------------------------
make_control(state)  --memcpy--> control  --read_control()--> ctl
   flags/hitbox_mode/scales                  esp_enabled/hitbox_enabled
                                                     |
                           LateUpdate hook 0x1AB06AC |  get_actors 0x1B44E30
                           get_current 0x1B56016   |  register_actor
                                                     v
                                             rebuild_and_publish()  (:761)
                                               manager = g_manager ?: singleton
                                               roster  = hint ?: orig_get_actors(manager)
                                               for actor in roster[0..256):
                                                 world = actor+0xE0 -> Transform.get_position
                                                 head  = actor+0x170 -> Transform.get_position
                                                 (fallback: +0x2B8 cache / +1.68y)
                                                 head/feet = Camera.WorldToScreen
                                               policy: manager+0x48 -> owner+0x110 -> entry+0x28
                                                     v
                               snapshot_revision++ (impar)
                               memcpy(shared.snapshot, snap)      (:1006)
                               snapshot_revision++ (par)          (:1007)
                               status.last_snapshot_ms = now      (:1010)
                                                     |
read_snapshot() (runtime_bridge.cpp:185)  <----------+
   rev a (par) -> memcpy 8.7KB -> rev b (par) -> a==b ?
                                                     v
draw_v25_overlay() (modding.cpp:3179)
   map(a.head), map(a.feet) -> AddRect          <-- SEM gate de frescor
```

Duas consequencias estruturais que orientam todo o diagnostico:

1. **O overlay nao valida a idade do snapshot.** `modding.cpp:3189` chama
   `runtime_snapshot()`, e `:3253-3260` desenha qualquer frame cujo
   `AF_HAS_HEAD|AF_HAS_FEET` esteja setado. Se o runtime parar de publicar, o
   ultimo frame continua sendo desenhado **para sempre** — caixas paradas,
   lista de jogadores intacta. Esse e o sintoma exato relatado.
2. **Publicar nao e garantido por frame.** `rebuild_and_publish` tem 4 saidas
   antecipadas antes de publicar (`:829`, `:835`, `:837`, `:842/843`), e o
   unico driver garantido e o hook `LateUpdate` de **um componente**
   (`0x1AB06AC`, classe `O037055735`), que apenas espelha `this+0x40` para
   `this+0x20/+0x2C`. Se esse componente nao tickar (ou tickar em outra cena),
   o publish para e nada avisa o host.

---

## 2. O que esta confirmado nesta build (nao re-derivar)

| Simbolo | RVA | Fingerprint (bytes) | Semantica | Confianca |
|---|---:|---|---|---|
| `get_actors` | `0x1B44E30` | `48 8b 7f 70 48 85 ff 74 07 31 f6 e9 …` | `manager+0x70` -> Span; se `+0x70==0` cai em `0x13F3BC7` (raise NRE) | confirmado |
| `get_current` | `0x1B56016` | `41 56 53 50 48 89 fb 80 3d …` | `manager+0x70` + id atual -> elemento do roster | confirmado |
| `get_current_player_data` | `0x1B5313E` | `41 56 53 48 83 ec 18 49 89 fe … 49 8b 5e 58` | `manager+0x58` + id -> PlayerData | confirmado |
| id do jogador atual | `0x1B506E5` | `53 48 89 fb 80 3d … 48 8b 9b 88 00 00 00` | `manager+0x88`, se nulo -> `0x13F3BC7` (raise) | confirmado |
| **posicao cache** | `0x1B80044` | `f2 0f 10 87 b8 02 00 00` / `f3 0f 10 8f c0 02 00 00` / `c3` | **getter do cache** Vector3 em `+0x2B8/+0x2C0`. NAO e posicao viva | confirmado |
| **setter do cache** | `0x1B7F1FF` (corpo `0x1B7F204`) | `0f 13 87 b8 02 00 00` + `f3 0f 11 8f c0 02 00 00` | unico escritor: `movlps/movss` para `+0x2B8/+0x2C0` | confirmado |
| **escrita do cache em fluxo** | `0x1B78CAC` | `f2 0f 11 83 b8 02 00 00` + `f3 0f 11 8b c0 02 00 00` | cache e atualizado por um metodo que tambem seta `+0x26E/+0x26F` (flags) — **nao por frame** | provavel |
| `Transform.get_position` | `0x2BD059A` | `41 56 53 48 83 ec 18 49 89 fe … 49 8b 5e 10` | le ponteiro nativo em `transform+0x10`; se `0` -> `0x2BD5BF6` (helper que **levanta excecao**) | confirmado |
| raiz do ator | `+0xE0` | chamadas `movq 0xe0(%r15),%rdi; call 0x2BD059A` em `0x1B7CAF5`, `0x1B7CBB3`, `0x1B7CCB6` | Transform da raiz do ator | confirmado |
| cabeca do ator | `+0x170` | `movq 0x170(%r14),%rdi; call 0x2BD059A` em `0x1B7CAE5`, `0x1B7CBC3`, `0x1B7CCD8` | Transform da cabeca | confirmado |
| **subtracao cabeca-raiz** | `0x1B7CB0C..0x1B7CB1A` | `0f 28 54 24 10` + `0f 5c d0` (`subps`) + `f3 0f 5c d9` (`subss`) | o proprio jogo calcula `head - root` = offset de altura; confirma que ambos sao Transform world | confirmado |
| `hitbox list do ator` | `+0x110` | `0x1ABD3B5`: `48 8b 87 10 01 00 00 / 39 70 18 / 48 8b 44 c8 20` | array de hitboxes **no proprio ator**: len `+0x18`, data `+0x20`; nulo -> raise NRE | confirmado |
| `player_data_team` | `0x1B870A7` | `48 8b 87 a8 00 00 00 / 48 85 c0 74 08 / 48 8b 80 c8 00 00 00 / c3` | `pd+0xA8` (state) -> `+0xC8` (reactive). **Se `+0xA8==0` chama `0x13F3BC7` (raise NRE)** | confirmado |
| `reactive.get_value` | `0x1ECDE25` | `49 8b 47 20 / 48 8b 80 c0 00 00 00 / 48 8b 48 10 / 8b b1 fc 00 00 00` | **deref `MethodInfo+0x20` sem null-check** | confirmado |
| `LateUpdate` (frame hook) | `0x1AB06AC` | `41 56 53 48 83 ec 18 48 89 fb 48 8b 7f 40 …` | comp. `O037055735`; le `this+0x40` Transform, grava `+0x20/+0x2C` | confirmado |
| `Camera.main` | `0x2B822F1` | `50 80 3d 4f bb 87 00 00` | retorna Camera ou null | confirmado |
| `WorldToScreenPoint` | `0x2B81880` | `be 02 00 00 00 e9 36 fc ff ff` | thunk `esi=2` + `jmp 0x2B814C0`; recebe Vector3 em `xmm0/xmm1` | provavel |
| `Camera.pixelWidth` | `0x2B80250` | `41 56 53 50 49 89 fe … 49 8b 5e 10` | getter nativo; int em `eax` | provavel |
| helper de excecao | `0x13F3BC7` / `0x13F3BB6` | `50 e8 a1 94 04 00 …` + `lea -0x…` | `il2cpp_codegen_raise_exception` / NRE raise | confirmado |

### 2.1 Correcao importante de semantica

`0x1B80044` **nao** e "get position" do ator: e o getter do *cache* `+0x2B8`,
escrito apenas em `0x1B78CAC` e no setter `0x1B7F204`. O perfil
`profiles/criticalops-x86_64-unity6000.3.29f1.ini:12` continua chamando esse
RVA de `runtime_actor.get_position`, e o runtime o usa como **fallback**
(`v25_runtime.cpp:360-363`) — qualquer caixa que caia nesse fallback fica na
posicao do ultimo "sync" do jogo, ou seja **congelada**. Isso, sozinho, explica
caixa parada sem que o runtime tenha parado de publicar.

---

## 3. Defeitos candidatos (ordenados por probabilidade)

Legenda de confianca: **C** = confirmado por disassembly/byte; **P** = provavel
(codigo + evidencia indireta); **D** = descartado como causa primaria.

| # | Defeito | Severidade | Prob. | Evidencia |
|---|---|---|---|---|
| F1 | Nenhum gate de frescor no overlay: frame antigo e desenhado como se fosse vivo | alta (sintoma direto) | 0.9 | `modding.cpp:3189`, `:3253-3260`; `v25_runtime.cpp:829/835/837/842-843/853` |
| F2 | `rebuild_and_publish` publica a partir de um unico `LateUpdate` de componente, com 4 saidas antecipadas sem publish e sem aviso | alta | 0.85 | `v25_runtime.cpp:761-853`, `:1002-1011`, `:1159-1179` |
| F3 | Fallback para o **cache** `+0x2B8` (nao-vivo) quando o Transform falha a sanitizacao — caixa congela na posicao do ultimo sync | alta | 0.8 | `v25_runtime.cpp:350-365`; getter `0x1B80044`; escritor unico `0x1B78CAC` |
| F4 | Excecao gerenciada levantada dentro do hook nativo no teardown (`get_actors`/`player_data_team`/`Transform.get_position`) -> NRE atravessa frame C++ -> aborto | alta (crash) | 0.85 | `0x1B44E30+0x10`, `0x1B870BB`, `0x2BD05DD`, `0x2BD5BF6`; chamadas em `v25_runtime.cpp:326,354,370,596,854` |
| F5 | `g_manager` nunca e invalidado e `plausible_ptr` so compara faixa: roster/ator/PlayerData ja liberados continuam sendo desreferenciados no fim da partida | alta (crash) | 0.8 | `v25_runtime.cpp:197-200`, `219-224`, `840-843`, `910-948`; `0x1B44E40` |
| F6 | `reactive.get_value` chamado com `MethodInfo` sem validacao; deref `+0x20/+0xC0/+0x10` sem null-check | media (crash) | 0.6 | `v25_runtime.cpp:326`; `0x1ECDE68` (bytes `49 8b 47 20`) |
| F7 | Policy de hitbox e montada de `manager+0x48` (owners), mas o ator expoe hitboxes **nele mesmo** (`+0x110`) — policy vazia / hitbox morto | media | 0.55 | `v25_runtime.cpp:958-994`; `0x1ABD3B5` (`+0x110`, len `+0x18`, data `+0x20`) |
| F8 | `local_pos`/`distance` usam o *cache* (`RVA_ACTOR_POS`), nao o Transform -> filtro de distancia errado e HUD de distancia congelado | media | 0.7 | `v25_runtime.cpp:860`, `934-935` |
| F9 | Clear de policy pos-partida zera o banco `active^1` — que e **o mesmo `next`** recem-montado em `:989` (`run(false)==1.0f` no host-sim) | media | 0.65 | `v25_runtime.cpp:867`, `903-909`, `989`, `995-996`; host-sim T4 |
| F10 | `shared_control_needs_rebuild()` le flags cruas; `read_control()` exige magic/version/size — gate assimetrico permite "rebuild sem publish" | media | 0.5 | `v25_runtime.cpp:103-107`, `759`, `829`; host-sim T5 |
| F11 | Nome do jogador nunca e resolvido: `SLOT_STRING_METHOD==0` desliga o caminho reativo e `FIELD_STATE_NICKNAME=0x30` colide com o id (`+0x30`), entao cai sempre em `"P%d"` | media (cosmetico) | 0.9 | `v25_runtime.cpp:88`, `525-532` |
| F12 | Vida sempre 0 (`RVA_HEALTH_VALUE==0`) e morto nunca filtrado (`RVA_ACTOR_DEAD==0`) | media | 0.9 | `v25_runtime.cpp:42`, `47`, `374-378`, `913` |
| F13 | `policy_still_matches` compara `geometry+0x30`, mas `expanded_hit` usa `policy.scale` de uma entrada que pode ser de outro frame; sem epoch de policy | baixa | 0.4 | `v25_runtime.cpp:562-567`, `682-690` |
| F14 | Reentrancia: `hook_get_actors` chama `rebuild_and_publish(&result)` **dentro** do getter do jogo | baixa (mas agrava F4) | 0.4 | `v25_runtime.cpp:600-603` |
| F15 | `W2S` (thunk `esi=2`) e `pixelWidth/Height` assumidos; ABI compativel mas semantica nao comprovada nesta build | baixa | 0.3 | `0x2B81880`, `0x2B80250` |

Descartados como causa primaria (verificados):

- **`Matrix4x4 worldToLocal` com sret**: `0x2BD102F` recebe `rdi=out`, `rsi=this`
  e o compilador C++ gera exatamente isso para `Matrix4x4` (64 B, classe
  MEMORY). Chamada em `expanded_hit:580` esta correta.
- **`Transform.get_position` ABI**: retorna Vector3 em `xmm0`(x,y)+`xmm1`(z)
  (`0x2BD0615: movsd (%r14),%xmm0; movss 0x8(%r14),%xmm1`); o `Vec3` C++ casa.
- **Seqlock do snapshot**: writer impar->memcpy->par (`:1005-1007`), reader
  `a==b && par` (`runtime_bridge.cpp:189-196`). Correto (T2).
- **+0xE0 e +0x170 no mesmo objeto**: `0x1B7CA0B` (`r15=this`, `r14=arg`) mostra
  os dois lados como `Transform` do **mesmo tipo de ator**; `subps` em
  `0x1B7CB11` confirma "head - root". Mapeamento aceito.
- **`Span` do roster**: `manager+0x70` -> objeto com data em `+0x10` e count em
  `+0x30` (`0x1AEA1B0/:1B4`), devolvido em `RAX:RDX`. Casa com `struct Span`.

---

## 4. Por que as caixas nao acompanham o movimento

Tres mecanismos, mutuamente exclusivos, todos reproduziveis sem root no
host-sim. O probe (secao 8) imprime qual deles esta ativo.

### M-A — publish parado, overlay desenhando frame velho (F1+F2)

Cadeia: `LateUpdate` de `O037055735` deixa de tickar (fim de partida, objeto
desativado) **ou** uma das saidas de `:829/:835/:837/:842` dispara (control
invalido, `manager` nulo `-201`, `orig_get_actors` nulo `-202`, `camera` nula
`-203`). A partir dai `snapshot_revision` para de mudar, `status.last_snapshot_ms`
envelhece, e o overlay continua desenhando o mesmo frame: caixas fixas, nomes e
IDs ainda listados. `rebuild_calls` continua subindo, `snapshot_publishes` nao.

**Sinal discriminante**: DELTA `snapshot_publishes == 0` e idade de
`last_snapshot_ms` > 1 s, com `esp_error` diferente de 0.

### M-B — publica, mas a posicao vem do cache (F3)

`actor_world_position` (`:350`) tenta o Transform; se o resultado nao for
finito, ou se `|x|,|y|,|z| >= 20000`, cai em `RVA_ACTOR_POS` = getter do cache
`+0x2B8` e retorna `true`. O cache so e escrito em `0x1B78CAC` (um "sync" do
jogo, nao um update por frame). Resultado: ator entra no snapshot com
**posicao congelada no ultimo sync** — exatamente caixa que nao acompanha.

**Sinal discriminante**: DELTA `snapshot_publishes > 0` e `head/feet` do
snapshot **identicos** entre duas amostras de 1,2 s, enquanto `hit_ray`/`late_update`
continuam subindo.

### M-C — caixa descartada pelo gate de projecao

`screen_project` (`:569-572`) descarta quando `s.z <= 0.01` ou nao-finito, e o
overlay exige `AF_HAS_HEAD && AF_HAS_FEET` (`modding.cpp:3253`). Se a cabeca
projetar e os pes nao (ou `h < 4` / `h > vh*1.5` em `:3255-3256`), a caixa
desaparece — nao congela. Nao explica "listado mas parado"; fica como
secundario.

> Nota: a correcao anterior ("posicao via Transform") **esta correta** para
> `actor+0xE0`/`+0x170` (secao 2), mas nao remove M-A nem o fallback de M-B.

---

## 5. Por que o jogo crasha no fim da partida

Todas as cadeias abaixo terminam em **excecao gerenciada levantada de dentro de
um frame nativo** (o hook Dobby). IL2CPP nao consegue desenrolar essa excecao
por um frame C++ sem unwind info: o processo aborta (`SIGABRT`) ou corrompe a
pilha (`SIGSEGV`). E o mesmo risco que o proprio runtime documenta em
`:1206-1208`.

### C-1 — `get_actors`/`get_current` sobre manager destruido

`0x1B44E30`: `movq 0x70(%rdi),%rdi; testq; je 0x1B44E40` -> `call 0x13F3BC7`
(raise NRE). `g_manager` **nunca e zerado** (`:136`, `:219-224`); `plausible_ptr`
(`:197-200`) so verifica faixa de endereco, aceitando memoria liberada mas ainda
mapeada. No teardown o `manager+0x70` fica nulo -> `orig_get_actors(manager)`
levanta NRE dentro de `hook_get_actors`/`rebuild_and_publish` (`:843`, `:869`).

### C-2 — `player_data_team` sobre PlayerData em teardown

`0x1B870A7`: `movq 0xa8(%rdi),%rax; testq; je 0x1B870BB` -> `0x13F3BC7` raise.
Chamado por `actor_team` (`:328-332`) e por `snap.local_team` (`:864`) para
**todo** ator, a cada 33 ms. Quando `PlayerData.state (+0xA8)` e nulificado no
fim da partida, o hook levanta NRE.

### C-3 — `Transform.get_position` sobre Transform destruido

`0x2BD059A`: `movq 0x10(%r14),%rbx; testq; jne ok` -> `call 0x2BD5BF6`; esse
helper valida a classe e, no caminho invalido (`0x2BD5C37`), chama
`0x13F3BB6`/`0x13F3BC7` = **raise**. Chamado em `:354` e `:370` para cada ator
do roster. No fim da partida os GameObjects/Transforms estao destruidos: o
ponteiro gerenciado continua "plausivel" (faixa) mas `+0x10` e 0.

### C-4 — deref cru sem liveness (SIGSEGV puro)

`actor_player_id` (`:344-349`) faz `*(actor+0x138)` e `*(pd+0x30)` sem checar
`pd`. `actor_name` (`:527-530`) faz `pd+0xA8` -> `state+0x30` sem nenhum
`plausible_ptr`. No teardown esses ponteiros sao memoria reciclada: ou SIGSEGV,
ou uma excecao gerenciada (C-1/C-2) dependendo do conteudo reciclado.

### C-5 — agravante de reentrancia

`hook_get_actors` chama `rebuild_and_publish(&result)` (`:602`) **enquanto** o
jogo esta dentro do proprio getter, e `rebuild_and_publish` chama
`orig_get_current`, `Camera.main`, `Transform.get_position` e
`get_current_player_data`. Reentrar em objetos em teardown aumenta a janela de
C-1..C-3 para "sempre", nao "as vezes".

**Correcao estrutural (a que realmente fecha C-1..C-4):** introduzir um estado
de ciclo de vida no runtime —

```
enum class MatchPhase { Booting, Live, Teardown, Lobby };
```

`get_actors` retornando `len==0`, `get_current` nulo, ou `esp_error==-201`
transicionam para `Teardown`; em `Teardown`/`Lobby` o rebuild **nao** publica,
nao chama Transform/team/PlayerData e limpa `g_manager` (epoch). Volta a `Live`
somente quando `get_current` devolver ator plausivel **e** `manager+0x70 != 0`.

---

## 6. Correcoes propostas (patch-level)

1. **Gate de frescor no host** (`modding.cpp`, `draw_v25_overlay`):
   ```cpp
   if (!snapshot_ok) return;
   const std::uint64_t now = wall_ms();
   if (snap.timestamp_ms == 0 || now - snap.timestamp_ms > 250ull) {
       if (cfg.esp_debug_hud) debug_text(114, warn, "ESP: snapshot congelado (%llu ms)", now-snap.timestamp_ms);
       return;                       // nao desenha frame velho
   }
   if (runtime.esp_error != 0 && cfg.esp_debug_hud) debug_text(...);
   ```
   Isso transforma "caixa parada" em "sem caixa + diagnostico", que e
   honesto. Combinar com o estado de fase do runtime (secao 5) para nao piscar.

2. **Remover o fallback para o cache** (`v25_runtime.cpp:360-363`): se o
   Transform falhar, `return false` (ator fica fora do snapshot naquele frame)
   em vez de publicar `+0x2B8`. Se for necessario um fallback, exigir
   `status.last_snapshot_ms` do ator + idade e marcar `AF_STALE`.

3. **`local_pos` via Transform** (`:860`): usar `actor_world_position(local,
   local_pos)`; o getter de cache so serve para diagnostico.

4. **Validar liveness antes de qualquer chamada il2cpp** (fecha C-1..C-3):
   - `manager`: `*(void**)manager == klasses` esperada (guardar o klass do
     manager no primeiro capture e comparar);
   - `pd`: `*(void**)pd == PlayerData klass`;
   - `transform`: `*(void**)(tr+0x10) != 0` (exatamente o teste que o proprio
     jogo faz em `0x2BD05D6`: `movq 0x10(%r14),%rbx; testq; jne ok`);
   - `reactive`: `prop` e `*(void**)prop` nao nulos antes de `get_value`.

5. **Policy a partir do proprio ator** (`:958-994`): o ator expoe
   `+0x110` (len `+0x18`, data `+0x20`) — `0x1ABD3B5` prova. Trocar
   `manager+0x48` -> `owner+0x110` por `actor+0x110`, mantendo o `BodyPart` em
   `+0x20` e `Geometry` em `+0x28`. Se `+0x110` for nulo, registrar anomalia e
   **nao** montar policy para aquele ator.

6. **Ordem do clear de policy** (`:903-909`): limpar `g_policy[active]` antes de
   montar em `next`, e so entao `g_policy_active=next`. Nunca limpar `next`
   depois de `policy_insert` (`:989`). Host-sim T4 prova a diferenca
   (`1.0f` vs `1.5f`).

7. **Gate de controle simetrico** (`:103-107`): `shared_control_needs_rebuild`
   deve exigir `magic/version/size` validos, igual a `read_control`. Host-sim T5.

8. **Nome e vida** (F11/F12): resolver `SLOT_STRING_METHOD` (slot real de
   `get_Value<string>` do `Reactive<string>` do state) e `SLOT_HEALTH_METHOD`,
   e corrigir `FIELD_STATE_NICKNAME` (hoje `0x30`, colidindo com o id). Sem
   isso, o ESP mostra `P<id>` e barra de vida vazia — nao e o defeito do
   movimento, mas mascara diagnostico.

9. **`read_control` deve validar `size`** (`:759`) e o rebuild deve registrar
   `esp_error=-204` quando recusar, para o host poder mostrar.

---

## 7. Host-sim (sem root) — prova dos mecanismos

Arquivo: `tests/runtime_publish_sim_v26.cpp` (inclui o **runtime real** com
`WAYDROID_RUNTIME_HOST_SIM`, mais
`RuntimeBridge`). Roda com:

```bash
tools/run_runtime_publish_sim_v26.sh
```

Resultado nesta maquina (`docs/VALIDATION_RUNTIME_PUBLISH_SIM_V26.log`):

```
[T6] sizeof(RuntimeSharedBlock)=1698288 sizeof(RuntimeSnapshot)=8776
     sizeof(RuntimeStatus)=1352 sizeof(RuntimeControl)=80  ... OK
[T1] publish -> bridge.read_snapshot .................. OK
[T2] seqlock: revisao impar rejeitada ................. OK
[T3] frame congelado: publica para, overlay desenha .. OK  (prova M-A)
[T4] ordem do clear de policy pos-partida ............ OK  (1.0f -> banco vazio)
[T5] gate de controle: needs_rebuild != read_control .. OK
RESULT: OK
```

T3 usa `rebuild_and_publish(nullptr)` **de producao** e comprova que, com
`manager` nulo, a funcao sai em `esp_error=-201` **sem** tocar
`snapshot_revision`, enquanto `RuntimeBridge::read_snapshot` continua
devolvendo o frame antigo com sucesso — o overlay desenha. T4 usa
`policy_insert`/`policy_lookup` reais e mostra o banco publicado vazio
(`scale` default 1.0f, gate `policy.scale<=1.0f` rejeita).

---

## 8. Probe read-only (root) — fecha as duvidas restantes

`reports/probe_runtime.sh` nao escreve no jogo: apenas le `/proc/<pid>/mem`,
maps, logcat e tombstone. Uso:

```bash
sudo reports/probe_runtime.sh                 # auto-detecta o PID do pacote
sudo reports/probe_runtime.sh --pid 89375 --samples 3
```

O que ele coleta e como interpretar:

1. **maps + hashes** de `libil2cpp.so` e `libwaydroid_v25_runtime.so` —
   confirma que a lib injetada e a payload `927d3d82…`.
2. **logcat `V25_X86_RUNTIME`** (400 linhas) + filtro
   `HOOK|INSTALL|TELEMETRY|REBUILD|LIFECYCLE|ANOMALY|CONTROL|POLICY` —
   `installed … hooks=0x…` mostra se todos os hooks entraram.
3. **crash buffer + tombstone**: sinal, `#00` do backtrace, pid/uid.
4. **bloco compartilhado**: localiza `g_waydroid_v25_shared` por
   `magic+version+size` (mesmo criterio do `RuntimeBridge::locate`) e decodifica
   `control`, `status` e `snapshot` (offsets da secao 1).
5. **duas amostras (1,2 s)** com deltas e veredito:
   - `rec.publishes` delta e idade de `last_snapshot_ms` -> **M-A**;
   - `head/feet` dos atores 0..3 -> **M-B** (publica mas nao anda);
   - `esp_error`, `roster/considered/projected/actors`, `policy_entries`,
     `hitbox_seen`, `geom_seen`, `expanded_hits`, `calls.hit_ray`,
     `native_policy_clears`, `rebuild_calls`, `lifecycle_changes`.
6. **objetos do jogo por ator**: `actor`, `actor+0x138` (PlayerData),
   `+0xE0`/`+0x170` (Transform), `transform+0x10` (ponteiro nativo), cache
   `+0x2B8`, e `manager+0x48` -> owners -> `+0x110` -> entry -> Geometry ->
   `+0x38` (Transform da Geometry). Isso responde, sem chute:
   - o roster e os owners sao os mesmos objetos? (`actor == owner`)
   - `+0x110` do ator do roster esta preenchido ou nulo?
   - a Transform da Geometry difere da Transform do ator em movimento?

Vereditos impressos pelo probe:

```
VEREDITO: publish=VIVA|PARADA  posicao_publicada=ANDANDO|CONGELADA
  -> PARADA ................ M-A (gate/manager)  [F1,F2]
  -> VIVA + CONGELADA ...... M-B (fonte de posicao) [F3,F8]
  -> VIVA + ANDANDO ........ defeito no overlay (staleness/HUD) [F1]
```

---

## 9. Duvidas remanescentes (precisam de root/probe)

1. `snapshot_publishes` anda durante a partida? (separar M-A de M-B)
2. `manager+0x48` owners == elementos de `manager+0x70`? (decide F7)
3. `actor+0x110` do roster e nulo? (decide F7 e a policy vazia)
4. `transform+0x10` dos atores eh 0 no exato frame do crash? (prova C-3)
5. `W2S` (`0x2B81880`, thunk `esi=2`) devolve `x,y` em pixels do viewport e
   `z` em metros? (valida M-C e o overlay scaling)
6. `SLOT_TEAM_METHOD` (`0x31CB830`) contem MethodInfo valido de
   `Reactive<Team>.get_Value`? (F6)

Cada item acima tem comando exato no probe ou no host-sim; nenhum depende de
adivinhar offset.

---

## 10. Comandos reproduziveis (sem root)

```bash
cd /home/gullin/Downloads/stable-match-hub-v26
# 1) host-sim (publica/le snapshot, policy, gates)
tools/run_runtime_publish_sim_v26.sh

# 2) fingerprint da posicao (cache vs Transform) na libil2cpp instalada
L=/home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so
llvm-objdump -d --start-address=0x1B80044 --stop-address=0x1B80060 "$L"   # getter do cache
llvm-objdump -d --start-address=0x2BD059A --stop-address=0x2BD05F0 "$L"   # Transform.get_position
llvm-objdump -d --start-address=0x1B870A7 --stop-address=0x1B870F0 "$L"   # team (raise NRE em +0xA8 nulo)
llvm-objdump -d --start-address=0x1ABD3B5 --stop-address=0x1ABD3E0 "$L"   # hitbox +0x110 do ator

# 3) validar offsets do bloco (host)
g++ -std=c++17 -Iv25_port /tmp/off.cpp -o /tmp/off && /tmp/off
```

Com root (fecha as duvidas da secao 9):

```bash
sudo reports/probe_runtime.sh --samples 3
```

---

## 11. Resumo executivo

- O par `+0xE0` (raiz) / `+0x170` (cabeca) como `Transform` **esta correto** e
  comprovado pelo proprio jogo (`0x1B7CB0C` faz `head-root` com `subps`).
- `0x1B80044` **nao** e posicao viva: e getter do cache `+0x2B8`. O runtime
  ainda o usa como fallback (`:360-363`); quando o Transform falha, a caixa e
  publicada com a posicao do ultimo sync — caixa parada.
- O overlay **nao tem gate de frescor**: se o publish parar por qualquer uma das
  4 saidas antecipadas (`:829/:835/:837/:842`), o ultimo frame continua sendo
  desenhado indefinidamente. O host-sim (T3) prova esse caminho com codigo de
  producao.
- O crash no fim da partida e a familia "excecao gerenciada levantada dentro do
  hook nativo": `get_actors` (`manager+0x70` nulo -> `0x13F3BC7`),
  `player_data_team` (`pd+0xA8` nulo -> `0x13F3BC7`), `Transform.get_position`
  (`[tr+0x10]==0` -> `0x2BD5BF6` -> raise) e derefs crus
  (`actor+0x138`, `state+0x30`). `g_manager` nunca e invalidado e
  `plausible_ptr` so compara faixa de endereco.
- Correcoes de maior alavancagem: (a) estado de fase `Live/Teardown/Lobby` com
  invalidacao de `g_manager`; (b) validar `[tr+0x10] != 0`, klass de `pd` e
  null-check de `MethodInfo` antes de qualquer chamada il2cpp; (c) remover o
  fallback para o cache `+0x2B8`; (d) gate de frescor de 250 ms no overlay;
  (e) montar policy de `actor+0x110` (nao de `manager+0x48`); (f) corrigir a
  ordem do clear de policy no fim da partida.