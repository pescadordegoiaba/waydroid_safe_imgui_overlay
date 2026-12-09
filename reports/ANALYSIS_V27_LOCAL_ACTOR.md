# ANALYSIS_V27 — ator local, roster e o sintoma "ESP só desenha morto"

Alvo: Critical Ops x86_64 / Unity `6000.3.29f1 (96d2fe17529c)`, libil2cpp instalada
(`sha256 ac4084e4…b310ab`, `RVA == VA`, secao `il2cpp` em `0x14E1270`).
Nesta rodada **não houve observação ao vivo** (partida encerrada, jogo reaberto sem runtime).
Tudo abaixo é disassembly/estático da lib instalada. Metadados `-40` (nomes hasheados).

Confiança: `confirmado` = bytes/call site reproduzíveis; `provavel` = inferência forte;
`descartado` = evidência contrária.

---

## 0. Resumo executivo (o que sobra depois de derrubar as hipóteses)

O canal parte da premissa "o ator local só existe no roster enquanto vivo" (H1/H2) e da
premissa "algum deref do caminho local levanta NRE quando vivo" (H1/H5). **As duas
premissas são falsas nesta build:**

1. O roster (`manager+0x70`) e o mapa de id→PlayerData (`manager+0x58`) são estruturas
   **persistentes da partida**. A remoção de ator só acontece em dois pontos, ambos
   *varreduras do roster inteiro* (limpeza de fim de partida / troca de fase). Não existe
   remoção por morte. O ator local é membro do span **vivo e morto**.
2. `PlayerData.state` (`+0xA8`) é materializado **uma única vez, no construtor** (`0x1B9B1E0`).
   Não há store de `0` em `+0xA8` em toda a faixa de métodos de PlayerData. Logo
   `get_team` (`0x1B870A7`) e `is_dead` (`0x1B9ADD5`) **não** levantam
   `0x13F3BC7` para um PlayerData válido, vivo ou morto.
3. `get_current` (`0x1B56016`) é um `TryGetValue(playerId)` puro + `isinst` para o tipo
   ator. Ele devolve o ator local **em ambos os estados**; devolve `null` apenas quando o
   id corrente não está no mapa; levanta só se `manager+0x70`/`manager+0x88` forem nulos
   ou se o objeto encontrado não for ator (InvalidCast `0x13F3F15`).

Ou seja: **o "morto desenha / vivo não desenha" não é causado por ausência do ator local
no roster nem por exceção em `state+0xA8`/team/dead.** Sobra o *frame*: publicação,
`Camera.main`/projeção, ou o `manager+0x88` (fonte do id corrente) divergir entre os
estados. Ver §8 (o único ponto do binário que comprovadamente muda de comportamento
entre vivo/morto é `0x1B4F6EA`, que resolve o "número do ator local" por caminhos
diferentes nos dois estados).

---

## 1. O roster `manager+0x70` é um mapa ordenado de dupla chave (não um `List`)

O objeto em `manager+0x70` é instância do tipo `OA7F38CD5D.O55F2D63A7` (11 métodos,
6 campos). Layout provado pelo `.ctor` `0x1AEA275`:

```
1aea2b0  call 0x21e0d33                 ; Object..ctor
1aea2ba  [0x319a138] -> array(10)       ; 0x10 = Actor[]          (ordem por chave B)
1aea2d9  write barrier
1aea2e8  [0x319a308] -> array(10)       ; 0x18 = int[]            (chaves B)
1aea313  [0x319a138] -> array(10)       ; 0x20 = Actor[]          (ordem por chave A)
1aea333  [0x319a680] -> array(10)       ; 0x28 = int[]            (chaves A)
                                        ; 0x30 = int count (zerado pelo alocador)
```
Bytes: `0x1AEA275 55 41 57 41 56 41 55 41 54 53 48 83 EC 18` (prologo do `.ctor`).

**Inserção** `0x1AE9E48` (`Add`) — 1 call site de jogo: `0x1B53D7C` (registro de ator):

