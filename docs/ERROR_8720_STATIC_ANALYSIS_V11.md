# Error 8720 — análise estática x86_64 e isolamento ESP/Hitbox (v11)

## Escopo e artefatos

Esta análise usa como baseline o `stable(1).zip`, que foi reportado como funcional para ESP e hitbox, e os binários de `x86_64_libs.zip`. Os três artefatos x86_64 conferem byte a byte com a build usada pelo baseline:

- `libil2cpp.so`: `f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30`
- `libunity.so`: `54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d`
- `global-metadata.dat`: `213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d`

Nenhum RVA ARM64 foi usado nesta análise.

## 1. O que é `Error 8720`

`O2E0509941.Update()` foi resolvido por metadata + CodeGenModule:

- image: `O498BADD9E.dll`
- token: `0x06005009`
- RVA x86_64: `0x16EA30F`

A string literal `Error 8720` existe no `global-metadata.dat` desta build.

O trecho decisivo do disassembly é:

```asm
16ea5be  TypeInfo 0x306A2C0
16ea5c8  static_fields = klass+0xB8
16ea5cf  cmpq $0,(static_fields[0])
16ea5d3  mov 0x21(this), al
16ea5d8  cmp $2, al
16ea5da  jne ...
16ea5dc  aloca System.Exception
16ea5f3  metadata usage 0x30CFC80  ; "Error 8720"
16ea607  System.Exception::.ctor
16ea61e  raise exception
```

Portanto `Error 8720` não é um SIGSEGV aleatório convertido em mensagem. O jogo lança deliberadamente a exceção quando as duas condições abaixo coexistem:

1. o valor global em `TypeInfo 0x306A2C0 -> static_fields[0]` está preenchido;
2. o byte de estado em `O2E0509941 + 0x21` vale `2`.

Há outro caminho de exceção em `0x16EA644` para `this+0x30 == null`, mas ele é separado e **não** é o caminho que constrói `"Error 8720"`.

## 2. Como o estado global de erro é alimentado

No mesmo `Update`, o jogo materializa `TypeInfo 0x3068860`, lê `static_fields[0]` e chama:

- `OA44E021EA.O9FBB00F6A::O7BCD4F364`
- RVA `0x16625D8`

Esse método é o setter/propagador do estado global usado pelo `Error 8720`. O disassembly mostra que ele compara o valor anterior com o novo, grava o novo valor em `TypeInfo 0x306A2C0 -> static_fields[0]` com write barrier e, em caso de mudança, encaminha para o logger em `0x1662673`.

Existem vários call-sites adicionais do setter em handlers de estado (`OA44E021EA.OAAEE53A57`) e em `OA44E021EA.OE03D2EECC::O90E0C6BFC`. Não há chamada direta a esse setter nos dois callers imediatos das funções de colisão do hitbox. Logo, uma relação hitbox -> Error8720, se existir, é **indireta**, por processamento posterior do resultado do tiro/evento/estado.

A semântica exata do TypeInfo `0x3068860` não pode ser recuperada com segurança apenas pelos nomes ofuscados; a análise não o renomeia por suposição.

## 3. ESP normal: risco estático

O caminho principal do ESP faz:

- leitura do roster;
- `RuntimeActor` posição/dead/player id;
- PlayerData/team/health/name;
- Camera.main / WorldToScreen;
- Transform positions;
- cópia para `RuntimeSnapshot`, que pertence à `.so` do mod.

A validação estática não encontra escrita direta `*field<T>(game_object/actor/...) = ...` no runtime. Box, line, nome, vida, time e distância são portanto essencialmente **read-only em relação ao estado do jogo**.

Isso torna o ESP principal um candidato fraco para gerar deliberadamente o estado global que leva ao `Error 8720`.

### Exceção: Sound ESP

O baseline tinha um problema de robustez independente:

```cpp
orig_audio(...);
GameObject_get_transform(game_object); // uso depois da função original
```

Além disso, `g_sounds[]` era escrito pelo callback de áudio e lido pelo rebuild do ESP sem sincronização estrutural. Se essas rotas ocorrerem em threads diferentes, isso constitui data race C++.

Como disparos geram eventos de áudio, esse hook é correlacionado temporalmente com tiro e precisa ser isolado.

Na v11:

- com Sound ESP desligado, o hook não faz chamadas extras Unity/GameObject;
- quando ligado, a posição é copiada **antes** de `orig_audio`;
- o ring de sons usa lock por slot, removendo a data race estrutural.

Isso elimina o Sound ESP como confundidor sem alterar o ESP normal.

## 4. Hitbox: ABI e memória

### Ray path

Caller confirmado:

- `OD6199F0BC.OAA6B0AB8F::O8426D57D3`
- token `0x0600161D`
- RVA `0x1A53F3D`
- call `0x1A53FE7 -> 0x1A285DB`

O caller carrega:

```asm
actor+0x130       -> array de hitboxes
entry+0x28        -> Geometry* em RDI
Ray 24 bytes      -> stack
RSI               -> Vec3* hitPoint
RDX               -> float* hitDistance
```

A assinatura C++ usada pelo runtime corresponde ao ABI SysV x86_64 observado.

Quando `0x1A285DB` retorna true, o caller constrói um registro de hit com alvo, entry/BodyPart, hitPoint e hitDistance e o adiciona ao buffer/lista posterior. Portanto, transformar false -> true não é cosmético: altera o conjunto de hits que o restante do gameplay processa.

