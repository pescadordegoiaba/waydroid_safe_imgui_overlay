# V25 -> Waydroid x86_64 — relatório de engenharia reversa

Data: 2026-08-16

## Build alvo

Esta revisão **não reutiliza RVAs ARM64 do v25**. O v25 foi usado somente para recuperar os contratos semânticos (roster, ator, equipe, hitbox, ESP e eventos) e os equivalentes foram rederivados na build x86_64 enviada.

| Artefato | Identidade confirmada |
|---|---|
| `libunity.so` | ELF64 x86-64, Unity `6000.3.13f1 (8c4f11e4fb20)`, SHA-256 `54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d` |
| `libil2cpp.so` | ELF64 x86-64, SHA-256 `f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30` |
| `global-metadata.dat` | magic `0xFAB11BAF`, marcador protegido `-30`, SHA-256 `213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d` |

## Fluxo do ESP confirmado

O snapshot é produzido dentro do processo Android no `LateUpdate`, mantendo chamadas IL2CPP/Unity na main thread. O overlay Linux lê somente um bloco POD publicado pelo payload.

| Contrato | x86_64 atual | Evidência principal |
|---|---:|---|
| `RuntimeActorManager.GetActorValues` | `0x1A4739B` | `manager+0x78`; helper retorna `ReadOnlySpan` em `RAX/EDX` |
| `RuntimeActorManager.GetCurrentActor` | `0x1A46B15` | usa `manager+0x78` e ID corrente |
| current player ID | `0x1A462EB` | estado do manager em `+0x70` |
| `RuntimeActor` position | `0x19EE25B` | presentation state `actor+0x108` |
| `RuntimeActor.IsDead` | `0x19F9A9F` | health wire em `actor+0x110`, codec `0x1DBBC9D` |
| player ID | `0x19F8D4D` | `actor+0xD0` |
| PlayerData | field `+0x158` | confirmado no fluxo de identidade/time |
| team property | `0x1B723FC` | `PlayerData+0xD0 -> state+0xC8` |
| Reactive value | `0x1DCB02F` | ABI `self, out, MethodInfo` |
| Camera.main | `0x2A679B4` | Unity wrapper atual |
| Camera W2S | `0x2A66F43` | wrapper define eye `2` e salta para `0x2A66B83` |
| pixel width/height | `0x2A65913` / `0x2A659A7` | Unity Camera |
| frame callback | `0x1A0BFC3` | hook main-thread |
| gameplay audio | `0x1664A4B` | `GameObject` em `RDX`, chama `get_transform` |
| bomb update | `0x1B1AD28` | mesmo contrato `BombUpdate` de 64 bytes do v25 |

O roster interno também foi confirmado por disassembly: coleção `+0x10` = managed array, `+0x30` = count, array `+0x18` = length e `+0x20` = dados.

## Fluxo de hitbox confirmado

O equivalente atual de `OD6199F0BC.OE122E3286::O1EC2431ED` possui dois overloads relevantes:

- raycast: `0x1A285DB`
- threshold raycast: `0x1A289C0`

Estruturas atuais:

- `RuntimeActor.hitboxes = +0x130`
- entrada: `BodyPart +0x20`, `Geometry +0x28`, owner `+0x30`
- Geometry: center local `+0x20`, definition/config `+0x30`, Transform cacheado `+0x38`
- BodyParts usados pelo contrato v25: pernas `0,1,2,3`, chest `5`, head `10`

### ABI SysV x86_64

`Ray` possui 24 bytes, portanto é classe MEMORY no SysV x86_64 e é passado **por valor na pilha**. O disassembly do alvo confirma:

- raycast: `self=RDI`, `hitPoint=RSI`, `hitDistance=RDX`, `MethodInfo=RCX`, Ray na pilha;
- threshold: `self=RDI`, `closest=RSI`, `unitRadius=EDX`, `MethodInfo=RCX`, Ray na pilha.

O teste `tests/x86_sysv_hitbox_abi.cpp` reproduz esse layout com o compilador C++17 do host.

### Política portada do v25

- preserva o hit nativo;
- em miss nativo, testa esfera ampliada no espaço local da Geometry;
- usa `Transform.worldToLocalMatrix` (`0x2AB5FAA`) e `Transform.TransformPoint` (`0x2AB6BD0`);
- valida `Geometry+0x38` contra o Transform publicado para evitar pointer reuse/stale policy;
- escala efetiva = `clamp(base * multiplier, 1, 19)`;
- head/chest/legs possuem controles separados;
- double-buffer de policy com lookup O(1);
- rebuild imediato ao mudar configuração e refresh periódico de 1 Hz; o ESP não precisa reconstruir a policy a cada frame.

## Funções ESP implementadas nesta revisão

`ESP V2` agora tem backend para:

- Box
- Line
- Name
- Health
- Team/ID
- Ignore team
- filtro Todos/Inimigos/Aliados
- equipe desconhecida configurável
- Distance + limite
- C4 plantada
- jogador portando C4
- Sound pulse
- viewport automático ou calibração manual para janela Waydroid

## Arquivos principais

- `android_runtime/v25_runtime.cpp`: runtime x86_64 in-process.
- `v25_port/runtime_protocol.hpp`: protocolo POD overlay/runtime.
- `v25_port/runtime_bridge.*`: ponte `/proc/<pid>/mem`.
- `v25_port/hitbox_math.hpp`: matemática controlada da esfera ampliada.
- `profiles/criticalops-x86_64-unity6000.3.13f1.ini`: 32 bindings confirmados.
- `tools/re_x86_il2cpp.py`: parser metadata/codegen usado na RE.
- `tools/verify_x86_64_profile.py`: fingerprints estáticos da build.
- `tools/run_v25_x86_validation.sh`: suíte de validação reproduzível.
- `tools/inject_v25_runtime.sh`: injeção do runtime no Waydroid.
