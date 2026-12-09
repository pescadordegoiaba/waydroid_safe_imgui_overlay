# FIX_V27_LIFECYCLE — ESP so desenhava com o jogador local morto

Alvo: `com.criticalforceentertainment.criticalops`, Waydroid x86_64, Android 13
(API 33), Unity `6000.3.29f1 (96d2fe17529c)`, libil2cpp
`sha256 ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab`.
Rodada sem runtime injetado e sem root: prova estatica (disassembly) + host-sim
(`WAYDROID_RUNTIME_HOST_SIM`); nenhuma observacao ao vivo.

## 1. Sintoma e contrato

Com Match Hub + runtime injetados, o ESP desenhava enquanto o jogador local
estava MORTO e nao desenhava nada quando ele voltava a VIVER. O overlay tem gate
de frescor de 400 ms (`modding.cpp:3191-3196,3253`), logo o sintoma significa uma
de duas coisas: (a) o `rebuild_and_publish` nao publicava frame novo no estado
vivo (snapshot envelhecido -> gate descarta), ou (b) publicava um frame com 0
atores porque o filtro de time/distancia descartava todos.

Regra aplicada: o publish do ESP nao pode depender de `local_team` nem de
`local_pos`; se o contexto do local nao resolver, marcar desconhecido e seguir
desenhando. Preferir degradar a abortar.

## 2. Causa raiz

### R1 — bloco local chamava getters gerenciados que levantam NRE (provavel, eliminado por construcao)

O caminho do ator local fazia, a cada rebuild:

- `get_current_player_data` (`0x1B5313E`): no disassembly da libil2cpp instalada
  levanta `0x13F3BC7` em `0x1B531B1` quando `manager+0x58 == 0` e chama
  `get_current_player_id` (`0x1B506E5`), que levanta quando `manager+0x88 == 0`
  (`0x1B50778`).
- `player_data_team` (`0x1B870A7`): bytes
  `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3`;
  unico raise = `PlayerData+0xA8 == 0` -> `0x13F3BC7` em `0x1B870BB`.
- `get_current` (`0x1B56016`): levanta em `0x1B560AF` quando `manager+0x70 == 0`.

O build NDK e `-fno-exceptions`. Uma excecao gerenciada levantada de dentro do
hook LateUpdate/rebuild pode escapar do frame nativo; quando o player loop do
jogo a captura, o resto do hook (incluindo o publish) nao roda naquele frame.
Enquanto o local esta vivo e o getter falha, o rebuild aborta repetidamente e o
gate de 400 ms esconde o overlay; quando o local esta morto, `get_current`
devolve null e o trecho local deixa de ser exercitado, o rebuild completa e o
ESP desenha. O mecanismo exato que disparava o raise no estado vivo (PlayerData
do mapa sem `+0xA8`, por exemplo) e provavel; o patch remove as duas chamadas do
binario, portanto nao depende de qual delas era.

### R2 — assimetria do filtro de distancia (confirmado por codigo + host-sim)

Codigo antigo (`v25_runtime.cpp:977-978` antes do fix):

```cpp
const float distance = local ? HitboxMath::length(HitboxMath::sub(world,local_pos)) : 0.0f;
if((ctl.flags&RF_ESP_DISTANCE) && distance > ctl.max_distance) continue;
```

`local_pos` era preenchido por `(void)actor_world_position(local,local_pos)` e o
retorno era ignorado; se o Transform do local nao resolvia, `local_pos` ficava
`{0,0,0}` e `distance = |world|`. Com `RF_ESP_DISTANCE` ligado e
`max_distance` default 250 m:

- local VIVO e `local_pos` nao resolvido -> `distance=|world|`; numa arena com
  coordenadas alem de 250 m **todos** os atores sao descartados;
- local MORTO (`local == null`) -> `distance = 0` para todo ator; o mesmo filtro
  deixa passar todo mundo.

E exatamente a assimetria relatada. O host-sim reproduz: T8 mostra a logica
antiga mantendo 0 de 3 atores no caso vivo-sem-posicao e 3 de 3 no caso morto;
com `distance_allows` mantem 3 de 3 nos dois.

### R3 — filtro de time descartava o frame inteiro por contexto desconhecido (confirmado por codigo)

