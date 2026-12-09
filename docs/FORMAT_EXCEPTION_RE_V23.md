# V23 — RE do `FormatException` no retorno ao lobby

Target: Critical Ops `1.80.0.f3358`, Unity `6000.3.13f1`, x86_64.

## Stack observado

O crash ocorre aproximadamente em 98% do retorno ao lobby. O primeiro erro real é:

`System.FormatException: Format specifier was invalid.`

A pilha passa por `System.Number.FormatUInt32`, pelo genérico ofuscado
`OFFC1BF2DC.OE05C23AFB.O299DAB171<T>()`, por toda a cadeia `O760C14C0E...O6B04CFE39()` e finalmente chega a `O2E0509941.Update()`.

Isso explica a observação anterior de `Error 8720`: o `Update` é consumidor/propagador do estado de erro; neste caso a origem está no formatter numérico.

## Resolução metadata + CodeGenModule

- `System.Number.FormatUInt32`: token `0x060008FD`, RVA `0x208B5C6`
- `System.Number.NumberToString`: token `0x06000916`, RVA `0x209273D`
- `O760C14C0E.O79C7E3973.OCC38BA9C5`: token `0x060000F6`, RVA `0x18817EB`
- `O760C14C0E.O79C7E3973.O7DA797B3A`: token `0x060000F7`, RVA `0x1876A16`
- `O760C14C0E.OF9A7B35A9.O6B04CFE39`: token `0x060001C2`, RVA `0x189A983`
- `O760C14C0E.O760C14C0E.O6B04CFE39`: token `0x060002B9`, RVA `0x18AE99D`

`O299DAB171` possui duas definições genéricas (`0x06000085` e `0x0600008A`) sem ponteiro direto no CodeGenModule e uma overload não-genérica `0x06000089 @ 0x187A089`. Por isso a V23 não adivinha qual generic-sharing thunk gerou o frame: o patch é aplicado no **throw compartilhado e confirmado de `System.Number.NumberToString`**, que aparece abaixo de `FormatUInt32` na pilha real.

## Throw compartilhado

O disassembly de `NumberToString` mostra que caracteres de formato não reconhecidos convergem para:

- RVA `0x2092CA7`
- file offset `0x208ECA7`

O bloco original aloca `System.FormatException`, carrega a mensagem `Format specifier was invalid.` e chama o helper de raise em `0x2092CE9`.

A mesma função já possui o handler nativo de formato **General / `G`** em `0x20928FB`.

## Patch V23

Original em `0x2092CA7`:

```asm
lea  rdi,[FormatException TypeInfo]
call ...
...
call raise_exception
```

V23:

```asm
2092CA7  jmp 0x20928FB
2092CAC  nop
2092CAD  nop
```

Bytes em file offset `0x208ECA7`:

- original: `48 8D 3D 9A 89 FD 00`
- V23: `E9 4F FC FF FF 90 90`

Assim, **somente o caminho que já seria classificado como format specifier inválido** cai no formatter `G`. Todos os specifiers válidos continuam nas branches nativas originais.

Isso também evita que `Error_0x2375`, `Error_0xC819` e o coroutine `O945EA4042.OC666A4BD0 @ 0x16EB0DA` sejam acionados por *esta* `FormatException`; eles não foram globalmente suprimidos na V23.

## Patches anteriores preservados

- V19: `Error 8720` deixa de ser fatal no branch conhecido.
- V21: `Failed to build header` não cria exceção quando o componente obrigatório já chegou nulo.
- V22: dois `NullReferenceException` específicos de teardown retornam valores neutros.

A `libunity.so` permanece byte-idêntica ao baseline porque o stack atual continua inteiramente na lógica IL2CPP/managed até `SetupCoroutine` apenas executar o IEnumerator.
