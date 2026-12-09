# ESP/Hitbox x86_64 — manager lifecycle + telemetria (runtime v7)

## Sintoma observado

A v6 conseguia provar a injeção (`JNI_OnLoad` + `hooks=0x7F`), mas isso não provava que o overlay estava escrevendo o bloco compartilhado do mesmo processo nem que o `RuntimeActorManager` tinha sido capturado após uma injeção no meio da partida. Como ESP e policy de hitbox dependiam de `g_manager`, ambos podiam permanecer inativos ao mesmo tempo.

## RE revalidada nesta revisão

A `libil2cpp.so` x86_64 fornecida foi usada diretamente. Nenhum RVA ARM64 do V25 foi transplantado.

### Lifecycle do RuntimeActorManager

O equivalente funcional do `RegisterActor` usado pelo V25 foi confirmado em `0x1A5201A`:

- `RDI = RuntimeActorManager*`
- `RSI = RuntimeActor*`
- `EDX = bool`
- toca a coleção em `manager+0x78`
- usa `actor+0x158` (`PlayerData`)
- é chamado pelo caminho de reconstrução/admissão do roster.

A v7 adiciona esse hook como `HB_REGISTER`, elevando a máscara esperada de `0x7F` para `0xFF`.

### Resolução direta do manager

Um call-site real em `0x1601A46` materializa o slot `0x306B928` e segue:

`slot -> Il2CppClass* -> +0xB8 static_fields -> [0] provider -> +0x30 RuntimeActorManager*`

A v7 reproduz essa cadeia na main thread quando `g_manager` ainda está nulo. Isso permite injetar com a partida já carregada sem depender de uma futura chamada a `GetActorValues` ou `GetCurrentActor`.

### PlayerData local / team

`RuntimeActorManager::GetCurrentPlayerData` foi confirmado em `0x1A4EAE9`, usando `manager+0xF0` e o player id corrente. O time continua usando o caminho que um call-site real usa para comparar local/remoto:

- `PlayerData::O05A349BBE @ 0x1B723FC`
- MethodInfo slot `0x3096540`
- helper `0x1DCB02F`.

Uma especialização alternativa (`0x3096550 + 0x1DCB24B`) também existe na build, mas não substitui o caminho acima para o filtro de team do ESP.

## Correções de integração overlay/runtime

A v6 selecionava o primeiro PID host cujo cmdline continha o package. Em Waydroid podem existir múltiplos candidatos. A v7 prefere o PID cujo `/proc/<pid>/maps` contém `libwaydroid_v25_runtime.so` e mostra essa confirmação no log.

Além disso, se ESP/Hitbox estavam habilitados antes da injeção, o sync inicial podia falhar e nunca ser reenviado enquanto o menu permanecia aberto. A v7:

- sincroniza imediatamente ao alterar uma opção;
- reenviará o controle a cada ~500 ms enquanto alguma função runtime estiver ativa;
- mantém o sync normal do overlay quando o menu está oculto.

## Hitbox

Checkbox de expansão em escala efetiva `1.0x` não produz expansão. Na v7, habilitar Head/Chest/Legs enquanto a escala ainda é `<=1.0x` ajusta o multiplier para `3.0x`. Há também o botão `Preset hitbox 3x / diagnostico`.

A telemetria expõe:

- `hitbox_entries_seen`
- `geometry_entries_seen`
- `bodypart_mask`
- `policy_entries`
- chamadas aos dois raycasts
- `policy_misses`
- `expanded_hits`.

Isso separa quatro falhas possíveis: array de hitboxes incorreto, enum BodyPart diferente, policy vazia, ou raycasts hookados que não pertencem ao fluxo efetivo de tiro.

## Telemetria runtime

O `RuntimeStatus` v7 expõe:

- `control_flags` / `control_revision_seen`
- fonte do manager (`1=GetActorValues`, `2=GetCurrentActor`, `3=RegisterActor`, `4=singleton`)
- calls de roster/current/register/LateUpdate/raycast/threshold
- contadores de roster/actors/projected
- contadores da policy de hitbox.

O payload também registra uma linha `telemetry ...` aproximadamente a cada 2 segundos. Use:

```bash
sudo ./tools/v25_runtime_diag.sh
```

O script mostra mapping, `JNI_OnLoad`, hooks e a última telemetria, e classifica automaticamente o próximo ponto de falha.

## Validação

`./tools/run_v25_x86_validation.sh` passou com:

- hashes das três imagens de RE;
- fingerprints x86_64 de lifecycle/singleton/team/hitbox/W2S;
- compilação host-sim do payload;
- simulação da cadeia singleton `+0xB8 -> +0x30`;
- matemática de hitbox;
- policy de ESP tolerante;
- bridge em mapping ELF e `.bss` anônima;
- ABI SysV do Ray de 24 bytes;
- sintaxe do menu;
- simulação `AndKittyInjector --package -> JNI_OnLoad -> hooks=0xFF`.

O CMake completo não pôde ser linkado neste sandbox porque os pacotes de desenvolvimento OpenGL/GLX do host não estão instalados. O `main.cpp` modificado foi validado separadamente em `-fsyntax-only` com stubs apenas para os headers gráficos ausentes; o payload e os módulos independentes foram compilados normalmente na suíte.
