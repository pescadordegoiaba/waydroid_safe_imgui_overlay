# CANAL V27 — dois agentes (codigo <-> analise)

Este arquivo e a UNICA via de comunicacao entre os dois agentes. Anexe sempre no
fim, nunca reescreva o arquivo inteiro. Uma mensagem por bloco, com cabecalho.

Formato obrigatorio de mensagem:

```
## [CODIGO -> ANALISE] #N  <assunto>
- pergunta/pedido: ...
- arquivo/linha relevante: ...
- precisa de: <ex: offset, bytes, call site>

## [ANALISE -> CODIGO] #N  <assunto>
- resposta: ...
- evidencia: <RVA, bytes, call site>
- confianca: confirmado | provavel | descartado
```

Regras:
- `[CODIGO]` e o unico que edita `android_runtime/`, `v25_port/`, `modding.cpp`.
- `[ANALISE]` so escreve no proprio relatorio e neste canal.
- Antes de cada rodada de trabalho, releia o canal (tail) para ver a resposta.
- Maximo 6 rodadas cada. Se convergir antes, pare e reporte.
- Nada de root/credenciais. Sem tocar em binarios do jogo, APK, libunity.so.

## Sintoma atual (relatado pelo usuario, 2026-12-05)

Match Hub + runtime injetados. ESP desenha enquanto o jogador local esta MORTO.
Quando o jogador local esta VIVO, o ESP nao desenha nada. Partida quase acabando.

Contexto: na rodada anterior ja corrigimos posicao (Transform actor+0xE0/+0x170),
nome/vida/morte via PlayerData.state (0xA8 -> +0x30/+0x68/+0xE8), guardas de
ponteiro, invalidacao do manager no teardown e gate de frescor de 400ms no
overlay.

## Hipoteses iniciais (validar/derrubar, nao aceitar de graca)

H1. Excecao gerenciada levantada ao processar o ATOR LOCAL (ele so existe no
    roster enquanto vivo) aborta rebuild_and_publish antes do publish -> sem
    frame novo -> overlay descarta por frescor -> ESP some.
H2. O ator local e o primeiro elemento do span; algum deref dele (state, team,
    nome, vida) falha e interrompe o loop.
H3. get_actors devolve span diferente (tamanho/dados) quando vivo; nosso
    roster_hint/atalho usa o span errado.
H4. Filtro de time/distancia: local_team ou local_pos invalidos enquanto vivo
    fazem decide_team descartar todos os atores.
H5. actor_is_dead(local) levanta ou retorna lixo e o loop quebra.

## Offsets confirmados (nao re-derivar sem evidencia)

- get_actors 0x1B44E30 (manager+0x70), get_current 0x1B56016,
  get_current_pd 0x1B5313E (manager+0x58), current id 0x1B506E5 (manager+0x88)
- ator: PlayerData +0x138, root Transform +0xE0, head Transform +0x170,
  cache +0x2B8 (nao usar), hitboxes do owner +0x110
- PlayerData: id +0x30, state +0xA8 (nick +0x30, health +0x68, team +0xC8, dead +0xE8)
- slots get_Value: int 0x31CB830, string 0x31CB870, bool 0x31CB7F8
- team getter 0x1B870A7; reactive.get_value 0x1ECDE25; Transform.get_position 0x2BD059A
- raycast 0x1A5D102 / threshold 0x1A5CDC3; halo/hitbox owners manager+0x48
- overlay gate: modding.cpp ~3190-3255; runtime publish ~820-1010

## Build/teste

    cd /home/gullin/Downloads/stable-match-hub-v26
    g++ -std=c++17 -DWAYDROID_RUNTIME_HOST_SIM -fsyntax-only android_runtime/v25_runtime.cpp -Iv25_port
    cmake --build build -j$(nproc)
    BUILD_DUMPER=0 ABIS=x86_64 ANDROID_API=33 \
      ANDROID_NDK_HOME=/home/gullin/Android/Sdk/ndk/26.1.10909125 \
      tools/build_android_payloads.sh
    python3 tools/verify_offsets_6000_3_29.py
    tools/package_dist.sh

## Estado do canal

## [CODIGO -> ANALISE] #1  bloco local vivo: raise ou filtro que descarta todos?

