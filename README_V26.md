# Critical Ops 1.80.0.f3358 — Match Hub V26

V26 adiciona ao overlay/modding um **hub de partidas independente da cena visual do lobby**. A motivação é simples: mesmo quando o lobby do jogo fica preto após uma partida, a runtime continua viva e pode operar o fluxo oficial de matchmaking pelo `UnityMain`.

## Interface

Nova página lateral **Partidas**, dividida em:

- **Jogar** — seleção visual dos 12 `GameMode` recuperados do metadata e das 6 filas (`Custom`, `Ranked`, `Casual`, `Practice`, `Training`, `Tutorial`).
- **Party** — create/leave/invite/kick/promote e painel preparado para membros/eligibilidade.
- **Comunidade** — join por room code/password, filtros por nome/modo, mostrar salas cheias, special commands, sort, browser e host room.
- **Diagnóstico** — ponteiro do `MatchManager`, origem da captura, hook mask, contadores de comandos, último resultado e log filtrado do Match Hub.

A UI não inventa salas, membros ou sucesso de servidor.

## Binding LIVE confirmado

`O679B111CF.O4DF85C72A @ 0x16FBF92`, token `0x0600512D`, foi confirmado por metadata, literal de debug e disassembly como:

```text
MatchManager.StartMatchmaking(bool continue)
```

O ramo `continue=false` é o início novo: inicializa `self+0x40`, chama `SetIsMatchmaking(true)`, cria o coroutine em `0x16F9595` e o inicia em `0x1A18EDC`.

Assim, o botão **Iniciar matchmaking com parâmetros atuais (LIVE)** chama `StartMatchmaking(false)` no MatchManager real.

A instância é capturada por hook pass-through no `.ctor @ 0x16FD3E4`; se a injeção ocorrer depois da construção, há fallback pelo getter `O95151E6A4 @ 0x16EE3CD`, somente no `UnityMain` e rate-limited.

## Bindings ainda pendentes

Os enums de modo/fila/join source e 44 respostas oficiais estão confirmados, mas os setters/serviços exatos para:

- escrever explicitamente Defuse/TDM/Ranked/etc nos parâmetros;
- party create/leave/invite/kick/promote;
- community browse/join/host;

ainda não foram marcados como LIVE. Esses botões usam o command bus completo e retornam `BindingPending` até a assinatura e o ABI serem confirmados por RE. Isso evita chamar RVAs por nome aparente ou fabricar sessão/room/token.

## Runtime

- protocolo compartilhado: **19**
- capability nova: `HB_MATCH_MANAGER = 1<<9`
- hook mask esperado: **`0x3FF`**
- build string: `Unity 6000.3.13f1 x86_64 v26-match-hub-fps90`
- payload continua se chamando `libwaydroid_v25_runtime.so` por compatibilidade com o build/injector existente.

Os 90 FPS da V25 permanecem integrados.

## Validação

Execute:

```bash
./tools/run_v26_validation.sh
```

Ela valida fingerprints x86_64, metadata, CodeGenModule, xrefs do literal `StartMatchmaking`, semântica de fresh-start, protocolo, runtime host-sim, bridge, menu, ring-buffer e simulação de injeção `hooks=0x3FF`.

Documentos principais:

- `docs/MATCH_HUB_RE_V26.md`
- `docs/MATCH_HUB_BINDINGS_V26.md`
- `docs/DISASSEMBLY_MATCH_MANAGER_V26.txt`
- `docs/VALIDATION_V26.log`
