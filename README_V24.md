# Critical Ops 1.80.0.f3358 — Engine Patch V24

V24 corrige a regressão observada na V23 em que o retorno pós-partida terminava em tela preta sem crash.

## Mudança principal

A V23 alterava globalmente `System.Number.NumberToString` para converter format specifier inválido em `G`. O crash desaparecia, mas o state machine continuava usando dados incompletos e podia finalizar o loading em tela preta.

A V24 remove completamente esse fallback global e atua no coroutine específico do retorno ao lobby:

- `O2E0509941+O945EA4042.OC666A4BD0 @ 0x16EB0DA`
- exceções gerenciadas capturadas por esse coroutine são encaminhadas ao **caminho de failure/cleanup que já existe no próprio método** em `0x16EB836`;
- o cleanup limpa `parent+0x20`, chama `0x16E8A87(parent, 4, 0)` e encerra `MoveNext()` com `false`.

Assim uma falha de formatação/sessão não é transformada em dados artificiais e também não precisa deixar a transição parcialmente inicializada.

## Patches preservados

- V19: tratamento não-fatal do branch conhecido `Error 8720`.
- V21: guarda `Failed to build header` preservada.
- V22: dois fallbacks de teardown preservados.
- target de renderização da runtime: `Application.targetFrameRate=90`, `QualitySettings.vSyncCount=0`.

`libunity.so` não foi modificada; ela continua byte-idêntica ao baseline Unity `6000.3.13f1`.

## Arquivos principais

- `libil2cpp-v24-fixed.so`
- `libunity-v24-verified.so`
- `tools/patch_engine_v24.py`
- `tools/verify_engine_patch_v24.py`
- `tools/install_engine_patch_v24.sh`
- `tools/restore_engine_patch_v24.sh`
- `docs/POSTMATCH_BLACKSCREEN_RE_V24.md`
- `docs/VALIDATION_V24_FULL.log`
