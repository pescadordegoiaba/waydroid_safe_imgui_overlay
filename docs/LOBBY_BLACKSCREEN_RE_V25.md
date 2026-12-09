# V25 — RE da tela preta no retorno ao lobby

Target: Critical Ops `1.80.0.f3358`, Unity `6000.3.13f1`, x86_64.

## Sintoma observado

Depois de uma partida, o loading do retorno termina e a música do lobby começa a tocar, mas a tela permanece preta. Não há crash.

A mudança de áudio é uma evidência útil: a transição de cena progrediu até o lobby; portanto o defeito restante está na conclusão do estado visual/UI/câmera ou num estado global de failure que permaneceu ativo.

## Problema 1 — V24 chamava explicitamente handler de falha

Coroutine:

- `O2E0509941+O945EA4042.OC666A4BD0`
- RVA `0x16EB0DA`

A V24 redirecionava o catch para `0x16EB836`. O disassembly original desse destino é:

```asm
16EB836  mov byte ptr [rbx+0x20],0
16EB83A  xor r14d,r14d
16EB83D  mov rdi,rbx
16EB840  mov esi,4
16EB845  xor edx,edx
16EB847  call 0x16E8A87
16EB84C  mov eax,r14d
```

`0x16E8A87` resolve para `O2E0509941.O8D3D4E21E`. Portanto `0x16EB836` não é um simples epílogo: ele chama `handler(parent, 4, 0)`.

A V25 troca esse redirecionamento por cancelamento neutro após o catch:

```asm
16EB97B  mov rax,[rsp]          ; iterator self
16EB97F  mov rbx,[rax+0x20]     ; parent O2E0509941
16EB983  mov byte ptr [rbx+0x20],0
16EB987  xor eax,eax            ; MoveNext=false
16EB989  jmp 0x16EB84F          ; epílogo, sem handler(4)
```

Isso preserva a liberação do flag `busy`, encerra o IEnumerator e evita colocar o parent explicitamente no failure state 4 depois que a cena já avançou.

## Problema 2 — erro 8720 era pulado, mas permanecia latched

`O2E0509941.Update @ 0x16EA30F` trabalha com:

- source error TypeInfo slot `0x3068860`;
- central/global error TypeInfo slot `0x306A2C0`;
- central setter `0x16625D8`.

O patch V19 alterava apenas a branch `0x16EA5DA`, evitando o bloco de throw. Isso não consumia os estados de erro.

Na V25 a comparação volta ao comportamento estrutural original:

```asm
16EA5D8 cmp al,2
16EA5DA jne 0x16EA634
```

Quando `state==2` e o central está presente, o antigo bloco de `Exception("Error 8720")` é substituído por:

```asm
16EA5DC  lea rax,[0x3068860]
16EA5E3  mov rax,[rax]
16EA5E6  test rax,rax
16EA5E9  je 16EA5FE
16EA5EB  mov rax,[rax+0xB8]
16EA5F2  test rax,rax
16EA5F5  je 16EA5FE
16EA5F7  mov qword ptr [rax],0   ; source=null
16EA5FE  xor edi,edi
16EA600  call 0x16625D8          ; central setter(null)
16EA605  jmp 0x16EA634
```

Assim o erro é consumido em vez de apenas ter seu throw ignorado.

## 90 FPS durante transições

Wrappers confirmados da build:

- `UnityEngine.Application.set_targetFrameRate(int) @ 0x2A5FAF4`
- `UnityEngine.QualitySettings.set_vSyncCount(int) @ 0x2A7849E`
- `Camera.main @ 0x2A679B4`

A V24 reaplicava 90 FPS a cada segundo mesmo durante teardown/recriação de cena. A V25 primeiro consulta `Camera.main`. Se não houver câmera plausível, registra `FPS90 deferred` e não toca em vSync/targetFrameRate naquele ciclo. Depois que uma câmera válida existe novamente, reaplica `vSyncCount=0` e `targetFrameRate=90`.

Isso não prova que FPS era a origem da tela preta; a alteração apenas elimina o enforcement como variável durante a janela crítica de transição.

## Patches ainda preservados

V25 ainda carrega as guardas V21/V22 já testadas:

- prethrow guard do `Failed to build header`;
- dois fallbacks NullReference específicos de teardown.

O fallback global da V23 em `System.Number.NumberToString` permanece removido.

## Limite da confirmação

A engenharia reversa e as simulações confirmam o controle de fluxo, offsets, hashes, ABI e ausência do handler code 4 no catch V25. A confirmação de que o lobby volta a renderizar requer a reprodução dinâmica dentro do jogo, pois este sandbox não executa a sessão Waydroid do usuário.
