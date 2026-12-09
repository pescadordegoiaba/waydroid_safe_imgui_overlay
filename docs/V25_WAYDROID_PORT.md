# V25 -> Waydroid: estado atual x86_64

A etapa inicial sem offsets foi concluída e substituída por um perfil específico da build x86_64 enviada em 2026-08-16.

## Estado

- Organização do V25 preservada em `Modding -> V25 Features`.
- Nenhum RVA ARM64 foi reutilizado.
- 32 bindings de ESP/hitbox/Unity foram rederivados por metadata + CodeGenModule + disassembly.
- ESP V2 e Hitbox Head/Chest/Legs possuem runtime x86_64 implementado.
- Recursos de mira, armas, movimento, skin e IL2CPP Fix continuam explicitamente `pending` e não recebem offsets inventados.

Veja:

- `docs/V25_X86_64_RE_REPORT.md`
- `docs/VALIDATION_X86_64_ESP_HITBOX.md`
- `profiles/criticalops-x86_64-unity6000.3.13f1.ini`
