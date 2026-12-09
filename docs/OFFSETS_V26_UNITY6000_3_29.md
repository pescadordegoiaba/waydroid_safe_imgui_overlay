# Offsets e RVAs — Critical Ops x86_64 / Unity 6000.3.29f1

Build instalada no Waydroid:
- `libil2cpp.so` SHA256 `ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab`
- `libunity.so` `6000.3.29f1 (96d2fe17529c)`
- metadata protegido versao `-40` (layout novo: strings tabela 2, imagens 14, campos 28, metodos 29, tipos 27)

## Roster e ator

| Contrato | RVA / offset | Evidencia |
|---|---|---|
| `manager.get_actors` (roster) | `0x1B44E30` | thunk `mov rdi,[rdi+0x70]`, retorna Span em RAX/RDX |
| roster no manager | `+0x70` | mesmo thunk; array em `+0x20`, len em `+0x18` |
| `manager.get_current_actor` | `0x1B56016` | valida TypeInfo `0x31A29F0` e faz lookup do id |
| `manager.get_current_player_data` | `0x1B5313E` | mapa em `manager+0x58` |
| `manager.get_current_player_id` | `0x1B506E5` | estado em `manager+0x88`, retorna int |
| PlayerData no ator | `+0x138` | getter/is-local `0x1B77C21` |
| player id no PlayerData | `+0x30` | `0x1B77C21` compara `[pd+0x30]` com o id corrente |
| posicao do ator | `0x1B80044` | `movsd xmm0,[rdi+0x2B8]` + `movss xmm1,[rdi+0x2C0]` |
| posicao no ator | `+0x2B8` (x,y) / `+0x2C0` (z) | mesma funcao |
| team | `0x1B870A7` | `[pd+0xA8]` depois `[state+0xC8]` |
| PlayerData state | `+0xA8` | mesmo getter (mudou de +0xD0) |
| team reactive | `+0xC8` | mesmo getter |
| `reactive.get_value` | `0x1ECDE25` | `self,out,MethodInfo` em RDI/RSI/RDX |
| MethodInfo do team | `0x31CB830` | call site `0x152244B` |
| provider do manager | slot `0x319F888` | `static_fields+0xB8 -> +0x8 -> +0x30` |
| `metadata.initialize` | `0x13F3983` | lazy init chamado por `Camera.main` |
| `LateUpdate` | `0x1AB06AC` | hook de frame; `this+0x40` |

## Hitbox

| Contrato | RVA / offset | Evidencia |
|---|---|---|
| raycast | `0x1A5D102` | `Ray` na pilha em `+0x100` (r13) |
| threshold raycast | `0x1A5CDC3` | `Ray` na pilha em `+0x100` (r12) |
| owners de hitbox | `manager+0x48` | iterador `0x1B4E4CB` |
| array de hitboxes | `owner+0x110` | `mov r15,[rdx+0x110]` |
| BodyPart | entry `+0x20` | `mov ebp,[r12+0x20]` |
| Geometry | entry `+0x28` | `mov rdi,[r12+0x28]` |
| definition | entry `+0x30` | `mov r13d,[rax+0xB8]` com `rax=[r12+0x30]` |
| Geometry center | `+0x20` | `movss xmm2,[r15+0x20]` |
| Geometry Transform | `+0x38` | `mov rsi,[rdi+0x38]` |

Observacao de arquitetura: nesta build o ator do roster **nao** carrega o array de
hitboxes. O jogo percorre `manager+0x48`; cada elemento tem o array em `+0x110`.
O runtime foi ajustado para construir a policy por esse caminho e usar o roster
apenas para ESP (posicao/time/id).

## Camera / transform / runtime

| Contrato | RVA |
|---|---|
| `Camera.main` | `0x2B822F1` |
| `Camera.WorldToScreenPoint(Vector3)` | `0x2B81880` (wrapper `mov esi,2; jmp`) |
| `Camera.pixelWidth` / `pixelHeight` | `0x2B80250` / `0x2B802E4` |
| `Transform.position` | `0x2BD059A` |
| `Transform.worldToLocalMatrix` | `0x2BD102F` |
| `Transform.TransformPoint` | `0x2BD1B67` |
| `GameObject.transform` | `0x2BC30E8` |
| `Application.set_targetFrameRate` | `0x2B7A2DB` |
| `QualitySettings.set_vSyncCount` | `0x2B92E53` |
| audio event | `0x1721FBB` (chama `GameObject.transform`) |

## Ainda sem confirmacao (ficam 0)

- `runtime_actor.is_dead`
- barra de health (campo/decoder atual)
- nickname `Reactive<string>` (slot do MethodInfo)
- `register_actor`
- `bomb_update`
- Match Hub

## Teste

```bash
python3 tools/verify_offsets_6000_3_29.py
```

Resultado atual: `OFFSETS_6000_3_29=PASS` (fingerprints de bytes, CodeGenModule e
chamadas cruzadas contra a lib instalada).