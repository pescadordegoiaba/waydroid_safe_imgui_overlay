# V21 — supressão pré-throw de `Failed to build header`

Build alvo: `Critical Ops 1.80.0.f3358`, x86_64, Unity `6000.3.13f1`.

## Evidência do crash

A pilha reportada termina em:

- `O5E58190F6.OB10983347()` — RVA `0x16099E3`
- `O5E58190F6.OCF3526ADE(...)` — RVA `0x1609924`
- `O59C03B747.OC1E08A665.OB5AC11CBB(...)` — RVA `0x1B8AB65`
- coroutine `O8A58FD3A4.OC666A4BD0()` — RVA `0x1B8B56E`

O V20 redirecionava a falha **depois** de `OB5AC11CBB()` retornar. O novo crash demonstrou que isso é tarde: `OB10983347()` já criou e levantou `Exception("Failed to build header")` antes desse cleanup.

## RE do ponto de origem

Em `OB10983347 @ 0x16099E3`:

```asm
1609A22  call 0x1609D94       ; obtém componente/snapshot necessário ao header
1609A27  mov  rbx,rax
1609A2A  test rax,rax
1609A2D  je   0x1609BDA       ; caminho fatal original
```

O bloco `0x1609BDA`:

1. atualiza o erro central via `0x16625D8`;
2. aloca `System.Exception`;
3. usa a literal `Failed to build header`;
4. chama o raise gerenciado.

No caminho normal, `RBX` é armazenado como um dos 9 elementos do array de strings do header e o método continua por concatenação/UTF-8/Base64.

## Patch V21

A condição fatal é removida **antes da criação da exceção**:

Original:

```asm
1609A2D  0F 84 A7 01 00 00   je 0x1609BDA
```

V21:

```asm
1609A2D  66 0F 1F 44 00 00   nop
```

Se `0x1609D94` retornar `NULL`, `RBX` permanece `NULL` e o método prossegue pelo mesmo construtor de header usado no sucesso. O componente ausente fica como elemento nulo da coleção de strings em vez de acionar o bloco fatal.

Isso é mais específico do que o V20: não altera o state machine inteiro e não suprime exceções não relacionadas à construção desse header.

## Patch 8720 mantido

Também permanece o patch V19:

```asm
16EA5DA  75 58 -> EB 58
```

que torna `Error 8720` não fatal naquele ramo específico.

## Patch V20 removido

O desvio de `0x1B8B89E -> 0x1B8B91E` **não é mantido** na V21. A função volta aos bytes originais nesse local. Motivo: era um tratamento amplo pós-exceção e não impediu a tela de crash observada.

## Unity

`libunity.so` continua byte-idêntica ao baseline. Não foi encontrado nenhum frame da Unity que origine a exceção; `UnityEngine.SetupCoroutine.InvokeMoveNext` apenas executa o coroutine que recebe a exceção já criada pela lógica IL2CPP do jogo.

## Limitação

A V21 impede o crash específico de `Failed to build header`. Ela não garante que um servidor aceite um header com um componente ausente. Se a requisição for rejeitada, o comportamento esperado é erro/retry/retorno controlado, não criação local da exceção fatal nesse ponto.

## Metadata cross-check

No metadata da build:

- `OB10983347`: `returnType = 37263`
- `O793D3EBA1`: `returnType = 37263`

Isso reforça que o helper fornece o mesmo tipo consumido pelo builder e que o `NULL` observado é um valor ausente desse componente, não uma estrutura de tipo incompatível.

## Simulação controlada

`tests/header_prethrow_sim_v21.py` modela apenas a decisão lógica:

- fluxo antigo + componente `NULL` -> `Failed to build header`;
- V21 + componente `NULL` -> segue concatenação com componente vazio;
- componente válido -> V21 produz o mesmo resultado do fluxo normal modelado.

Resultado: `HEADER_PRETHROW_SIM_V21=PASS`.