### Threshold path

Caller confirmado:

- `OD6199F0BC.OF468627B6::O1EC2431ED`
- token `0x06000CFD`
- RVA `0x19F7BC0`
- call `0x19F7D1D -> 0x1A289C0`

ABI observado:

```asm
Geometry*     -> RDI
Ray 24 bytes  -> stack
float* closest -> RSI
bool          -> EDX
```

Também corresponde à assinatura do hook.

### Semântica do raio nativo

A RE do corpo nativo elimina outra suspeita:

- `0x1A285DB` usa esfera local de raio base `1.0`;
- `0x1A289C0` usa raio ao quadrado `1.0` quando o bool está ativo e `9.0` (raio `3.0`) no outro caso;
- o runtime usa exatamente `base=1` ou `base=3` no threshold;
- o nativo grava distância linear no output do Ray path;
- o nativo usa distância ao quadrado no `closest` do threshold;
- o runtime preserva essas mesmas unidades.

Assim, não há evidência estática de corrupção causada por assinatura errada, tamanho errado do `Ray`, ou unidade errada dos outputs.

## 5. O risco real do hitbox

O comportamento fundamental do baseline é:

```cpp
if (orig_hit_ray(...))
    return true;

// native MISS
if (policy expansion intersects)
    return true; // mod-created HIT
```

E o threshold faz a mesma classe de transformação.

Logo, o principal risco não é corrupção de memória; é **corrupção lógica / violação de invariantes**:

```text
colisão nativa = MISS
        ↓
hitbox expandido = HIT
        ↓
caller cria um hit record normal
        ↓
subsistemas posteriores tratam o evento como um acerto nativo
```

Se outra parte do jogo, da sessão ou do backend validar esse evento contra uma geometria/estado diferente, ela pode alimentar a cadeia de erro global. A análise estática comprova a possibilidade de `MISS -> HIT` e a construção posterior de hit records; ela **não consegue provar sozinha** qual subsistema downstream (local ou remoto) preenche o erro global.

## 6. Ranking após análise estática

1. **Hitbox / transformação MISS -> HIT: alta probabilidade relativa**, especialmente porque o erro foi reportado somente durante disparos. É o único dos dois recursos principais que muda a decisão de gameplay usada pelo pipeline do tiro.
2. **Sound ESP baseline: risco secundário real**, porque também é acionado por tiros e tinha post-original access + possível data race. A v11 remove esses dois riscos para o teste.
3. **ESP normal (box/name/health/team/W2S): baixa probabilidade**. Não há caminho de escrita no estado do jogo encontrado.
4. **Corrupção ABI/memória pelos hooks de hitbox: baixa probabilidade**. Callers, Ray de 24 bytes, registradores e unidades dos outputs foram confirmados por disassembly.
5. **RuntimeActorManager stale/scene lifecycle: risco geral de estabilidade**, porém correlaciona mal com “somente ao disparar” e tende mais a native/null faults do que ao throw deliberado `Error 8720`.

## 7. Build diagnóstica v11

A v11 é baseada no `stable` funcional e adiciona quatro modos, sem trocar os RVAs:

- `Full (stable original)`: comportamento do hitbox original + telemetria;
- `Native-only / telemetria`: instala os mesmos hooks e conta chamadas, mas nunca converte MISS em HIT;
- `Ray expansion only`;
- `Threshold expansion only`.

Telemetria adicionada:

- native true/miss por Ray e Threshold;
- expanded true por cada hook;
- timestamp do último expanded hit;
- eventos Sound ESP vistos/capturados/ignorados;
- ponteiros/texto dos dois estados envolvidos na cadeia `Error 8720`.

## 8. Matriz de isolamento recomendada

Use sessões separadas/reinicie o processo entre testes:

| Teste | ESP | Sound | Hitbox mode | Interpretação se Error8720 ocorrer |
|---|---:|---:|---|---|
| A | ON | OFF | Native-only | expansão de hitbox não é necessária para o erro; investigar runtime/ESP core/outro estado |
| B | OFF | OFF | Full | evidência muito forte contra o hitbox se o erro reaparecer após tiro |
| C | OFF | OFF | Ray only | isola `0x1A285DB` |
| D | OFF | OFF | Threshold only | isola `0x1A289C0` |
| E | ON | ON | Native-only | isola Sound ESP já endurecido |
| F | ON | OFF | Full | reproduz ESP + hitbox sem áudio como confundidor |

O dado mais valioso é observar quando `error8720_source_text`/`error8720_global_text` passa de vazio para preenchido em relação a `last_expanded_ms`.

Se o global mudar imediatamente após um `expanded_true_ray` ou `expanded_true_threshold`, a cadeia causal fica muito mais forte. Se o global mudar com `Native-only`, a expansão de hitbox é inocentada para aquela reprodução.

## Conclusão

A análise estática **não encontrou evidência de que o ESP normal corrompa `O2E0509941.Update()`**. Também não encontrou evidência de ABI errada nos hooks de hitbox.

O `Error 8720` é um throw deliberado de uma máquina de estados central após um erro global ser registrado. Entre ESP e hitbox, o hitbox é o suspeito principal porque transforma decisões nativas de colisão e injeta hit records adicionais no pipeline do disparo. A v11 foi construída para provar ou refutar isso em runtime sem remover os hooks nem depender apenas de “crashou/não crashou”.