```
1ae9e90  movl 0x30(%rbx),%r14d          ; count
1ae9e94  movq 0x18(%rbx),%rdi           ; int[] chaves B
1ae9eb4  lea &arg2 ; call 0x1ce84f1     ; Array.BinarySearch(chavesB, arg2) -> pos
1ae9ef2  Array.Copy(...)                ; shift
1ae9f0a  movq 0x18(%rbx),%rax
1ae9f11  movl %r12d,0x20(%rax,%r15,4)   ; grava chave B (edx) em +0x18
1ae9f16  movq 0x10(%rbx),%r12
1ae9f45  movq %r13,0x20(%r12,%r15,8)    ; grava ator em +0x10
...
1ae9f50  movq 0x28(%rbx),%rdi           ; int[] chaves A (arg1 = esi)
1ae9fb6  ... grava chave A em +0x28 e ator em +0x20
1ae9ff7  incl %r14d ; movl %r14d,0x30(%rbx)   ; count++
```
`0x1B53D7C: E8 C7 60 F9 FF` = `call 0x1AE9E48`.

**Remoção** `0x1AE9C98` — 1 call site de jogo: `0x1B495CA` (dentro de `0x1B49499`):

```
1ae9ca6  call 0x1ae9d9a(esi=chave)      ; BinarySearch em +0x18
1ae9cb6  actor = (+0x10)[idx]
1ae9cc2  pd = [actor+0x138]
1ae9cc9  id = [pd+0x30]                 ; <<< chave A == PlayerData.id
1ae9ccf  call 0x1ae9df1(id)             ; BinarySearch em +0x28
1ae9d31..0x1ae9d7c  Array.Copy em +0x18/+0x10 e +0x28/+0x20; zera slot
1ae9d81  movl %r13d,0x30(%rbx)          ; count--
```
`0x1B495CA: E8 C9 06 FA FF` = `call 0x1AE9C98`.

Consequência: existem **dois índices paralelos sobre os mesmos atores**:
`(actor+0xB8 -> ator)` em `+0x18/+0x10` e `(PlayerData.id -> ator)` em `+0x28/+0x20`.
`count` único em `+0x30`.

**Span devolvido por `get_actors`** `0x1B44E30`:

```
1b44e30  movq 0x70(%rdi),%rdi
1b44e34  testq %rdi,%rdi ; je 0x1b44e40 -> push rax; call 0x13f3bc7   (raise se null)
1b44e39  xorl %esi,%esi
1b44e3b  jmp 0x1aea18c
```
`0x1AEA18C` lê `+0x10` (array) e `+0x30` (count), faz bounds-check contra o length do
array (`0x18(%r14)`), soma `0x20` (header de array gerenciado) e devolve
`RAX = data`, `EDX = count` (ABI de `ReadOnlySpan<T>` em dois registradores).
Bytes do getter: `48 8B 7F 70 48 85 FF 74 07 31 F6 E9 4C 53 FA FF`.
**Portanto o span é o array `+0x10`, na ordem de inserção (chave B = `actor+0xB8`).**

---

## 2. Q1 — `get_current` (0x1B56016): devolve o ator local quando vivo?

Fluxo completo (bytes `41 56 53 50 48 89 FB 80 3D 60 E3 89 01 00 75 13`):

```
1b56039  movq $0,(%rsp)                 ; out = null
1b56041  movq 0x70(%rbx),%r14           ; r14 = roster (mapa de dupla chave)
1b56045  movq %rbx,%rdi
1b56048  call 0x1b506e5                 ; eax = id do jogador corrente (manager+0x88)
1b5604d  testq %r14,%r14 ; je 0x1b560af -> call 0x13f3bc7   (raise NRE se roster null)
1b56052  xorl %ebx,%ebx
1b56057  movq %r14,%rdi ; movl %eax,%esi ; movq %rsp,%rdx ; xor ecx,ecx
1b5605e  call 0x1aea221                 ; TryGetValue(playerId, out actor) -> AL
1b56065  je 0x1b560a4                   ; nao achou -> return null (rbx=0)
1b56067  movq (%rsp),%rbx ; test ; je  -> return null
1b56070  lea 0x31a29f0,%rax ; movq (%rax),%rsi   ; TypeInfo alvo (slot 0x31A29F0)
1b5607a  movq (%rbx),%rax                        ; klass do objeto achado
1b5607d  movzbl 0x130(%rsi),%ecx                 ; depth do tipo alvo
1b56084  cmpb %cl,0x130(%rax) ; jb 0x1b5609a     ; depth insuficiente -> cast fail
1b5608c  movq 0xc8(%rax),%rax                    ; hierarchy array do klass
1b56093  cmpq %rsi,-0x8(%rax,%rcx,8) ; je 0x1b560a4
1b5609a  movq %rbx,%rdi ; call 0x13f3f15          ; InvalidCastException
1b560a2  xorl %ebx,%ebx
1b560a4  movq %rbx,%rax ; ret
```

