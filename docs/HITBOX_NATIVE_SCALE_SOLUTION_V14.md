# Hitbox v14 — native Geometry Transform scale

## Evidência do crash v13

No log real v13, `expanded_true_threshold` permaneceu em `0` durante toda a sessão, porém o processo ainda morreu abruptamente após uma sequência de `HITBOX_RAY MISS->HIT`. O último evento de alteração foi um Ray expandido em `runtime_ms=7344191`; cerca de 213 ms depois ainda houve um rebuild de policy e então o processo terminou sem `ERROR8720_SOURCE/GLOBAL/ARMED`. Isso elimina o Threshold artificial como causa necessária e mostra que manter qualquer `MISS->HIT` forjado dentro de `Geometry::Ray` continua inseguro.

## Descoberta de engenharia reversa

O disassembly de `Geometry.OnEnable` mostra o caminho nativo usado pelo jogo para definir tamanho da Geometry:

- `Geometry + 0x30` -> objeto/configuração da Geometry;
- configuração `+0x1C/+0x24` -> posição aplicada ao Transform;
- configuração `+0x28/+0x30` -> rotação aplicada ao Transform;
- configuração `+0x38/+0x40` -> `Vector3 localScale`;
- `0x2AB5CA9` -> setter de `Transform.localScale`;
- `Geometry + 0x38` -> Transform da própria Geometry.

Trecho decisivo:

```asm
mov    0x30(%rbx),%rax
...
movsd  0x38(%rax),%xmm0
movss  0x40(%rax),%xmm1
mov    %r14,%rdi
call   0x2AB5CA9
...
call   0x2AA5503
mov    %rax,0x38(%rbx)
```

O wrapper `0x2AB5CA9` recebe o `Vector3` por ABI SysV (`xmm0/xmm1`) e despacha ao setter nativo do Transform.

## Alteração v14

A v14 remove totalmente a expansão artificial dos dois métodos:

- `0x1A285DB` Ray: somente chama original e registra telemetria;
- `0x1A289C0` Threshold: somente chama original e registra telemetria;
- `expanded_hit`, `policy_lookup` e a policy de ponteiros deixam de participar do hotpath do disparo.

A expansão passa a ocorrer somente durante o scan de roster/hitboxes, na Unity thread, aproximadamente 1 Hz:

```text
RuntimeActor
  -> hitbox[]
      -> entry BodyPart +0x20
      -> Geometry +0x28
          -> config +0x30
              -> base localScale +0x38
          -> Transform +0x38
              -> set_localScale @ 0x2AB5CA9
```

Escala aplicada:

```cpp
targetScale = configuredBaseScale * userMultiplier;
```

Quando a região é desativada ou `Native-only / restaurar` é selecionado, o runtime reaplica a escala original diretamente da configuração `Geometry+0x30`, em vez de restaurar um valor cacheado potencialmente stale.

## Por que é mais consistente

Os próprios métodos Ray/Threshold usam o Transform da Geometry para converter coordenadas. Portanto alterar o `localScale` pelo caminho nativo faz todos os consumidores enxergarem a mesma Geometry maior. Não existe mais a situação:

```text
Geometry nativa = MISS
hook = HIT
outro validador = MISS
```

Agora a decisão é produzida pelo código original a partir de uma Geometry cuja escala foi realmente alterada.

## Segurança de ponteiros

O hotpath do disparo não acessa mais banco/cache de Geometry. O setter é chamado somente sobre `Geometry/Transform` obtidos do roster/hitbox array atual durante o rebuild. A escala-base vem da própria configuração atual da Geometry, evitando acumulação do multiplicador.

## Telemetria v14

Novos campos:

- `hitbox_scale_applied`
- `hitbox_scale_restored`
- `hitbox_scale_failures`
- `last_hitbox_scale_ms`

No `error.log`, o esperado é:

```text
HITBOX_SCALE native-scale applied=... restored=... failures=0 ...
shot={ray:... forged:0,thr:... forged:0}
```

`forged` precisa permanecer `0` para Ray e Threshold durante toda a sessão.
