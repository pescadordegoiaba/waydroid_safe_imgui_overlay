# V17 — Verbose extensivo para Error 8720 / crashes

A v17 mantém a lógica funcional da v16 e adiciona instrumentação de diagnóstico. O objetivo é descobrir **onde o estado começa a divergir**, sem suprimir a exceção e sem alterar o resultado de `O2E0509941.Update()`.

## Build alvo confirmado por RE

- `libil2cpp.so`: `f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30`
- `libunity.so`: `54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d`
- `global-metadata.dat`: `213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d`
- `O2E0509941.Update`: token `0x06005009`, RVA `0x16EA30F`
- setter central do erro: RVA `0x16625D8`
- logger central: RVA `0x1662673`

O disassembly confirma a sequência `global error != null` + `state == 2` -> construção de `Exception("Error 8720")` -> raise.

## Novo hook pass-through do Update

A runtime instala um nono hook, exclusivamente diagnóstico:

- `O2E0509941.Update @ 0x16EA30F`
- assinatura usada: `void(void* self, const void* MethodInfo)`
- não há `catch`, supressão, retorno forjado ou escrita nos campos do objeto.
- a função original é chamada diretamente.

Antes da chamada original são registrados:

- `this`
- byte `state` em `this+0x21`
- dependência em `this+0x30`
- ponteiro/texto do source do erro
- ponteiro/texto do global error
- TID/thread
- caller RVA
- contadores `ENTER/EXIT`

Depois do retorno normal é registrado `EXIT`.

Se o original lançar a exceção ou não retornar normalmente, o log fica com um `ENTER` sem `EXIT`. O host também registra `update_enter_minus_exit` ao perder a runtime.

## Verbose de funções

Eventos `FUNCTION`/`BREADCRUMB` registram amostras de:

- `GetActorValues`
- `GetCurrentActor`
- `RegisterActor`
- `LateUpdate`
- AudioEvent
- BombUpdate
- `O2E0509941.Update`

A amostragem grava as primeiras chamadas, potências de dois e chamadas periódicas para reduzir overhead sem perder evolução temporal.

## Caller RVA dinâmico

`Geometry::Ray` e `Geometry::Threshold` registram o endereço de retorno convertido para RVA de `libil2cpp.so`.

Isso permite distinguir dinamicamente qual caller estava ativo imediatamente antes do problema, em vez de assumir que toda chamada vem do fluxo de tiro já conhecido.

Campos persistentes:

- `last_ray_caller_rva`
- `last_threshold_caller_rva`

## Verbose de Ray

`RAY_DECISION` diferencia:

- HIT nativo
- MISS passthrough
- reject por policy/config identity
- reject pelo Threshold nativo raio 3
- Threshold3 aceito mas matemática expandida retornou MISS
- rejeição por valores não finitos
- `HITBOX_RAY` final quando ocorre `MISS -> HIT`

O evento final inclui:

- Geometry
- caller RVA
- scale solicitada/efetiva
- `closest²` do Threshold nativo
- hitPoint
- distance
- Geometry config
- Geometry Transform

## Verbose de Threshold

`THRESHOLD_DECISION` mantém o Threshold 100% nativo e registra:

- caller RVA
- `unit_radius`
- raio semântico 1/3
- native HIT/MISS
- `closest²`
- Ray origin/direction
- Geometry/config/Transform

## Dependências e lifecycle

`DEPENDENCY` e `LIFECYCLE` registram:

- manager e sua origem
- `orig_get_actors` / `orig_get_current`
- camera
- current actor
- roster data/length
- mudança de manager/roster/local/camera
- cada Geometry selecionada para policy:
  - actor
  - hitbox array
  - entry
  - BodyPart
  - Geometry
  - config `+0x30`
  - Transform `+0x38`
  - scale
  - sucesso/falha do insert

`ANOMALY` registra condições como:

- manager nulo
- `orig_get_actors` nulo
- roster com len != 0 e data nula
- hitbox array inválido
- array >64 truncado
- Geometry nula
- Transform nulo
- config nula para hitbox selecionada
- saída Ray não finita

## Rebuild

Cada rebuild mantém:

- contador total
- begin/end monotônicos
- duração
- skips reentrantes
- roster/considered/actors/policy
- `esp_error`

Isso ajuda a detectar crash durante rebuild ou mudança brusca de lifecycle.

## Watcher Error8720

A observação dos globals foi reduzida de 100 ms para 20 ms.

Os buffers de texto passaram para 384 bytes no `RuntimeStatus`, e cada evento pode carregar até 768 bytes.

O ring-buffer aumentou para 2048 slots:

- `RuntimeLogEvent`: 824 bytes
- `RuntimeSharedBlock`: 1.697.720 bytes

O teste de burst/wrap validou 2085 eventos e a leitura dos últimos 2048 eventos pelo bridge.

## Persistência do host

`error.log` continua ao lado do `waydroid_overlay` executado.

Novos marcadores do host:

- `HOST_STATUS`: snapshot completo a cada ~1 segundo
- `HOST_LOG_GAP`: detecta perda/overwrite de seq no ring
- `HOST_RUNTIME_LOST_LAST_STATUS`: último RuntimeStatus conhecido quando o processo some
- `HOST_CRASH_CORRELATION`: resume ENTER-EXIT do Update, state, callers e timestamps antes da perda

## Handshake

A v17 possui 9 hooks. O esperado é:

```text
build='Unity 6000.3.13f1 x86_64 v17-verbose'
hooks=0x1FF
```

O bit `0x100` é o hook diagnóstico pass-through do `O2E0509941.Update`.

## O que procurar no próximo crash

Prioridade máxima:

```text
[BREADCRUMB] ENTER O2E0509941.Update ... state=2 ...
```

sem um `EXIT` correspondente.

Depois verifique:

1. `source='...'` e `global='...'` completos no mesmo ENTER;
2. `dep+0x30` e `dep_plausible`;
3. `last_ray_caller_rva` / `last_threshold_caller_rva` no `HOST_STATUS`;
4. último `RAY_DECISION`, `THRESHOLD_DECISION`, `LIFECYCLE`, `DEPENDENCY` e `REBUILD` antes do ENTER;
5. `HOST_RUNTIME_LOST_LAST_STATUS` caso o processo morra sem novo evento.

## Limitação do ambiente de validação

O sandbox usado para esta alteração não possui os development files OpenGL/GLX nem Android NDK. Por isso o executável gráfico Android/host completo não foi linkado aqui. Foram validados: runtime host-sim, bridge/controller, menu syntax, RE estática, ABI, ring-buffer, descoberta do bloco compartilhado, caminho de `error.log` e fluxo simulado de injeção.
