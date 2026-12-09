# V24 — RE da tela preta após retorno da partida

Target: Critical Ops `1.80.0.f3358`, Unity `6000.3.13f1`, x86_64.

## Sintoma observado na V23

A V23 eliminou o `System.FormatException` em `System.Number.NumberToString` redirecionando o caminho de formato inválido para o formatter `G`. O jogo deixou de mostrar a tela de crash, mas após concluir o loading de retorno da partida o conteúdo ficou preto.

Isso é evidência de que o formatter inválido era **um sinal de transição/sessão inconsistente**. Converter a exceção em uma string válida permitiu que o state machine continuasse com dados incompletos, em vez de encerrar a operação.

## Coroutine real do retorno ao lobby

O stack anterior identifica:

`O2E0509941+O945EA4042.OC666A4BD0()`

RVA confirmado no binário: `0x16EB0DA`.

Dentro desse coroutine, a cadeia `O760C14C0E...O6B04CFE39()` é chamada em `0x16EB4EA` (`call 0x18AE99D`). Esse é o mesmo fluxo que apareceu na `FormatException` real.

O método já possui um caminho nativo de falha em `0x16EB836`:

```asm
16EB836  mov byte ptr [rbx+0x20],0
16EB83A  xor r14d,r14d
16EB83D  mov rdi,rbx
16EB840  mov esi,4
16EB845  xor edx,edx
16EB847  call 0x16E8A87
16EB84C  mov eax,r14d
```

Ou seja: limpa o estado busy, chama o handler de falha do próprio objeto com código `4` e termina `MoveNext()` retornando `false`.

## Catch gerado pelo IL2CPP

A região de exception handling do mesmo coroutine começa em `0x16EB95E`. Após `__cxa_begin_catch`/`__cxa_end_catch`, o original continua propagando/tratando a exceção pelo caminho fatal.

V24 substitui apenas o trecho após `__cxa_end_catch`:

```asm
16EB97B  mov rax,[rsp]       ; coroutine self
16EB97F  mov rbx,[rax+0x20]  ; parent O2E0509941
16EB983  jmp 0x16EB836       ; failure cleanup já existente
```

Assim, a exceção continua sendo gerada normalmente pelo código original, mas **o coroutine de pós-partida converte a falha em seu próprio caminho de cleanup**, em vez de deixar o estado parcial seguir ou subir para a tela de crash.

## Remoção da alteração perigosa da V23

O patch global em `System.Number.NumberToString @ 0x2092CA7` foi removido completamente. Os bytes voltaram ao baseline original:

`48 8D 3D 9A 89 FD 00`

Logo a V24 não modifica mais o comportamento global de formatação do .NET/IL2CPP.

## Patches preservados

- V19: branch fatal conhecido do `Error 8720` continua não-fatal.
- V21: guarda de `Failed to build header` permanece como na V23.
- V22: dois fallbacks de teardown permanecem como na V23.
- FPS90 da runtime permanece: `Application.targetFrameRate=90`, `QualitySettings.vSyncCount=0`.

A `libunity.so` permanece byte-idêntica ao baseline.
