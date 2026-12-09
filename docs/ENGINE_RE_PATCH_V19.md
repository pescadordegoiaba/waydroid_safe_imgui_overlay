# V19 — RE do crash de lobby / patch experimental da lógica IL2CPP

## Conclusão

Os artefatos fornecidos não mostram corrupção estrutural da engine. Eles são exatamente os mesmos do baseline previamente validado:

- `libil2cpp.so` original: `f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30`
- `libunity.so`: `54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d`
- `global-metadata.dat`: `213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d`

O erro está em uma rotina de gameplay compilada dentro de `libil2cpp.so`, não no runtime genérico do IL2CPP.

## O que o log realmente prova

O `error.log` anexado é da runtime v17, com `hooks=0x1ff`. Portanto ele não representa o jogo sem instrumentação. No fim do log:

- `expanded=0`;
- `O2E0509941.Update` entra em `state=2`;
- o último `ENTER` é 7483 e `EXIT` fica 7482;
- a runtime/processo desaparece depois;
- `source/global` ainda estavam nulos antes da entrada.

Na mesma v17 o hook direto do `Update` e milhares de rebuilds ainda existiam, então esse log não permite culpar o ELF original isoladamente.

## RE de O2E0509941.Update

Metadata/CodeGenModule:

- `O2E0509941.Update`: token `0x06005009`, RVA `0x16EA30F`.
- `OA42268302`: token `0x06005015`, RVA `0x16EA8DF`; trabalha sobre `this+0x68` e enumera/invoca objetos.
- `O85144A45F`: token `0x06004FF6`, RVA `0x16E6804`; trabalha sobre `this+0x78`, também enumera/invoca objetos e possui caminho de exceção gerenciada.

No caminho de `Update`:

```text
0x16EA5B1 call 0x16EA8DF
0x16EA5B9 call 0x16E6804
0x16EA5BE load TypeInfo 0x306A2C0
0x16EA5CF central_error != NULL ?
0x16EA5D3 load this+0x21
0x16EA5D8 cmp state,2
0x16EA5DA jne 0x16EA634
0x16EA5DC ... cria Exception ...
0x16EA5F3 metadata usage "Error 8720"
0x16EA607 Exception::.ctor
0x16EA61E raise
```

O jogo, portanto, decide deliberadamente encerrar esse `Update` com `Exception("Error 8720")` quando o erro central existe e `state==2`.

## Patch V19

O patch é propositalmente mínimo e não altera tamanho da seção, stack frame, chamadas, relocations ou ABI.

Original em RVA `0x16EA5DA` (file offset `0x16E65DA`):

```asm
75 58    jne 0x16EA634
```

Patched:

```asm
EB 58    jmp 0x16EA634
```

Resultado: quando o fluxo chega à checagem do erro central, ele vai direto ao epílogo e não constrói/levanta `Error 8720`.

Somente **1 byte** do `libil2cpp.so` muda:

```text
file offset 0x16E65DA: 0x75 -> 0xEB
```

SHA-256 patched:

`71b44ef3919186147705aa3f1ce2dcf72f1ff01d055bc5b32080723b2fb7f13f`

## libunity.so

Nenhum crash frame, branch ou dado analisado aponta para uma falha dentro da `libunity.so`. Ela também é byte-idêntica ao baseline. Por isso **não foi aplicado patch artificial na Unity**. `engine_patches/patched/libunity.so` é uma cópia verificada do binário original para manter o par correto da build.

## Limitação importante

Esse patch torna `Error 8720` não-fatal; ele não apaga o erro que fez o global ser preenchido. Se o jogo continuar com estado quebrado, outro erro aparecer ou a sessão falhar, o problema real está nos produtores/source e deve ser corrigido ali. Por isso V19 deve ser tratado como patch experimental de isolamento, não como prova de correção completa da lógica do jogo.