`decide_team` (`esp_policy.hpp:13-29`) retornava `keep=false` para ator/time
desconhecido quando havia filtro pedido e `show_unknown=0`. Uma falha do getter
do time do local (ou de um ator) com o filtro ligado podia zerar o frame. O
helper `decide_team_with_context` agora devolve `keep=true, unknown=true` sempre
que `team<0` ou `local_team<0`; o filtro legitimo so e aplicado com contexto
completo.

## 3. O que mudou

`android_runtime/v25_runtime.cpp`

- `transform_alive` (334): alem de `tr != null`, exige que o ponteiro nativo
  `Transform+0x10` seja plausivel; evita chamar `0x2BD059A` sobre Transform
  reciclado (que iria a `0x2BD5BF6` -> raise).
- `player_data_team` (351): **nao chama mais** `RVA_TEAM_PROPERTY 0x1B870A7`.
  Le direto `[pd+0xA8] -> [state+0xC8]` com `plausible_ptr` em cada passo e
  converte valor negativo em `-1` (desconhecido). Mesma semantica do getter,
  sem o raise de `0x1B870BB`.
- Bloco local (901-940): `get_current` so e chamado com
  `manager+0x70` (roster) e `manager+0x88` (id) nao nulos; `PlayerData` vem de
  `local+0x138` (nao mais do mapa `manager+0x58`); `local_pos_valid` e
  `local_team_valid` registram se o contexto resolveu; se nao resolveu, sai um
  evento `LOCAL degrade ... filters=passthrough` (amostrado a cada 2 s).
- Loop (1017-1025): usa `EspPolicy::decide_team_with_context` e
  `EspPolicy::distance_allows`. Sem `local_pos` valido o filtro de distancia vira
  passthrough; sem time conhecido o ator entra como desconhecido e **nao**
  descarta o frame.
- `a.distance = local_pos_valid ? distance : -1.0f` (1034): sinaliza contexto
  ausente ao overlay em vez de publicar `0.0m` enganoso.
- `hook_late_update` (1266-1283): recuperacao do `g_rebuild_guard`. Se uma
  excecao escapar de um rebuild, o flag pode ficar preso e todo rebuild
  seguinte seria pulado como reentrante (publish parado para sempre). Se o
  guard estiver setado ha > 1 s, e limpo e logado `stale rebuild guard cleared`.
  Todos os rebuilds sao main-thread, entao a limpeza e segura.

`v25_port/esp_policy.hpp` (35-53)

- `decide_team_with_context`: contexto incompleto nunca descarta.
- `distance_allows`: sem posicao do local o filtro e passthrough.

`modding.cpp` (3289)

- O HUD de distancia (`%0.1fm`) so desenha quando `a.distance >= 0`; o sentinela
  `-1` nao aparece como `0.0m`.

`tests/`

- `runtime_publish_sim_v26.cpp`: T7 (contexto desconhecido degrada) e T8
  (assimetria vivo/morto do filtro de distancia, antigo vs novo).
- `esp_policy_test.cpp`: asserts dos dois helpers novos.

## 4. Prova estatica (binario final)

No payload recompilado `libwaydroid_v25_runtime.so` (`sha256 e129c8d1...`):

- `0` referencias aos imediatos `0x1b870a7` (team getter que levanta NRE) e
  `0x1b5313e` (get_current_player_data). As chamadas foram removidas, nao apenas
  guardadas.
- `actor_team` compilado: valida `[actor+0x138]`, `[pd+0xA8]`, `[state+0xC8]`
  com comparação de faixa e retorna `-1` em qualquer falha; chama
  `Reactive<int>.get_Value 0x1ECDE25` apenas com `prop` nao nulo.
- `actor_world_position` compilado: valida `[actor+0xE0]` e `[tr+0x10]` antes de
  chamar `Transform.get_position 0x2BD059A`.
- Strings de diagnostico presentes: `LOCAL degrade ...`,
  `local_ok={pos:%u,team:%u}`, `stale rebuild guard cleared`.

Disassembly de referencia da libil2cpp instalada (read-only):

```
0x1B5313E get_current_player_data: ... 0x1B531B1 call 0x13F3BC7 (NRE)
0x1B870A7 team: 48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3
                0x1B870BB call 0x13F3BC7 (NRE se pd+0xA8==0)
0x1B56016 get_current: 0x1B560AF call 0x13F3BC7 (NRE se manager+0x70==0)
```