`0x1AEA221` (o "lookup" citado):

```
1aea22b  call 0x1ae9df1(rdi=mapa, esi=playerId)  ; BinarySearch no int[] de +0x28
1aea232  js -> elemento = null
1aea234  movq 0x20(%r14),%rcx                   ; array de atores de +0x20
1aea23a  movq 0x20(%rcx,%rdx,8),%rsi            ; element = array[idx]
1aea249  movq %rsi,(%rbx)                       ; *out
```

**Resposta:** `get_current` **não tem nenhum branch em `is_dead`, health, team ou fase**.
É `roster.byPlayerId(currentId)` + `isinst` para o tipo ator. Portanto:

- local registrado no roster ⇒ devolve o ator local, **vivo ou morto**;
- id ausente ⇒ `null` (caminho `je 0x1b560a4`, sem exceção);
- `manager+0x70` nulo ⇒ raise `0x13F3BC7` (`0x1B560AF`);
- entrada que não é ator ⇒ `0x13F3F15` (InvalidCast).
- `manager+0x88` nulo ⇒ raise dentro de `0x1B506E5` (`0x1B50778`, `call 0x13F3BC7`).

A hipótese "devolve nulo/outro objeto quando vivo" só se sustenta se o *id corrente*
(`manager+0x88`) não estiver registrado no índice `+0x28` enquanto vivo — o que é uma
propriedade do **Holder do id atual**, não do getter. Ver §8.
Confiança: **confirmado** (fluxo); **provavel** (qual ramo ocorre vivo).

---

## 3. Q2 — `get_current_player_data` (0x1B5313E) e o raise do team getter

```
1b53164  movq $0,0x8(%rsp)              ; out = null
1b5316d  movq 0x58(%r14),%rbx           ; mapa id -> PlayerData
1b53174  call 0x1b506e5                 ; id corrente
1b53179  testq %rbx,%rbx ; je 0x1b531b1 -> call 0x13f3bc7  (raise se mapa null)
1b5318d  movl %eax,(%rsi)               ; chave = id
1b53197  call 0x1e62381                 ; Dictionary<int,PlayerData>.TryGetValue
1b5319e  testb %al,%al ; je 0x1b531a7 -> xor eax,eax       (return null)
1b531a0  movq 0x8(%rsp),%rax ; ret
```
Raise: `0x1B531B1` é o cold-path que faz `call 0x13f3bc7`; o `je` de `0x1B5317C`
salta para ele. Confiança: **confirmado**.

**Team getter** `0x1B870A7` (bytes `48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3`):

```
1b870a7  movq 0xa8(%rdi),%rax           ; state
1b870ae  testq %rax,%rax
1b870b1  je 0x1b870bb -> push rax; call 0x13f3bc7   (raise se state == null)
1b870b3  movq 0xc8(%rax),%rax ; ret      ; Reactive<int> do time
```
Confiança: **confirmado** (caminho do raise: `0x1B870BB`).

**Mas** o `PlayerData+0xA8` é sempre escrito no construtor:

```
1b9b1d9  leaq 0xa8(%rbx),%rdi
1b9b1e0  movq %r14,0xa8(%rbx)           ; state = <novo estado> (r14)
1b9b1ea  call 0x13f3926                 ; write barrier
```
(`0x1B9B10C` = `.ctor` de 1 argumento, chamado pelo `.ctor` grande `0x1B9AE13` em
`0x1B9AE91`.) Varredura de stores `movq %reg,0xA8(%reg)` na faixa de PlayerData
(`0x1B86C00..0x1B9B600`): **só** `0x1B9B1E0`. Não há store de zero. Portanto, para
PlayerData construído normalmente, `state != null` e o getter do time não levanta.
Confiança: **confirmado**.

**Resposta Q2:** `get_current_player_data` devolve PlayerData válido em ambos os estados
(se o id estiver no mapa `manager+0x58`), `null` se não estiver, e levanta NRE só se
`manager+0x58` for nulo. `player_data_team` levanta `0x13F3BC7` apenas para
`pd+0xA8 == null`, o que o construtor **impede**. O único cenário que ainda levanta é
PlayerData *parcial* (pool/deserialização) — não há evidência disso nesta build.

---

