> **OBSOLETO:** esta revisão continha uma regressão no CLI do injector (`--pid`). Use a revisão v6 e `docs/ESP_HITBOX_INJECTION_IMGUI_FIX_V6.md`.

# Correção ESP não injetada + janela ajustável — runtime v5

## Falha identificada na injeção

O runtime anterior executava `pthread_create()` a partir de uma função marcada com `__attribute__((constructor))`. Para o fluxo usado pelo AndKittyInjector isso é uma inicialização frágil: o injector possui um caminho próprio de entrada JNI e recomenda que inicialização assíncrona seja disparada por `JNI_OnLoad`.

A revisão v5 remove o construtor Android e exporta:

```cpp
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* key)
```

`JNI_OnLoad` inicia uma única thread de instalação, protegida por `std::atomic<bool>`. Falha de `pthread_create` passa a aparecer em `RuntimeStatus::last_error`.

## Injector

`tools/inject_v25_runtime.sh` agora resolve o PID Android e chama o AndKittyInjector com `--pid`, evitando uma segunda resolução do package dentro do injector. Depois da chamada:

1. verifica `/proc/<pid>/maps` por `libwaydroid_v25_runtime.so`;
2. mostra os últimos logs da tag `V25_X86_RUNTIME`;
3. espera o log `installed base=... hooks=0x...`;
4. retorna erro explícito se o injector reportar sucesso mas a biblioteca não estiver mapeada.

O overlay ganhou um botão dedicado **Injetar ESP/Hitbox x86_64** em `Modding`. Os botões antigos foram renomeados para **Injetar Dumper ...**, porque eles não carregam o runtime do ESP.

## Payload antigo

A revisão anterior podia reutilizar `/home/gullin/cops/payloads/x86_64/libwaydroid_v25_runtime.so` mesmo após o código-fonte ter sido alterado. Agora `build_android_payloads.sh` grava `v25_runtime_source_sha256` no manifesto e o injector compara esse hash com o código atual. Divergência força rebuild.

O protocolo compartilhado foi incrementado de **v4 para v5** para rejeitar payload antigo residente.

## Janela / cursor

Antes, a janela GLFW tinha o tamanho da tela inteira, não tinha decoração e, com o menu aberto, o mouse passthrough ficava desativado. Na prática uma janela transparente fullscreen recebia todos os cliques do desktop.

O comportamento novo possui dois modos:

### Menu visível

- `GLFW_DECORATED = TRUE`
- `GLFW_RESIZABLE = TRUE`
- janela inicial aproximadamente `980x800`
- tamanho mínimo `760x560`
- posição e tamanho são preservados ao ocultar o menu
- não fica obrigatoriamente floating/always-on-top

A janela pode ser movida pela barra nativa e redimensionada pelas bordas.

### Menu oculto

- restaura janela borderless no tamanho da tela
- ativa `GLFW_MOUSE_PASSTHROUGH`
- ativa modo floating quando disponível
- desenha apenas o overlay ESP
- F10 ou Insert restaura o menu e o tamanho/posição anterior

## Validação

Executado:

```text
V25_X86_64_VALIDATION=PASS
PASS menu_native_window
PASS overlay_clickthrough
PASS menu_restores_input
PASS esp_inject_button
PASS jni_onload_entry
PASS inject_by_pid
PASS inject_map_verify
PASS stale_payload_guard
```

Também foi executada uma simulação do fluxo de `inject_v25_runtime.sh` com um backend Waydroid falso, reproduzindo ABI x86_64, PID, retorno do injector, `/proc/<pid>/maps` e log JNI/hook:

```text
I/V25_X86_RUNTIME: JNI_OnLoad pid=4242 key=0x539; starting installer
I/V25_X86_RUNTIME: installed base=0x100000 hooks=0x7f
OK: runtime mapeado.
INJECTION_FLOW_SIM=PASS
```

A suíte de RE estática da build x86_64 continuou validando os fingerprints de `GetActorValues`, `GetCurrentActor`, player/team/health, hitbox Ray/Threshold, Camera W2S e LateUpdate sem alteração de RVAs nesta revisão.

## Teste no Waydroid

Depois de compilar o overlay:

1. abra o jogo;
2. abra `Modding`;
3. clique **Injetar ESP/Hitbox x86_64**;
4. o projeto atualiza o PID host após a injeção;
5. em `V25 Features -> Status`, confirme runtime conectado e hooks;
6. use F10/Insert ou **Ocultar** para entrar no modo overlay click-through.
