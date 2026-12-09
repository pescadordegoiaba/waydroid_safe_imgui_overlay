# Match Hub V26 — engenharia reversa x86_64

Alvo: Critical Ops `1.80.0.f3358`, Unity `6000.3.13f1`, Waydroid x86_64.

## Tipos de modo confirmados no `global-metadata.dat`

`O66F63483E.O800DF5EE1`, token `0x02000135`, image `O5C3E83097.dll`:

| Valor | Campo |
|---:|---|
| 0 | Defuse |
| 1 | TeamDeathMatch |
| 2 | GunGame |
| 3 | DynamicGame |
| 4 | Sharpshooter |
| 5 | Infection |
| 6 | Defend |
| 7 | FreeForAll |
| 8 | Survival |
| 9 | Elimination |
| 10 | Event |
| 11 | PVETDM |

`O66F63483E.O263783564`, token `0x020002BB`: `Custom=0`, `Ranked=1`, `Casual=2`, `Practice=3`, `Training=4`, `Tutorial=5`.

`OD655964FA`, token `0x02000BBE`: `Offline=0`, `Host=1`, `QuickPlay=2`, `PlayAgain=3`, `ProfileJoin=4`, `RoomCode=5`, `Browse=6`, `Reconnect=7`, `Matchmaking=8`.

O enum oficial de resposta `O66F63483E.O27FD9C672` (token `0x0200016C`) foi recuperado integralmente. Ele inclui `InvalidSessionToken`, `Banned`, `RoomIsFull`, `PasswordRequired`, `PingTooHigh`, `PartyNotAllowed`, `InactiveRankedSeason`, `AlreadyInMatchmaking` e termina em `TooManyMessages=43`. A V26 não contorna nenhum desses retornos.

## MatchManager

Tipo `O679B111CF`, token `0x02000C4E`, image `O498BADD9E.dll`.

| Função | Token | RVA | Evidência |
|---|---:|---:|---|
| `O95151E6A4` | `0x060050F2` | `0x16EE3CD` | getter/resolver que retorna MatchManager |
| `O249278038` | `0x06005103` | `0x16F7207` | `SetIsMatchmaking(bool)` pelo literal de debug |
| `O4DF85C72A` | `0x0600512D` | `0x16FBF92` | `StartMatchmaking(bool continue)` |
| `.ctor` | `0x0600513C` | `0x16FD3E4` | construtor; usado para capturar instância viva |
| `O44223F6A1` | `0x06005144` | `0x16FEAFA` | `OnMatchmakingParametersUpdated(...)` pelo literal de debug |

O literal `MatchManager.StartMatchmaking() - continue {0}` resolve para o usage encoded `0xA0004B2D`, slot VA `0x30D6EB8`. Há xrefs RIP-relative em `0x16FBFA3` e `0x16FBFCE`, ambos dentro de `O4DF85C72A`.

## Semântica confirmada de StartMatchmaking

No x86_64 SysV:

- `RDI = this` (`MatchManager*`)
- `ESI = bool continue`
- `MethodInfo*` não é lido no caminho observado.

O ramo `continue == false` em `0x16FC004`:

1. chama `0x1B7B52E`;
2. armazena o retorno em `self+0x40`;
3. chama `O249278038(self, true)` em `0x16FC019`;
4. cria o coroutine por `0x16F9595`;
5. inicia o coroutine por `0x1A18EDC`.

Portanto `StartMatchmaking(false)` é o fluxo confirmado para um início novo usando os parâmetros que o cliente oficial já possui. `true` tem semântica de continuação/retry e não é usado pelo botão LIVE da V26.

## Captura segura do manager

A runtime instala um hook pass-through somente no `.ctor @ 0x16FD3E4`; chama o original e memoriza `self`. Caso a runtime seja injetada depois da criação do manager, em `UnityMain` é usado, no máximo uma vez por segundo até resolver, `O95151E6A4 @ 0x16EE3CD` como fallback.

Nenhum scan de heap é necessário.

## Limite atual da V26

A engenharia reversa confirma o início de matchmaking com **parâmetros já configurados pelo próprio cliente**. Ainda não foi confirmada a assinatura exata dos setters/serviços que alteram explicitamente modo, fila, party e community rooms. Por isso essas ações aparecem na UI e no command bus, mas retornam `BindingPending` em vez de chamar RVAs por suposição.

Isso evita falsos positivos e também evita contornar regras oficiais de ranked, sessão, ban, party, password ou ping.