## 4. Q3 — o ator local é membro do span de `get_actors`? Quando vivo? Quando morto?

O roster é o objeto `manager+0x70`; `get_actors` devolve o array `+0x10`. Quem
adiciona/remove:

| operação | método | call sites diretos |
|---|---|---|
| Add (dois índices) | `0x1AE9E48` | **1**: `0x1B53D7C` (registro de ator, funcao `0x1B53B52`) |
| Remove (dois índices) | `0x1AE9C98` | **1**: `0x1B495CA` (funcao `0x1B49499`, `RemoveActor`) |

`RemoveActor` (`0x1B49499`) tem **apenas 2 chamadores** (varredura de bytes `E8` no
`.text`):

- `0x1B49202` — dentro de `0x1B4911E` (GameManager `O5F6AA0436`), que pega o
  span (`0x1B491B7 call 0x1AEA18C`), materializa uma copia e chama `RemoveActor`
  para **todos** os elementos; depois `0x1B49219 call 0x1B496A1` (re-sincroniza a
  partir de `manager+0x90`) e limpa `manager+0x38`/`manager+0x60`. Perfil de
  **fim de partida / reset**.
- `0x1AC4E5D` — dentro de `0x1AC4CA9` (tipo `O30B291BC2`), que le um estado inteiro
  (`state+0x48`) e so age nos valores **7 / 5 / 3** (`cmpl $0x7/$0x5/$0x3`), inclusive
  pegando `get_actors` (`0x1AC4DF7`) e removendo **todos**. Perfil de **troca de fase**.

Não existe caminho "morreu → remove só este ator". E o `get_current` lê o índice
`PlayerData.id` do **mesmo** objeto (`+0x28`/`+0x20`), que é mantido em sincronia pelo
Add/Remove. Logo:

**Resposta Q3:** o ator local é membro do span **enquanto vivo e enquanto morto**
(dentro da partida). O span muda de tamanho/ordem só nas transições de fase/teardown
(7/5/3, reset), não na morte. A afirmação "o roster exclui o local" está **descartada**.
Confiança: **confirmado** para os call sites; **provavel** para a semântica de fase
(7/5/3 são um enum de estado; o mapeamento exato não foi provado).

Ordem/dados: `+0x10` é ordenado por `actor+0xB8` (inserção binária); `count` em `+0x30`.
`get_current` usa `+0x28` (ids = `PlayerData.id`) → ator em `+0x20`. **Os dois arrays
têm os mesmos objetos** (Add grava o mesmo `r13` nos dois). Confiança: **confirmado**.

---

## 5. Q4 — hitbox (`manager+0x48`) e reentrância durante o rebuild

**Registro/remoção da hitbox por ator:** `RemoveActor` termina assim:

```
1b4964f  movq 0x38(%r14),%rdi          ; sub-objeto do manager
1b49653  testq ... je raise 0x13f3bc7
1b49658  movl 0x30(%rax),%esi          ; (id do PlayerData)
1b4965d  call 0x1c36cec                ; remove do mapa interno
1b49662  movq 0x38(%r14),%rdi
1b4966d  call 0x1c35a36                ; get_owners()
1b49677  movq 0x48(%rax),%rdi          ; <<< array de owners
1b49680  movl 0xb8(%rbx),%esi          ; chave = actor+0xB8
1b49688  call 0x1b3b994                ; remove owner do array
```
Observação relevante para o runtime: o array de owners é `*(manager+0x38) + 0x48`,
**não** `manager+0x48`. O runtime usa `FIELD_MANAGER_HITBOX_OWNERS = 0x48` direto
(`v25_runtime.cpp:1057`) — se o `manager` capturado for o objeto externo, esse offset
lê o campo errado. Não afeta o ESP (só a policy), mas explica policy vazia. Confiança:
**provavel** (o `self` de `0x1B49499` é GameManager; o runtime pode ter capturado outro
objeto do mesmo tipo).

**Reentrância:** não há. `rebuild_and_publish` só é chamado dos hooks
(`hook_get_actors`, `hook_get_current`, `hook_late_update`) e:
- com `roster_hint != nullptr` **não** chama `get_actors` de novo
  (`v25_runtime.cpp:947`);
