# V20 — RE do crash pós-partida `Failed to build header`

Build alvo: **Critical Ops 1.80.0.f3358 / Unity 6000.3.13f1 / x86_64**.

## Resolução por metadata + CodeGenModule

- `O5E58190F6.OCF3526ADE` — token `0x06003CD6`, RVA `0x1609924`
- `O5E58190F6.OB10983347` — token `0x06003CD9`, RVA `0x16099E3`
- `O5E58190F6.O793D3EBA1` — token `0x06003CDC`, RVA `0x1609D94`
- `OC2FE067E9.O64E2E6664.O23A8A9672` — token `0x060039AC`, RVA `0x15C9457`
- `O59C03B747.OC1E08A665.OB5AC11CBB` — token `0x0600001D`, RVA `0x1B8AB65`
- `O59C03B747.O8A58FD3A4.OC666A4BD0` — token `0x0600002E`, RVA `0x1B8B56E`

## O que o header builder faz

`OB10983347()` chama `O793D3EBA1()`. O helper lê um snapshot global vindo de `OD6237A739.dll / O760C14C0E` e retorna o campo usado como componente essencial do header. Quando esse campo é `null`, o método cai no ramo de erro em `0x1609BDA`.

No caminho normal, o método monta um array de 9 componentes, concatena os campos, converte para UTF-8 e Base64 (`System.Text.Encoding.get_UTF8`, `System.Convert.ToBase64String`). Portanto o erro não é produzido pela `libunity.so`.

## Ramo de falha

Quando `O793D3EBA1()` retorna `null`:

1. lê a string de erro-fonte global (`0x3068860.static_fields[0]`);
2. encaminha essa string ao setter central `0x16625D8`;
3. cria e levanta `Exception("Failed to build header")`.

A V19 impedia `Error 8720` de matar o processo, mas não restaurava a dependência de sessão/header. Por isso a partida passou a completar e a falha ficou visível no primeiro request pós-partida que exige o header.

## Tratamento já existente em `OB5AC11CBB`

`OB5AC11CBB()` envolve a operação em `try/catch System.Exception`:

- sucesso: preenche outputs, `Exception& = null`, retorna `true`;
- falha: captura a exceção, zera os outputs, grava `Exception&`, retorna `false`.

O state machine `O8A58FD3A4.OC666A4BD0()` chama isso em `0x1B8B891`. Quando retorna `false`, o código original entra no ramo que transforma a exceção em erro fatal/relatório de crash.

O mesmo state machine possui um caminho normal de cleanup em `0x1B8B91E`:

- estado do coroutine = `-1`;
- limpa o flag ativo em `state+0x20 + 0x40`;
- segue para `0x1B8C002`, que retorna `false` de `MoveNext`.

## Patch V20

### Patch A — herdado da V19

RVA `0x16EA5DA`, file offset `0x16E65DA`:

```asm
75 58   jne 0x16EA634
```

vira:

```asm
EB 58   jmp 0x16EA634
```

### Patch B — contenção de falha do request pós-partida

RVA `0x1B8B89E`, file offset `0x1B8789E`:

Original:

```asm
; OB5AC11CBB retornou false
mov rdi,[rsp+0x68]     ; Exception&
...
```

Patched:

```asm
jmp 0x1B8B91E         ; cleanup já existente do coroutine
```

Bytes:

```text
48 8B 7C 24 68  ->  E9 7B 00 00 00
```

O patch **não cria token, não altera o header e não converte a falha em sucesso**. Ele encerra de forma controlada a requisição que já falhou.

## Limitação esperada

Se o request pós-partida transporta estatísticas/recompensas, esse envio pode ser perdido quando o header estiver indisponível. O objetivo da V20 é impedir o crash e preservar o retorno ao lobby; não falsificar uma sessão válida.

Para corrigir a origem de forma completa ainda é necessário descobrir por que o snapshot `O760C14C0E` perde o campo usado pelo header após/ao final da partida.
