# ESP/Hitbox x86_64 — correção de injeção e ImGui (runtime v6)

## Sintomas reproduzidos

No overlay, Dear ImGui reportava `Calling PopStyleColor() too many times!`. Ao mesmo tempo ESP e hitbox permaneciam inativos.

## Causa 1 — stack de estilo ImGui

Em `v25_port/menu.cpp`, `resource_tabs()` testava `g_resource_section == i` antes do `PushStyleColor`, executava o botão e testava **novamente** a variável para decidir o `PopStyleColor`. O clique alterava `g_resource_section` no meio do par Push/Pop. Ao selecionar uma aba que antes não estava ativa, ocorria `PopStyleColor()` sem `PushStyleColor()` correspondente.

A v6 captura `selected` antes do botão, faz Push/Pop usando esse mesmo valor e só aplica o novo índice depois do Pop.

## Causa 2 — contrato incorreto do AndKittyInjector

A v5 chamava o injector pinado usando `--pid`. A implementação pinada no projeto declara `--package` e `--libs`; portanto a chamada v5 podia terminar antes de carregar `libwaydroid_v25_runtime.so`. Como ESP e hitbox vivem no mesmo payload, a mesma falha derrubava os dois recursos.

A v6 chama:

```text
AndKittyInjector --package <package> --libs <libwaydroid_v25_runtime.so> ...
```

O PID continua sendo obtido por `pidof`, mas somente para validar o mapping e correlacionar os logs da injeção certa.

## Handshake estrito

`tools/inject_v25_runtime.sh` não aceita mais apenas o exit code do injector como prova de sucesso. Para retornar OK, ele exige simultaneamente:

1. `libwaydroid_v25_runtime.so` em `/proc/<pid>/maps`;
2. log `JNI_OnLoad pid=<pid>`;
3. log `installed pid=<pid> ... hooks=0x7F`.

Ausência de mapping retorna 31; ausência de `JNI_OnLoad`, 32; runtime iniciado sem todos os sete hooks, 33.

O resultado também é espelhado para o terminal pelo overlay com prefixo `[V25-INJECT]`.

## Engenharia reversa revalidada

A v6 não substitui RVAs x86_64 por valores ARM64 do V25. O validador confronta a `libil2cpp.so` enviada e mantém os fingerprints para:

- `GetActorValues` e campo do roster `RuntimeActorManager+0x78`;
- `RuntimeActor` PlayerId `+0xD0`;
- estado de apresentação `+0x108` e health wire `+0x110`;
- `PlayerData+0xD0 -> state+0xC8` para team;
- entrada de hitbox BodyPart `+0x20`, Geometry `+0x28` e Transform da Geometry `+0x38`;
- centro da Geometry `+0x20`;
- ABI SysV x86_64 do `Ray` de 24 bytes por valor/stack nos dois métodos de hitbox;
- `Camera.WorldToScreen` e `LateUpdate` usados pelo snapshot do ESP.

O `ReadOnlySpan` foi ajustado para o layout x86_64 de 16 bytes `pointer + uintptr_t length`, preservando o ABI do retorno.

## Validação controlada

`tools/run_v25_x86_validation.sh` executa dez grupos: fingerprints estáticos, compilação host-sim do payload, matemática da hitbox, policy/fallback do ESP, bridge nomeada e `.bss` anônima, ABI SysV, guards de regressão, compilação sintática do menu e uma simulação do CLI do injector.

A simulação usa PID 4242 e só passa se o comando remoto contém `--package`, não contém `--pid`, a `.so` aparece no mapping, `JNI_OnLoad` executa e `hooks=0x7F` fecha.

Isso confirma o fluxo de software no ambiente de teste; o funcionamento dentro de uma partida real ainda depende do processo Waydroid e deve ser confirmado pelos mesmos logs/contadores em runtime.

## Uso

```bash
./tools/run_v25_x86_validation.sh
./tools/build_android_payloads.sh
sudo ./waydroid_overlay
```

Com o jogo aberto, clique em `Modding -> Injetar ESP/Hitbox x86_64`. O sucesso esperado no terminal é:

```text
OK: runtime v6 ativo, JNI_OnLoad executado e hooks=0x7F.
```

Se o script retornar 31/32/33, o ESP não deve ser diagnosticado pela parte de desenho ainda: primeiro deve-se resolver respectivamente mapping, entrypoint ou instalação dos hooks.