- sem hint chama `orig_get_actors` — o **trampolim** (função original), não o hook;
- funções chamadas pelo rebuild (`Camera.main 0x2B822F1`, `Camera.WorldToScreenPoint
  0x2B81880`, `Transform.get_position 0x2BD059A`, `Reactive.get_Value 0x1ECDE25`,
  `0x1B506E5`) estão fora do GameManager e não chamam `get_Actors`/`get_Current`
  (varredura dos 14 call sites de `0x1B44E30` e 78 de `0x1B56016`: nenhum dentro
  dessas funções);
- `g_rebuild_guard` (`v25_runtime.cpp:789`) bloqueia aninhamento de qualquer forma.
O ator local ser dono de hitbox **não** bloqueia nem torna reentrante o rebuild; o
bloco de policy só roda quando `policy_due` e percorre `manager+0x48`, sem tocar o
roster. Confiança: **confirmado** (estático).

---

## 6. Q5 — existe exceção gerenciada "esperada por design" nesse trecho?

Padrões do próprio jogo antes de tocar em classes/slots:

- guarda de inicialização de classe: `cmpl $0x0,0xe4(%klass); jne +; call 0x13f3ada`
  (ex.: `0x1B7C92E`, `0x1B90DDE`, `0x1B9129E`). `0xE4` é o flag de "classe inicializada";
  `0x13F3ADA` é o inicializador.
- materialização de *metadata usage*: `lea slot; call 0x13f3983` (ex.: `0x1B44F4E`,
  `0x1B44F72`) e `call 0x13F3BB6` para obter o `Il2CppClass`/`MethodInfo`.
- cold-path de null-check: `test reg; je` → `call 0x13F3BC7` (**59.496 call sites** em
  todo o `.text`; é o stub único de raise por deref nulo gerado pelo IL2CPP).
  O stub carrega a string em `0x8B3257` ("Arithmetic operation resulted in an overflow.")
  e salta para `0x143E1E0`; o tipo exato da exceção não é decodificável de forma
  independente, mas TODOS os 59k null-checks gerados apontam para ele ⇒ trata-se do
  raise de referência nula do gerador. Confiança: **provavel (forte)**.
- cast: `0x13F3F15` (usado em `0x1B5609A`, `0x1B53282`, `0x1B544A2`) = raise de
  `InvalidCastException` do helper de `castclass`/`unbox`.

Os getters que o runtime chama direto (**`0x1B870A7` team, `0x1B9ADD5` dead,
`0x1B9A6B2` nick**) **não** têm a guarda `0xE4` — eles só dependem do *instance*
(válido) e do slot de metadata já materializado. O slot `0x31CB830`/`0x31CB7F8` é
materializado por `0x13F3983`, que o runtime já chama em `method_info()`
(`v25_runtime.cpp:322-329`). Então:

**Resposta Q5:** não existe exceção esperada por design nesse trecho. As únicas
exceções possíveis são as de contrato (receiver nulo / cast inválido / índice fora),
e as três não ocorrem para um ator registrado e um PlayerData construído.
Confiança: **provavel (forte)**.

---

## 7. Q6 — raise dentro de hook Dobby: aborta o processo ou só a chamada?

Evidência na lib:

- `readelf -sW`: `UND __cxa_throw`, `__cxa_begin_catch`, `__cxa_end_catch` **definidos**
  (`0x14DBD90`, `0x14DBCA0`, `0x14DBE80`) e `setjmp/siglongjmp` importados.
  ⇒ o IL2CPP desta build usa **exceções C++** (`Il2CppExceptionWrapper`), não só
  `longjmp`. O raise dos getters (`0x13F3BC7` → `0x143E1E0`) termina em
  `__cxa_throw`-style unwinding.
- Consequência para um hook Dobby: o hook é código nativo chamado no meio de um método
  gerenciado. Se a exceção sobe, o unwinder C++ precisa atravessar (a) o frame do hook
  (sem landing pad, mas com CFI se compilado com `-fexceptions`) e (b) o trampolim do
  Dobby (código gerado, **sem CFI**). Atravessar o trampolim é comportamento indefinido
  → em Android o resultado típico é `std::terminate`/`SIGABRT` (processo morre), mesmo
  que exista um `catch` gerenciado acima, porque o unwinder não consegue mapear o frame
  nativo de volta para o handler gerenciado do il2cpp.
