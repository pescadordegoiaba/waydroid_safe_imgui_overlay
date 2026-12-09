# Error 8720 runtime logger — v12

## Objetivo

A v12 adiciona um logger persistente para correlacionar o erro interno do jogo:

`1.80.0.f3358 Exception: Error 8720 O2E0509941.Update()`

O arquivo é criado ao lado do `waydroid_overlay` realmente executado e sempre se chama `error.log`.

Exemplo: se o binário executado for:

`/home/gullin/waydroid-cops/stable-error8720-logger-v12/build/waydroid_overlay`

o arquivo será:

`/home/gullin/waydroid-cops/stable-error8720-logger-v12/build/error.log`

O caminho é obtido por `/proc/self/exe`, portanto não depende do current working directory e funciona com espaços/parênteses no path.

## Arquitetura

A runtime Android não consegue gravar diretamente no diretório Linux arbitrário do overlay. Para preservar o requisito do path, a v12 usa:

1. Runtime injetada publica eventos num ring-buffer POD dentro de `RuntimeSharedBlock`.
2. Overlay drena esse ring continuamente via `/proc/<pid>/mem`.
3. Overlay persiste cada evento em `error.log` ao lado do executável.

O ring tem commit por `seq` atômico, evitando ler evento parcialmente escrito.

## Eventos persistidos

- `RUNTIME`: `JNI_OnLoad`, instalação da runtime e falhas de hook/installer.
- `CONTROL`: revision/flags/modo/escalas recebidos do overlay.
- `POLICY`: publicação da policy de hitbox e contadores BodyPart/Geometry.
- `HITBOX_RAY`: cada transformação Ray `MISS -> HIT`.
- `HITBOX_THRESHOLD`: cada transformação Threshold `MISS -> HIT`.
- `ERROR8720_SOURCE`: mudança da string source rastreada pela RE.
- `ERROR8720_GLOBAL`: mudança da string global usada pelo fluxo do Error 8720.
- `ERROR8720_ARMED`: marcador emitido imediatamente quando o global error fica não-nulo, com delta desde o último expanded hit.
- `TELEMETRY`: snapshot periódico do estado do ESP/hitbox/Error8720.

`ERROR8720_ARMED` é um marcador de correlação do estado pré-throw confirmado pela análise estática; ele não inventa nem substitui a exceção do jogo.

## Contexto adicional

Quando `ERROR8720_GLOBAL` ou `ERROR8720_ARMED` é drenado, o host adiciona uma linha `ERROR8720_CONTEXT` contendo:

- hooks e control flags;
- manager/roster/actors/projected;
- policy/bodypart mask;
- calls/native miss/native hit/expanded de Ray;
- calls/native miss/native hit/expanded de Threshold;
- `last_expanded_ms`;
- strings source/global.

Isso permite verificar se o 8720 foi armado logo após um hit expandido e qual hook estava ativo.

## Formato aproximado

```text
=== V25 ERROR 8720 RUNTIME LOG ===
session_start=2026-08-16 22:40:00.123
runtime_protocol=12
log_path=/.../build/error.log
==================================
[...][RUNTIME] JNI_OnLoad ...
[...][RUNTIME] RUNTIME installed ... hooks=0xff
[...][CONTROL] CONTROL rev=... flags=... mode=...
[...][POLICY] POLICY publish entries=... bodyparts=0x7ff ...
[...][HITBOX_RAY] HITBOX ray MISS->HIT ...
[...][ERROR8720_GLOBAL] ERROR8720 global changed ...
[...][ERROR8720_ARMED] ERROR 8720 ARMED ... since_expanded_ms=...
[...][ERROR8720_CONTEXT] ray={...} threshold={...} source='...' global='...'
```

## Validação

- `ERROR8720_STATIC_RE=PASS`
- `runtime-log-ring-ok events=2`
- `ERROR_LOG_NEXT_TO_EXECUTABLE=PASS`
- `menu-syntax-ok`
- `INJECTION_FLOW_SIM_V12=PASS`
- `V25_X86_64_VALIDATION=PASS`

O build completo do overlay não pôde ser linkado no sandbox por ausência de OpenGL/GLX development files. Os módulos alterados e o runtime foram compilados isoladamente, e o menu passou em syntax-check usando o ImGui incluído no projeto.
