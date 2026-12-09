# Hitbox / Error 8720 — solução v13 (x86_64)

## Conclusão

A v13 remove a expansão artificial do método Threshold (`RVA 0x1A289C0`) e mantém a expansão somente no caminho Ray (`RVA 0x1A285DB`). O Threshold continua hookado exclusivamente para telemetria e retorna bit a bit a decisão nativa.

O objetivo é preservar o efeito do hitbox no caminho que realmente constrói o registro de acerto, sem alterar o segundo pipeline que é usado como filtro/seleção de ator em alta frequência.

## Evidência dinâmica do crash v12

Na reprodução que terminou em `Error 8720`, os contadores imediatamente anteriores ao erro mostraram aproximadamente:

- Ray: 132 chamadas, 3 `MISS -> HIT` artificiais;
- Threshold: ~3938 chamadas, 106 `MISS -> HIT` artificiais;
- Sound ESP: 0 eventos;
- primeiro `ERROR8720_SOURCE`: `E[100]_[System.FormatException: Format specifier...`;
- o último hit expandido tinha sido um Threshold.

A desproporção de chamadas mostra que Threshold não está restrito ao disparo.

## Engenharia reversa do Ray

O caller `0x1A53F3D`:

1. lê `RuntimeActor + 0x130` (array de hitboxes);
2. lê `entry + 0x28` (Geometry);
3. passa `Geometry*` em RDI e Ray de 24 bytes na stack;
4. chama `0x1A285DB`;
5. somente no caminho `true` chama `0x199FF28`, que constrói o registro downstream de hit.

Portanto o Ray é o ponto apropriado, entre os dois hooks existentes, para representar uma decisão de hit que seguirá para o pipeline de acerto.

## Engenharia reversa do Threshold

O wrapper `0x19F7BC0` chama `0x1A289C0` para cada hitbox de um ator.

Ele é chamado por `0x19F7A1B`, que:

- percorre uma lista de atores candidatos;
- ignora candidato inválido/mesmo time conforme o fluxo nativo;
- chama o wrapper Threshold;
- retorna o ponteiro do ator quando um candidato é aceito.

Por sua vez `0x19FA3A7`:

- chama `GetActorValues` (`0x1A4739B`);
- resolve estado/time;
- chama `0x19F7A1B`;
- grava o ator retornado em um out-pointer;
- retorna booleano `selected != nullptr`.

Isso confirma que `0x1A289C0` participa de um pipeline de seleção/filtro de ator e não apenas da construção de hit records de um disparo. Expandir globalmente esse método pode fazer outras lógicas aceitarem atores/colisões que o jogo nativo rejeitaria.

## Alteração v13

### Ray

- continua chamando o método nativo primeiro;
- se nativo retorna true, preserva exatamente o resultado nativo;
- no modo `Safe Ray-only`, um MISS pode ser convertido em HIT somente pelo Ray expandido;
- `hitPoint` e `hitDistance` mantêm ABI/unidades nativas já validadas.

### Threshold

O hook agora é estritamente:

```cpp
const bool native = orig_hit_threshold(self, ray, closest, unit_radius, mi);
// apenas contadores/telemetria
return native;
```

Não há:

- `policy_lookup()`;
- `expanded_hit()`;
- escrita artificial em `closest`;
- `MISS -> HIT`;
- evento `HITBOX_THRESHOLD expanded`.

O hook permanece instalado para manter `hooks=0xFF` e permitir observar chamadas/native hit/native miss.

## Controle / IPC

A v12 publicava uma nova revisão de controle mesmo quando nenhuma configuração havia mudado. O log mostrou milhares de `CONTROL rev=...` em poucos segundos.

Na v13 `RuntimeBridge::sync_control()` compara o novo `RuntimeControl` com o último enviado e não incrementa a revisão nem grava `/proc/<pid>/mem` quando o conteúdo é idêntico.

Isso reduz ruído, IPC e trabalho no thread que consome o controle sem alterar gameplay.

## Comportamento esperado em runtime

Com hitbox ativo em `Safe Ray-only`:

- `calls_hit_threshold` continua crescendo rapidamente;
- `native_true_threshold/native_miss_threshold` continuam crescendo;
- `expanded_true_threshold` deve permanecer **0 durante toda a sessão**;
- `calls_hit_ray` cresce quando o pipeline de tiro usa o Ray;
- `expanded_true_ray` pode crescer quando um MISS nativo cai dentro da expansão configurada;
- `error.log` continua registrando `ERROR8720_SOURCE/GLOBAL/ARMED` para correlação.

Se `Error 8720` ainda aparecer em uma sessão na qual `expanded_true_threshold == 0`, o próximo isolamento é tornar o Ray também native-only. Mas a v13 remove especificamente o pipeline que dominou a reprodução do crash e que a RE confirmou ter uso de seleção contínua fora do hit-record builder.

## Validações

A suíte exige:

- hashes/fingerprints dos artefatos x86_64;
- ABI SysV dos dois métodos;
- `O2E0509941.Update()` e cadeia do `Error 8720`;
- call graph Ray -> hit record;
- call graph roster/team -> candidate selector -> Threshold;
- Threshold strict-native no source;
- Ray-only default;
- deduplicação de controle;
- compilação host-sim da runtime;
- bridge/ring-buffer;
- simulação de injeção com `hooks=0xFF`.