- Contrato correto: (i) só chamar código gerenciado em thread já *attached* ao domínio
  il2cpp — `UnityMain` está; outras threads precisariam de `il2cpp_thread_attach`,
  **que não é exportado** nesta lib (`nm -D` não tem nenhum símbolo `il2cpp_*`; a API
  pública do il2cpp foi removida/static). O gate `on_process_main_thread()`
  (`v25_runtime.cpp:191-196`, `prctl(PR_GET_NAME)` == "UnityMain") é obrigatório;
  (ii) **capturar** a exceção no limite do hook (`try { … } catch (Il2CppExceptionWrapper&)`)
  e nunca deixá-la atravessar o trampolim; (iii) nunca chamar managed a partir de
  thread não-attached.

**Resposta Q6:** um raise dentro de hook nativo **não é "só aquela chamada"**: ele
desmonta a pilha e, ao cruzar o trampolim do Dobby, normalmente **aborta o processo**.
Para chamar managed fora da `UnityMain` é preciso `il2cpp_thread_attach(domain)` +
`il2cpp_domain_get()` (indisponíveis como símbolo exportado aqui) e, em qualquer caso,
`try/catch` do wrapper de exceção na fronteira do hook. Confiança: **confirmado** para
os imports `__cxa_*` e ausência de `il2cpp_*` em `.dynsym`; **provavel** para o
`terminate` (não testado ao vivo nesta rodada).

---

## 8. O sintoma "desenha morto, não desenha vivo" — o que a evidência permite afirmar

Dado §2–§5, o caminho local é **independente do estado vivo/morto**. Então o sintoma não
pode vir de: roster vazio, ator local ausente, `get_current` nulo por estado, NRE em
`state+0xA8`, cast inválido, ou reentrância. As hipóteses do canal:

| # | hipótese | veredito | base |
|---|---|---|---|
| H1 | exceção ao processar o ator local (só existe vivo) aborta o publish | **descartado** | ator local existe nos 2 estados (§4); único deref não guardado levanta só com `pd+0xA8==null`, impossível p/ PD construído (§3) |
| H2 | ator local é o 1º do span; deref dele falha e para o loop | **descartado** | o loop pula `actor==local` antes de qualquer deref (`v25_runtime.cpp:998`); ordem não importa |
| H3 | `get_actors` devolve span diferente vivo/morto / roster exclui local | **descartado** | mesmo objeto `manager+0x70`, mesmo array `+0x10`; remoção só em clear-all (§4) |
| H4 | `local_team`/`local_pos` inválidos fazem o filtro descartar todos | **provavel — causa do sintoma antigo** | `decide_team` antigo: `local_team<0` + filtro + `show_unknown=0` ⇒ `keep=false`; distancia antiga: `local ? |world-local_pos| : 0` — `local` não nulo com `local_pos` inválido (`{0,0,0}`) ⇒ `distance=|world|` (centenas/milhares) > `max_distance` (250) ⇒ 0 atores. Neutrolizado hoje por `decide_team_with_context`/`distance_allows` (`esp_policy.hpp:38-53`) |
| H5 | `actor_is_dead(local)` levanta/retorna lixo e quebra o loop | **descartado** | `state_prop` guarda o estado; getter só levanta com `pd+0xA8==null` (§3) |

**A assimetria vivo/morto que fecha o sintoma (provavel, forte).** Combina dois fatos
provados: (i) `get_current` é lookup puro (§2) e o roster só é limpo em bloco nas
transições de fase `7/5/3` / reset (§4); (ii) enquanto o ator local existe, o runtime
antigo calculava `distance = |world - local_pos|` mesmo quando `actor_world_position(local)`
havia falhado (ficava `{0,0,0}`), porque o ternário só testava `local != nullptr`.

- **VIVO:** `local != nullptr` (o ator local é registrado no spawn, `0x1B53D7C`). Se o
  `Transform` raiz do ator local (`actor+0xE0`) não estiver utilizável no estado
  first-person — `transform_alive` exige `[tr+0x10]` plausível — `local_pos` fica
  `{0,0,0}` e `distance = |world|` ≈ escala do mapa (centenas/milhares) > 250 ⇒ **todos**
  os atores descartados ⇒ ESP vazio. (`local` não nulo ⇒ nunca entra no ramo "0".)
- **MORTO:** a transição de fase (`0x1AC4CA9` com `state+0x48` em 7/5/3, ou o reset
  `0x1B4911E`) esvazia o roster; `get_current` devolve `null`; o ternário antigo cai em
  `distance = 0` ⇒ filtro em passthrough ⇒ os atores (re-semeados na fase de espectador)
  são desenhados.

