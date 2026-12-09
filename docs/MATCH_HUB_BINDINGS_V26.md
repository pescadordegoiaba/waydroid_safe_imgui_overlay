# Match Hub V26 — status dos bindings

| Área | Ação | Estado V26 | Implementação |
|---|---|---|---|
| Matchmaking | iniciar usando parâmetros atuais | **LIVE** | `MatchManager.StartMatchmaking(false) @ 0x16FBF92` |
| Matchmaking | selecionar Defuse/TDM/etc e escrever no cliente | BindingPending | enum confirmado; setter exato ainda não confirmado |
| Matchmaking | selecionar Ranked/Casual/etc e escrever no cliente | BindingPending | enum confirmado; setter exato ainda não confirmado |
| Party | criar | BindingPending | UI + protocolo prontos |
| Party | sair | BindingPending | UI + protocolo prontos |
| Party | convidar | BindingPending | UI + protocolo prontos |
| Party | expulsar | BindingPending | UI + protocolo prontos |
| Party | promover líder | BindingPending | UI + protocolo prontos |
| Comunidade | atualizar browser | BindingPending | filtros/UI/protocolo prontos |
| Comunidade | entrar por código | BindingPending | `RoomCode` confirmado como join source; service binding pendente |
| Comunidade | entrar em sala selecionada | BindingPending | UI/protocolo prontos |
| Comunidade | criar/hostear sala | BindingPending | UI/protocolo prontos |

## Política

`BindingPending` é intencional: a V26 não escreve offsets ou chama métodos apenas porque os nomes parecem relacionados. Uma ação passa a LIVE somente depois de metadata + disassembly + ABI + simulação confirmarem o fluxo.

Ações LIVE usam o fluxo oficial do cliente. Restrições e respostas do servidor continuam válidas; a V26 não fabrica sessão, room, password, ranked eligibility nem códigos de sucesso.