## 5. Build, verify e dist

| Etapa | Resultado |
|---|---|
| `g++ -std=c++17 -DWAYDROID_RUNTIME_HOST_SIM -fsyntax-only ...` | PASS (sem warnings novos) |
| `cmake --build build -j$(nproc)` | PASS (`build/waydroid_overlay`) |
| `tools/build_android_payloads.sh` (x86_64, API 33, NDK r26d) | PASS |
| `python3 tools/verify_offsets_6000_3_29.py` | `OFFSETS_6000_3_29=PASS` |
| host-sim `tools/run_runtime_publish_sim_v26.sh` | `RESULT: OK` (T1..T8) |
| `tests/esp_policy_test.cpp` | `esp-policy-ok` |
| Match Hub protocol/command/re RE | `...=PASS` |
| postmatch visual / fps90 gate | `PASS` |
| `tools/package_dist.sh` | `Dist pronto` |

Artefatos:

```
payload  /home/gullin/cops/payloads/x86_64/libwaydroid_v25_runtime.so
         sha256 e129c8d120a63cea96d9675b8c504f033e57a5acd78bf16af7ed9203524007b2
overlay  /home/gullin/cops/dist/bin/waydroid_overlay
         sha256 960424fdd6b19d02b2b5e190fbcaacf3d350bab1a7438c513bb0d0b98a9b147a
dist     /home/gullin/cops/dist/payloads/x86_64/libwaydroid_v25_runtime.so (mesmo hash)
manifest v25_runtime_source_sha256=95f6d1f1ed02948d6b18a7e56fd3c4de40439b41d8da147c0f6d25653badb7df
```

`tests/injection_flow_sim_v26.sh` nao fecha nesta rodada por ambiente: o script
exige `waydroid shell` como root e nao ha sessao/root disponivel (falha antes de
tocar o runtime; nao e regressao do patch).

## 6. O que ainda depende de validacao ao vivo

1. Injetar o payload `e129c8d1...` + overlay `960424fd...` e confirmar que o ESP
   desenha com o local VIVO (sintoma primario).
2. Ler `logcat -s V25_X86_RUNTIME` e o HUD: procurar `LOCAL degrade ...` e
   `local_ok={pos:0,...}` / `{...team:0}`. Se aparecer, o contexto do local nao
   resolve e o ESP segue desenhando por degradacao (esperado).
3. Confirmar que o filtro de time/distancia **legitimo** continua valendo quando
   o contexto esta completo (`local_ok={pos:1,team:1}` e atores fora do raio
   somem).
4. Revalidar o crash de fim de partida: a recuperacao de guard e os null-checks
   reduzem a familia `excecao gerenciada dentro do hook`, mas so a partida real
   fecha isso.
5. Responder no canal `reports/CHANNEL_V27.md` (mensagens #1/#2) se o
   `Error 8720` observado antes era NullReferenceException vinda do hook e se
   `get_current` fica null no estado morto; isso decide entre R1 e R2 como causa
   dominante.

## 7. Comandos reproduziveis

```bash
cd /home/gullin/Downloads/stable-match-hub-v26

# host-sim (codigo de producao, sem root/jogo)
tools/run_runtime_publish_sim_v26.sh
g++ -std=c++17 -Wall -Wextra -Wpedantic -I. tests/esp_policy_test.cpp -o /tmp/esp && /tmp/esp

# prova de que as chamadas raise-capable sumiram do payload
OD=/home/gullin/Android/Sdk/ndk/26.1.10909125/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-objdump
P=/home/gullin/cops/payloads/x86_64/libwaydroid_v25_runtime.so
"$OD" -d --no-show-raw-insn "$P" | grep -c '1b870a7\|1b5313e'   # 0

# build + verify + dist
g++ -std=c++17 -DWAYDROID_RUNTIME_HOST_SIM -fsyntax-only android_runtime/v25_runtime.cpp -Iv25_port
cmake --build build -j$(nproc)
BUILD_DUMPER=0 ABIS=x86_64 ANDROID_API=33 \
  ANDROID_NDK_HOME=/home/gullin/Android/Sdk/ndk/26.1.10909125 \
  tools/build_android_payloads.sh
python3 tools/verify_offsets_6000_3_29.py
tools/package_dist.sh
```