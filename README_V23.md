# Engine Patch V24 — Critical Ops 1.80.0.f3358 x86_64

V24 corrige o novo crash de retorno ao lobby cuja origem é:

`System.FormatException: Format specifier was invalid` → `System.Number.FormatUInt32` → cadeia `O760C14C0E...` → `O2E0509941.Update`.

A correção redireciona **somente o sink de format specifier inválido** de `System.Number.NumberToString @ 0x209273D` para o formatter nativo General/`G` em `0x20928FB`, evitando criar `FormatException`.

Também adiciona no runtime:

- `Application.targetFrameRate = 90`
- `QualitySettings.vSyncCount = 0`
- reaplicação em UnityMain após LateUpdate a cada 1 s.

Mantidos:

- V19: contenção do `Error 8720` fatal.
- V21: contenção pré-throw de `Failed to build header`.
- V22: fallbacks de teardown dos dois `NullReferenceException` observados no pós-partida.

Arquivos principais:

- `libil2cpp-v24-fixed.so`
- `libunity-v24-verified.so` — byte-idêntica ao baseline
- `tools/patch_engine_v24.py`
- `tools/verify_engine_patch_v24.py`
- `tools/install_engine_patch_v24.sh`
- `tools/restore_engine_patch_v24.sh`
- `docs/FORMAT_EXCEPTION_RE_V24.md`
- `docs/FPS90_V24.md`

Aplique somente se a `libil2cpp.so` original for:

`f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30`