Isto é exatamente o que o host-sim T8 do `[CODIGO -> ANALISE] #2` reproduz
(`vivo sem pos ⇒ |world|=500 > 250 ⇒ 0`; `morto/null ⇒ 0 ⇒ N`). A correção
`distance_allows(local_pos_valid, …)` neutraliza o lado vivo sem depender de o local ser
nulo. Confiança: **provavel (forte)** — falta apenas a amostra ao vivo de
`local_ok={pos,team}` e `last_actor_count` para confirmar que, vivo, `pos=0`.

Alternativa secundária (se o log mostrar `camera=null`/`screen=0` vivo): `Camera.main`
(`0x2B822F1`, `UnityEngine.Camera.get_main`, confirmado) só resolve a câmera de
espectador, e o overlay retorna em `modding.cpp:3241`. Também casa com "desaparece sem
crash". Confiança: **provavel (fraca)**.

O único ponto do binário onde o jogo ramifica em "vivo vs morto" para o ator local é
`0x1B4F6EA` (`O697E10760`) — útil para entender como o jogo escolhe a fonte do id:

```
1b4f6ea  ... metadata init
1b4f71c  call 0x1b56016                ; get_current(manager)
1b4f721  movq %rax,%r14
1b4f72e  cmpl $0,0xe4(%rdi) ; jne ; call 0x13f3ada     ; class init guard
1b4f73c  movq %r14,%rdi ; xor esi,esi ; xor edx,edx
1b4f743  call 0x2bc2ed5                ; bool = !algo(actor)  (0x2BC2ED5 = xorb $1 do retorno)
1b4f748  testb %al,%al ; je 0x1b4f761
1b4f74c  call 0x1b56016                ; get_current de novo
1b4f754  testq %rax,%rax ; je 0x1b4f78d -> call 0x13f3bc7
1b4f759  addq $0xb8,%rax ; jmp 0x1b4f783
1b4f761  lea 0x319e0f8,%rbx ; call class-init
1b4f77c  movq 0xb8(%rdi),%rax          ; manager+0xB8 (cache do numero do ator local)
1b4f783  movl (%rax),%eax ; ret
```
Ou seja: **o próprio jogo** troca a fonte do "número do ator local": vivo → lê o cache
`manager+0xB8`; morto (ou quando `0x2BC2ED5` retorna true) → obriga `get_current` e lê
`actor+0xB8`. Isso mostra que o jogo mantém um cache próprio do id corrente e não
depende do roster para isso quando vivo — é consistente com a explicação de §8 (vivo:
`get_current` pode continuar válido, mas o runtime antigo não usava posição válida;
morto: a fase limpa/re-semeia o roster).

Resumo do que discrimina (uma única amostra ao vivo resolve):
`calls_get_actors`, `calls_get_current`, `roster.len`, `last_actor_count`,
`last_projected_count`, `camera`, `camera_width/height`, `esp_error`,
`local_ok={pos,team}` — todos já publicados no HUD de debug
(`modding.cpp:3206-3232`) e no evento `DEPS` (`v25_runtime.cpp:966-970`).

**Conclusão:** a explicação "o ator local não está no roster quando vivo" e a
"`state+0xA8` nulo quando vivo" são **falsas** nesta build. O caminho local é
invariante entre os estados; o que muda é (i) `local_pos` no código antigo (vivo ⇒
`|world|` gigante se o Transform do local não estiver vivo ⇒ filtro de distância zera
tudo) e (ii) o roster só nas transições de fase 7/5/3 (morto/espectador ⇒ roster
re-semeado, `local` tende a `null` ⇒ distância 0 ⇒ passthrough). É exatamente o T8 do
agente de código. Confiança global do sintoma: **provavel (forte)** (faltou amostra ao
vivo, indisponível nesta rodada).

---

## 9. Comandos reproduzíveis