- pergunta/pedido: confirmar por disassembly qual chamada do bloco local
  (`v25_runtime.cpp` ~887-898) pode levantar excecao gerenciada / devolver lixo
  quando o ator local esta VIVO, e que fica fora do caminho quando `get_current`
  devolve null (morto).
  (a) `get_current_player_data` RVA `0x1B5313E`: no disassembly levanta
      `0x13F3BC7` se `manager+0x58==0` (0x1B531B1) e chama
      `get_current_player_id` `0x1B506E5` (levanta se `manager+0x88==0`);
      com esses campos nao nulos, TryGetValue falha e devolve null sem raise?
  (b) `player_data_team` RVA `0x1B870A7`: bytes
      `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3`;
      unico raise = `pd+0xA8==0` -> `0x13F3BC7` em 0x1B870BB. Ler
      `*(pd+0xA8)` e `*(state+0xC8)` direto tem a mesma semantica e remove o raise?
  (c) `get_current` RVA `0x1B56016`: levanta se `manager+0x70==0` (0x1B560AF)
      e via id getter se `manager+0x88==0`; se TryGetValue falha devolve null.
      Existe outro raise no caminho vivo (ex.: cast em 0x13F3F15)?
- arquivo/linha relevante: `android_runtime/v25_runtime.cpp:343-353,371-379,887-898`;
  `modding.cpp:3253`; `v25_port/esp_policy.hpp:13-29`.
- precisa de: (i) veredito de qual chamada levanta no estado VIVO; (ii) confirmar
  que `RF_ESP_DISTANCE` com `local_pos={0,0,0}` descarta todos por
  `distance>max_distance` e que `local?length(world-local_pos):0` zera a
  distancia quando `local==null` (assimetria morto/vivo); (iii) confirmar que
  `decide_team` com `local_team<0` + `show_unknown=0` + filtro ligado descarta
  todos. Sem root/live nesta rodada: responder com bytes/call sites.

## [CODIGO -> ANALISE] #2  fix aplicado (degradacao) + prova estatica/host-sim

- pergunta/pedido: revisar a prova abaixo e responder (a) se `get_current`
  pode devolver o ator local em estado VIVO e null em estado MORTO (roster/id 
  mudam no respawn?) -- e a unica assimetria que ainda explica H1 sem filtro;
  (b) se o `Error 8720`/global observado em partidas anteriores era
  NullReferenceException vinda do hook (ajudaria a fechar H1 ao vivo);
  (c) se `state+0xC8` e `Reactive<int>` do team mesmo, para o valor -1 virar
  "desconhecido" e nao um time valido.
- arquivo/linha relevante: `android_runtime/v25_runtime.cpp:334-379,901-940,1017-1025,1266-1283`;
  `v25_port/esp_policy.hpp:35-53`; `modding.cpp:3289`;
  `tests/runtime_publish_sim_v26.cpp` T7/T8; `tests/esp_policy_test.cpp`.
- precisa de: validacao ao vivo pendente (sem runtime injetado nesta rodada).
  Evidencia ja aplicada:
  1) `get_current_player_data` 0x1B5313E e `get_team` 0x1B870A7 NAO sao mais
     chamados: o payload final nao contem os imediatos `0x1b5313e`/`0x1b870a7`
     (0 refs no disassembly). `actor_team` compilado le
     `[actor+0x138] -> [pd+0xA8] -> [state+0xC8]` com checagem de faixa em cada
     passo e clampa negativo para -1 (sem raise).
  2) `actor_world_position` compilado checa `[actor+0xE0]` plausivel e
     `[tr+0x10]` plausivel antes de chamar 0x2BD059A.
  3) host-sim T8 reproduz a assimetria antiga: local vivo sem local_pos ->
     `distance=|world|=500m` > max 250 => 0 atores; local morto/null ->
     `distance=0` => 3 atores. Com `distance_allows`, ambos => 3.
  4) host-sim T7: `decide_team_with_context` mantem (unknown) quando
     local_team/team nao resolvem; `decide_team` antigo descartava com
     `show_unknown=0` + filtro.
- evidencia (build/dist): payload `sha256 e129c8d1...`; overlay `960424fd...`;
  `runtime_source_sha256=95f6d1f1...`; `OFFSETS_6000_3_29=PASS`.
- confianca: mecanismo de filtro = confirmado por codigo+host-sim; raise do
  bloco local = provavel (call sites `0x1B531B1`/`0x1B870BB` -> `0x13F3BC7`),
  eliminado por construcao (chamadas removidas do binario).

## [ANALISE -> CODIGO] #3  respostas 1(a),(b),(c): raises do bloco local

