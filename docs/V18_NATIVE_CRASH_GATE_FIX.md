# V18 — Native realmente neutro + correção do gate Threshold + watcher Error8720 não invasivo

## Evidência do `error.log` v17

A reprodução em modo Native encerrou com:

```text
ray={calls:616,native:44,miss:572,expanded:0,caller:0x1a53fec,gate_pass:0,gate_fail:50}
threshold={calls:7300,native:331,miss:6969,caller:0x19f7d22}
update8720={calls:7483,enter:7483,exit:7482,state:2,...}
err8720={source:0,global:0}
last_expanded_ms=0
```

O último breadcrumb foi um `ENTER O2E0509941.Update` em `state=2` sem `EXIT`, seguido pela perda da runtime. Logo:

1. o crash observado não exigiu `MISS -> HIT`: `expanded=0`;
2. o modo Native da v17 não era neutro: os bits de hitbox permaneciam publicados e a policy continuava existindo;
3. o hook diagnóstico direto em `O2E0509941.Update` ficava no caminho de uma exceção gerenciada e podia contaminar o unwind;
4. o gated-Ray nunca funcionou nessa sessão: `gate_pass=0`, `gate_fail=50`.

## Bug do gate confirmado por disassembly

`Geometry::Threshold @ 0x1A289C0` recebe `closest` em `RSI`. O início nativo calcula a distância quadrática e executa:

```asm
1a28a19: ucomiss (%rbx), %xmm1
1a28a1c: ja      1a28ce7
```

`RBX` é o ponteiro `closest`. Portanto `closest` é **IN/OUT**: o valor de entrada funciona como limite máximo.

A v17 fazia:

```cpp
float native_closest = 0.0f;
orig_hit_threshold(self, ray, &native_closest, false, mi);
```

Qualquer distância² positiva era maior que zero e o método saía antes da validação completa. Isso explica diretamente `gate_pass=0 / gate_fail=50`.

A v18 usa:

```cpp
float native_closest = std::numeric_limits<float>::max();
orig_hit_threshold(self, ray, &native_closest, false, nullptr);
```

O `MethodInfo` é `nullptr`, igual aos callers reais observados no disassembly (`xor %ecx,%ecx`).

A semântica do bool foi revalidada:

- `false` seleciona constante `9.0f` => raio `3`;
- `true` seleciona constante `1.0f` => raio `1`.

## Native agora é realmente neutro

Na v17, selecionar Native apenas fazia o Ray retornar o resultado original. Os flags de Head/Chest/Legs ainda chegavam ao runtime.

Na v18, o bridge não publica `RF_HITBOX_HEAD/CHEST/LEGS` quando `hitbox_mode == 1`.

Há uma segunda defesa dentro da runtime:

```cpp
hitbox_enabled = hitbox_requested && ctl.hitbox_mode == 0;
```

Ao entrar em Native, a policy ativa é limpa e os contadores da policy são zerados. ESP continua funcionando normalmente caso esteja ligado.

Isso torna Native equivalente a "hitbox desligado" para a lógica de hitbox, sem exigir que o usuário desmarque as caixas da UI.

## O hook direto de `O2E0509941.Update` foi removido

A v17 adicionava um trampoline em:

```text
O2E0509941.Update @ 0x16EA30F
```

O log confirmou que o último `ENTER` não retornou. Como o método pode lançar uma exceção gerenciada, manter um frame C++ de diagnóstico justamente nesse caminho adiciona uma variável desnecessária.

A v18 não hooka esse método.

## Como o Error8720 é observado agora

O disassembly do Update mostra que, em `state==2`, antes da checagem final do global ele executa:

```text
0x16EA8DF
0x16E6804
```

Só depois lê `306A2C0.static_fields[0]` e pode lançar `Exception("Error 8720")`.

Isso explica por que `source/global` podiam ser `NULL` no `ENTER` da v17 e ainda assim surgir um erro dentro da mesma chamada.

A v18 resolve os endereços dos campos estáticos em UnityMain uma vez e inicia uma thread nativa que os lê a cada 1 ms. Depois da resolução, a thread **não chama IL2CPP/Unity**: apenas lê os dois ponteiros já materializados e copia a string quando houver mudança.

Eventos novos:

```text
[ERROR8720_WATCH] watcher ready ... polling=1ms non-invasive
[ERROR8720_SOURCE] ...
[ERROR8720_GLOBAL] ...
[ERROR8720_ARMED] ...
```

Telemetria:

```text
watch8720={ready,polls,changes,src_field,global_field,last,change}
```

Assim a próxima reprodução não depende de o `LateUpdate` seguinte acontecer depois do erro.

## Handshake

A runtime mantém `0x1FF`, mas o bit `0x100` mudou de significado:

- v17: hook direto do `O2E0509941.Update`;
- v18: capability do watcher Error8720 não invasivo.

Build esperada:

```text
Unity 6000.3.13f1 x86_64 v18-gatefix-watch
hooks=0x1FF
```

## Validação

Execute:

```bash
./tools/run_v18_validation.sh
```

Marcadores esperados:

```text
profile-static-re-ok
threshold-inout-ok closest is upper bound; bool=false radius=3, bool=true radius=1
v18-source-guards-ok non-invasive watcher + true-native + fixed threshold gate
V18_GATE_WATCH_RE=PASS
MENU_SYNTAX_V18=PASS
VERBOSE_RING_V18=PASS
BRIDGE_WRAP_V18=PASS
ERROR_LOG_NEXT_TO_EXECUTABLE=PASS
INJECTION_FLOW_SIM_V18=PASS
V18_SOURCE_GUARDS=PASS
HITBOX_GATE_WATCH_V18_VALIDATION=PASS
```