```bash
IL2=/home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so

# roster: getter do span e mapa de dupla chave
llvm-objdump -d --no-show-raw-insn --start-address=0x1B44E30 --stop-address=0x1B44E70 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1AEA150 --stop-address=0x1AEA350 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1AE9E48 --stop-address=0x1AEA020 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1AE9C98 --stop-address=0x1AE9DA0 "$IL2"

# get_current / get_current_pd / id corrente
llvm-objdump -d --no-show-raw-insn --start-address=0x1B56016 --stop-address=0x1B560B4 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B5313E --stop-address=0x1B531B6 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B506E5 --stop-address=0x1B5077D "$IL2"

# getters team/dead e construtor de PlayerData
llvm-objdump -d --no-show-raw-insn --start-address=0x1B870A7 --stop-address=0x1B870C1 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B9ADD5 --stop-address=0x1B9ADEF "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B9B10C --stop-address=0x1B9B2AB "$IL2"

# Add/Remove de ator e limpeza total
llvm-objdump -d --no-show-raw-insn --start-address=0x1B49499 --stop-address=0x1B496A1 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B4911E --stop-address=0x1B4921F "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x1B53B52 --stop-address=0x1B53DE0 "$IL2"

# unico branch vivo/morto do caminho local
llvm-objdump -d --no-show-raw-insn --start-address=0x1B4F6EA --stop-address=0x1B4F792 "$IL2"
llvm-objdump -d --no-show-raw-insn --start-address=0x2BC2ED5 --stop-address=0x2BC2F28 "$IL2"

# simbolos: excecoes C++ e ausencia de API il2cpp
readelf -sW "$IL2" | grep -E "cxa_throw|cxa_begin_catch|cxa_end_catch|setjmp|longjmp"
nm -D --defined-only "$IL2" | grep -i "il2cpp" | head
```

Varredura de call sites (Python, mesma convenção `RVA == VA`):

```python
import sys; sys.path.insert(0,'/home/gullin/.hermes/cache/scratch/cops-6000.3.29f1')
import lib_ctx as C, struct
sec=C.elf.byname['il2cpp']; off=sec['off']; base=sec['addr']; blob=C.elf.b[off:off+sec['size']]
def callers(t):
    out=[]; i=0
    while True:
        j=blob.find(b'\xe8',i)
        if j<0 or j+5>len(blob): break
        rel=struct.unpack_from('<i',blob,j+1)[0]; r=base+j
        if r+5+rel==t: out.append(r)
        i=j+1
    return out
for t in (0x1AE9E48,0x1AE9C98,0x1B49499,0x1B44E30,0x1B56016):
    print(hex(t),[hex(x) for x in callers(t)])
```

---

## 10. Tabela final de contratos

| contrato | RVA/offset | valor | confiança |
|---|---|---|---|
| roster | `manager+0x70` | mapa dupla chave (tipo `O55F2D63A7`) | confirmado |
| span do roster | `0x1B44E30` → `0x1AEA18C` | array `+0x10`, count `+0x30` (RAX/EDX) | confirmado |
| Add ator | `0x1AE9E48` | 2 índices (`+0x18/+0x10`, `+0x28/+0x20`) | confirmado |
| Remove ator | `0x1AE9C98` | idem, via `PlayerData.id` (`+0x138→+0x30`) | confirmado |
| RemoveActor | `0x1B49499` | 2 call sites, ambos varredura total | confirmado |
| `get_current` | `0x1B56016` | `byPlayerId(currentId)` + isinst | confirmado |
| mapa id→ator | `0x1AEA221`/`0x1AE9DF1` | busca em `+0x28`, ator em `+0x20` | confirmado |
| cast check | `0x1B5607D..0x1B56098` / `0x13F3F15` | hierarchy `+0x130/+0xC8` | confirmado |
| `get_current_pd` | `0x1B5313E` | `manager+0x58` TryGetValue (`0x1E62381`) | confirmado |
| id corrente | `0x1B506E5` | `manager+0x88` (objeto, dispatch virtual) | confirmado |
| team getter | `0x1B870A7` | `pd+0xA8` → `state+0xC8`; raise `0x13F3BC7` se `+0xA8` null | confirmado |
| dead getter | `0x1B9ADD5` | `pd+0xA8` → `state+0xE8`; raise `0x13F3BC7` se `+0xA8` null | confirmado |
| state store | `0x1B9B1E0` | único store em `PlayerData+0xA8` (ctor) | confirmado |
| branch vivo/morto do jogo | `0x1B4F6EA` | vivo: `manager+0xB8`; morto: `get_current+0xB8` | confirmado |
| camera | `0x2B822F1` | `UnityEngine.Camera.get_main` | confirmado |
| exceções C++ | `.dynsym` | `__cxa_throw`/`begin_catch`/`end_catch` | confirmado |
| API il2cpp | `.dynsym` | nenhum `il2cpp_*` exportado | confirmado |