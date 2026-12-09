# Engine Patch V22 — Critical Ops 1.80.0.f3358 x86_64

V22 adiciona contenção específica dos dois `NullReferenceException` observados apenas no fim da partida:

- `OD6199F0BC.OAA6B0AB8F.O983EA8FC7 @ 0x1A462EB`
- `OD6199F0BC.OAA6B0AB8F.O8D9D24927 @ 0x1A46B15`

Também mantém os patches V19/V21 já validados.

Arquivos principais:

- `libil2cpp-v22-fixed.so`
- `libunity-v22-verified.so` (byte-idêntica ao original)
- `tools/patch_engine_v22.py`
- `tools/verify_engine_patch_v22.py`
- `tools/install_engine_patch_v22.sh`
- `tools/restore_engine_patch_v22.sh`
- `docs/POSTMATCH_NULLREF_RE_V22.md`

Use somente na build cujo `libil2cpp.so` original tem SHA256:

`f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30`
