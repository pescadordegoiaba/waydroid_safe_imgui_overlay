# Critical Ops 1.80.0.f3358 x86_64 — Post-match NullReference RE / V22

## Stack observado

```
NullReferenceException: Object reference not set to an instance of an object.
OD6199F0BC.OAA6B0AB8F.O983EA8FC7 ()
OD6199F0BC.OAA6B0AB8F.O8D9D24927 ()
```

O crash ocorre no teardown/fim de partida, imediatamente antes do retorno ao lobby.

## Resolução por global-metadata.dat + CodeGenModule

Image: `OD6199F0BC.dll`
Type: `OD6199F0BC.OAA6B0AB8F`

| Método | Token | RVA x86_64 |
|---|---:|---:|
| `O983EA8FC7` | `0x06001648` | `0x1A462EB` |
| `O8D9D24927` | `0x06001663` | `0x1A46B15` |

## Fluxo real de O983EA8FC7

Trecho relevante:

```asm
1A4630B  mov rbx,[rbx+0x70]
1A4630F  test rbx,rbx
1A46312  je  1A4637B
...
1A46378  pop rbx
1A46379  jmp rcx             ; virtual call / scalar result

1A4637B  call 0x1372A5F      ; NullReference helper
```

`this+0x70` é, portanto, uma dependência obrigatória no código original. O retorno é consumido por callers em `EAX`; no caller `O8D9D24927`, ele é movido para `ESI` e usado como chave de lookup, comprovando retorno escalar de 32 bits.

### Patch V22

```asm
1A4637B  xor eax,eax
1A4637D  pop rbx
1A4637E  ret
1A4637F  nop
```

Quando a dependência `+0x70` já foi destruída durante o teardown, o método retorna o valor padrão `0` em vez de levantar `NullReferenceException`.

## Fluxo real de O8D9D24927

```asm
1A46B40  mov r14,[rbx+0x78]
1A46B44  mov rdi,rbx
1A46B47  call 1A462EB        ; O983EA8FC7 -> key em EAX
1A46B4C  test r14,r14
1A46B4F  je   1A46BAE

1A46B56  mov rdi,r14
1A46B59  mov esi,eax         ; key escalar
1A46B5D  call 1916A86       ; lookup/TryGetValue-like
...
1A46BA1  xor ebx,ebx
1A46BA3  mov rax,rbx
1A46BA6  add rsp,8
1A46BAA  pop rbx
1A46BAB  pop r14
1A46BAD  ret

1A46BAE  call 1372A5F       ; NullReference helper se +0x78 == NULL
```

O próprio método já possui um epílogo que retorna `NULL` (`1A46BA1`).

### Patch V22

```asm
1A46BAE  jmp 1A46BA1
1A46BB0  nop
1A46BB1  nop
1A46BB2  nop
```

Assim, `this+0x78 == NULL` durante teardown passa a ser tratado da mesma forma que lookup sem resultado: retorna `NULL` normalmente.

## Patches anteriores mantidos

V22 também preserva:

1. V19 — `Error 8720` deixa de ser fatal em `O2E0509941.Update`.
2. V21 — `Failed to build header` não entra no bloco de exceção quando o componente do header é `NULL`.

A alteração ampla do coroutine da V20 continua removida.

## libunity.so

Nenhum endereço da `libunity.so` aparece como origem dessas exceções. A `libunity.so` V22 é byte-idêntica à original:

`54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d`

## Resultado esperado

Casos de teardown:

- `this+0x70 == NULL` -> `O983EA8FC7()` retorna `0`.
- `this+0x78 == NULL` -> `O8D9D24927()` retorna `NULL`.
- ambos válidos -> fluxo original de resolução/lookup permanece intacto.

Isso suprime especificamente o stack observado sem desativar todos os `NullReferenceException` do IL2CPP.