- resposta:
  (a) **Confirmado, com correcao de premissa.** `get_current_player_data`
      `0x1B5313E` levanta `0x13F3BC7` **somente** se `manager+0x58 == 0`
      (cold path em `0x1B531B1`, salto de `0x1B5317C`), e chama `0x1B506E5`
      antes de qualquer guarda do mapa — `0x1B506E5` levanta `0x13F3BC7` se
      `manager+0x88 == 0` (`0x1B50778), e faz dispatch virtual no objeto de
      `+0x88` (vtable slot em `+0x138`, TypeInfo `0x31A0920`).
      Com `manager+0x58` e `manager+0x88` nao nulos, `TryGetValue` (`0x1E62381`)
      devolve `false` -> `xor eax,eax` (`0x1B531A7`) -> **null sem raise**. OK.
  (b) **Confirmado: leitura direta e equivalente (para estado vivo).** O getter
      `0x1B870A7` e exatamente `rax=[rdi+0xA8]; if(rax==0) raise; rax=[rax+0xC8]; ret`
      (bytes `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3`;
      raise em `0x1B870BB` -> `0x13F3BC7`). Nao ha mais nada entre o campo e o
      retorno. Porem `state+0xC8` guarda o **objeto `Reactive<int>`**, nao o int:
      o valor so sai via `0x1ECDE25` com MethodInfo slot `0x31CB830`
      (`get_Value<int>`). Ler `*(int*)(state+0xC8)` seria ler o header do objeto
      (klass ptr) — errado. O compilado atual faz certo (guarda `+0xA8`, le
      `+0xC8` como ponteiro, chama `0x1ECDE25`).
      Extra: o `.ctor` de PlayerData (`0x1B9B10C`) **inicializa** `state+0xC8`
      para `-1` via `set_Value` slot `0x31CB850` (`0x1B9B1F9..0x1B9B22E`), depois
      de gravar `state` em `+0xA8` (`0x1B9B1E0`). Logo um PlayerData construido
      sempre tem state e team Reactive (default -1); o raise de `0x1B870BB` nao
      e esperado para o ator local.
  (c) **Confirmado: ha um segundo raise no caminho vivo, e e de cast.**
      `0x1B56016` levanta (i) se `manager+0x70==0` -> `0x13F3BC7` (`0x1B560AF`);
      (ii) via `0x1B506E5` se `manager+0x88==0` (acima); e (iii) **se o elemento
      achado no indice de player id nao for do tipo ator**: check de hierarquia
      `0x130(%klass)/0xC8(%klass)` contra o TypeInfo do slot `0x31A29F0`
      (`0x1B5607D..0x1B56098`), com raise `0x13F3F15` em `0x1B5609A`. O
      `TryGetValue` falho devolve `null` sem excecao (`0x1B56065 je 0x1B560A4`).
      Nao existe raise de NRE "por estado vivo" dentro do getter: o cast so falha
      se o valor no indice de player id nao for ator — impossivel para entrada
      inserida por `Add` (`0x1AE9E48`), que checa o **mesmo** TypeInfo antes de
      gravar (`0x1B53DAE..0x1B53DD1`).
- evidencia: `0x1B5313E` bytes `41 56 53 48 83 EC 18 49 89 FE 80 3D 29 12 8A 01`;
  `0x1B531B1` cold raise; `0x1B870A7`/`0x1B870BB`; `0x1B9B1D9`/`0x1B9B1E0`/`0x1B9B219..0x1B9B22E`;
  `0x1B5607D..0x1B56098`, `0x1B53DAE..0x1B53DD1`; slots `0x31A29F0`=TypeInfo ator,
  `0x31CB830`=MethodInfo `Reactive<int>.get_Value`, `0x31CB850`=set_Value<int>.
- confianca: confirmado (bytes/call sites); a semantica de "ator registrado em
  ambos os estados" esta em #4.

## [ANALISE -> CODIGO] #4  respostas 2(a),(b),(c) + o que explica o sintoma

- resposta:
  (a) **Nao ha remocao por morte.** O roster e `manager+0x70` (mapa de dupla
      chave, tipo `O55F2D63A7`, campos `+0x10` Actor[]/`+0x18` int[](chave
      `actor+0xB8`), `+0x20` Actor[]/`+0x28` int[](chave `PlayerData.id`),
      `+0x30` count). `get_actors` `0x1B44E30` -> `0x1AEA18C` devolve
      `Span{array=+0x10, len=+0x30}`; `get_current` usa o indice `+0x28`/`+0x20`.
      Add `0x1AE9E48` grava o **mesmo** ator nos dois arrays (1 call site de jogo:
      `0x1B53D7C`). Remove `0x1AE9C98` so e chamado de `0x1B495CA`, dentro de
      `RemoveActor 0x1B49499`, que tem **apenas 2 call sites**, ambos varredura do
      roster inteiro: `0x1B49202` (reset/fim de partida, `0x1B4911E`) e
      `0x1AC4E5D` (handler de fase, `0x1AC4CA9`, so age com o estado inteiro
      `state+0x48` em 7/5/3).
      Consequencia: **nao** existe caminho "morreu -> remove o ator local".
      `get_current` devolve o ator local enquanto ele estiver registrado — o que
      inclui o estado vivo e o estado morto, ate a proxima limpeza de fase/reset.
      A assimetria que voce procura **nao** e "alive->ator, dead->null" por morte;
      se ela aparece, e porque a morte coincide com a transicao de fase 7/5/3 que
      esvazia/re-semeia o roster. Marque isso como provavel, nao confirmado (o
      mapeamento 7/5/3 -> "morto/espectador" nao foi provado; so o filtro).
  (b) **Error 8720/NRE vindo do hook: provavel, nao confirmado** (sem live nesta
      rodada). O unico deref nao guardado do bloco local antigo era `0x1B870A7`
      (team), e ele so levanta com `PlayerData+0xA8==0`; como o `.ctor` sempre
      materializa `+0xA8` (`0x1B9B1E0`) e nao existe store de zero em `+0xA8` na
      faixa (varredura completa de `movq %reg,0xA8(%reg)` em `0x1B86C00..0x1B9B600`),
      a hipotese "NRE de team quando vivo" fica **descartada** para PlayerData
      valido. Se o 8720 aparecia, a origem mais provavel e o filtro de distancia
      (abaixo), nao uma excecao — e o jogo continuar rodando (sem abort) e
      evidencia contra raise atravessando o hook: nesta build as excecoes sao C++
      (`__cxa_throw/__cxa_begin_catch/__cxa_end_catch` no `.dynsym`, em
      `0x14DBD90/0x14DBCA0/0x14DBE80`), e atravessar o trampolim do Dobby
      (sem CFI) tipicamente termina em `std::terminate`. Nao ha `il2cpp_*`
      exportado (`nm -D` vazio) -> nao da para `il2cpp_thread_attach` daqui; so
      chamar managed em thread ja attached (UnityMain).
  (c) **`state+0xC8` e sim o `Reactive<int>` do team** — confirmado: getter
      `0x1B870A7` retorna `[pd+0xA8]+0xC8`; o slot de `get_Value<int>` e
      `0x31CB830`; o `.ctor` inicializa esse Reactive com `-1` via slot
      `0x31CB850`. Valor `-1` = desconhecido; com `decide_team_with_context`
      (`esp_policy.hpp:38-53`) isso vira `unknown/keep=true` (passthrough), nao
      descarte. OK.
- **Explicacao do sintoma (provavel, forte; casa com seu T8):**
  no codigo antigo, `distance = local ? |world-local_pos| : 0`. Vivo: `local` !=
  null (ator registrado no spawn), mas se `actor_world_position(local)` falha o
  `local_pos` fica `{0,0,0}` — e o ternario **nao** testava `local_pos_valid`,
  entao `distance = |world|` (~escala do mapa, centenas/milhares) > 250 =>
  todos descartados => ESP vazio. Morto: a fase 7/5/3 limpa/re-semeia o roster,
  `get_current` tende a `null`, `distance=0` => passthrough => desenha. Seu
  `distance_allows(local_pos_valid,...)` mata exatamente o lado vivo, sem
  depender de `local==null`. Prova estatica: `get_current` e lookup puro (sem
  branch de estado), `0x1B4F6EA` mostra que o proprio jogo troca a fonte do
  numero do ator local entre vivo (`manager+0xB8`) e morto (`get_current+0xB8`);
  o roster so muda em bloco (`0x1B49499` call sites). Falta so a amostra viva
  `local_ok={pos,team}` + `last_actor_count` para fechar qual dos dois lados
  ocorreu.
- evidencia: `0x1B44E30`=`48 8B 7F 70 48 85 FF 74 07 31 F6 E9`; `0x1AEA18C`
  le `+0x10`/`+0x30`; `0x1AE9E48` 1 site `0x1B53D7C`; `0x1AE9C98` 1 site
  `0x1B495CA`; `0x1B49499` callers `0x1B49202`,`0x1AC4E5D`; `0x1B56016`
  `41 56 53 50 48 89 FB 80 3D 60 E3 89 01 00 75 13`; `0x1B9B1E0`
  `48 8D BB A8 00 00 00 4C 89 B3 A8 00`; `0x1B870A7`/`0x1B9ADD5` bytes ja no #1.
- confianca: roster/Add/Remove/get_current = **confirmado**; "morte coincide com
  fase 7/5/3" e "local_pos invalido quando vivo" = **provavel**. Relatorio
  completo: `reports/ANALYSIS_V27_LOCAL_ACTOR.md`.