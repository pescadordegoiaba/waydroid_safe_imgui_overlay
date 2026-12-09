# V26
Offsets x86_64 confirmados na lib instalada: Critical Ops Waydroid, Unity 6000.3.29f1 (96d2fe17529c), libil2cpp SHA256 ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab.
Nao reutilizar RVA de Unity 6000.3.13f1.

Mapa confirmado por metadata -40 + CodeGenModule + disassembly:
- roster: get_actors RVA 0x1B44E30, campo manager+0x70 (Span por RAX/RDX).
- ator local: get_current RVA 0x1B56016.
- PlayerData do id local: get_current_player_data RVA 0x1B5313E, mapa manager+0x58.
- player id corrente: RVA 0x1B506E5, manager+0x88 -> int.
- player id do ator: PlayerData em actor+0x138; id int em PlayerData+0x30.
- posicao do ator: RVA 0x1B80044 e um cache; a posicao viva vem de Transform em actor+0xE0 (raiz) e actor+0x170 (cabeca), lidas via Transform.position 0x2BD059A. +0x2B8 so como fallback.
- team: RVA 0x1B870A7; PlayerData state em +0xA8, reactive<int> em state+0xC8.
- nome: state+0x30 (Reactive<string>), get_Value no slot 0x31CB870.
- vida: state+0x68 (Reactive<int>), get_Value no mesmo slot int 0x31CB830.
- morte: state+0xE8 (Reactive<bool>), get_Value no slot 0x31CB7F8.
- +0x2B8 nao e campo do ator (fora do objeto, pertence a O57712C489) e vem (0,0,0); posicao viva so via Transform +0xE0/+0x170 (V28 runtime).
- NAO chamar o getter de team 0x1B870A7 nem get_current_player_data 0x1B5313E dentro de hook: levantam NRE (0x13F3BC7) quando pd+0xA8 / manager+0x58 sao nulos. Ler state+0xC8 direto.
- Publicar snapshot nunca pode depender de local_team/local_pos: sem contexto, filtros em passthrough (distance_allows). Local vivo com posicao invalida ja descartou todos os atores (distancia = |world| > max).
- ESP ligado sempre publica ator: segunda passada com team/distancia ignorados quando a primeira resulta vazia; overlay nunca bloqueia desenho por frescor (so avisa). Posicao cai para o cache +0x2B8 so quando o Transform falha.
- Camera.main nao e confiavel (nulo no estado vivo): guardar ultima camera valida + capturar a camera real pelo hook de WorldToScreenPoint (0x2B81880, HB_CAMERA). Dimensao de camera invalida nao pode zerar o snapshot; overlay cai para o tamanho do display e desenha com um ponto projetado so.
- Varredura completa a cada 3s: rebuild ignora throttle, hint de roster, filtro de time e de distancia, e le o roster inteiro do manager; dedupe por player_id antes de publicar.
- Nunca descartar ator por "morto" (state+0xE8 nao confirmado nesta build): marca AF_DEAD e o overlay pinta cinza. Mesma regra para tamanho de caixa: nao descartar por h pequeno (alvo longe some), so por projecao absurda.
- vSyncCount=0 so pode existir durante a partida: na troca de cena o Waydroid quebra o timebase do HAL (Choreographer "Frame time is ... in the future"), a SurfaceView do Unity e destruida e nao volta -> tela preta com o jogo vivo. Restaurar vSyncCount=1/targetFrameRate=-1 no mesmo frame em que o roster esvazia, antes da transicao.
- Nada de sonda propria no lobby: a runtime so age quando o proprio jogo chama get_actors com roster>0 (inicio de partida). Chamar get_actors/get_current por conta propria com manager de lobby levanta NRE dentro do hook e deixa a tela preta sem crash.
- provider do manager: slot 0x319F888, static_fields+0xB8 -> +0x8 -> +0x30.
- hitbox do jogo: RVA 0x1A5D102 (raycast) e 0x1A5CDC3 (threshold), Ray na pilha +0x100.
- hitbox owners: array manager+0x48; cada owner tem array de hitboxes em +0x110.
- hitbox entry: BodyPart int +0x20, Geometry +0x28, owner (ator) +0x30 — NAO e definition/config (V28 runtime).
- Geometry: center +0x20 (Vec3), Transform +0x38; raio nativo e a constante 1.0 em espaco local (0x88f124), nao um campo. Expansao = multiplicador sobre 1.0; threshold3 e diagnostico, nao gate.
Cameras/transform/audio/90fps: ver profiles/criticalops-x86_64-unity6000.3.29f1.ini.

V28 estatico: MatchManager ctor 0x17E8445 e StartMatchmaking 0x17E4425 (com SetIsMatchmaking 0x17E51A7, rotina 0x17E79B6) confirmados e ligados. register_actor 0x1B53B52 conhecido mas NAO ligado (assinatura de hook nao validada). RVAs de death/health (0x1B9ADD5/0x1B9AB37) devolvem Reactive, nao valor: continuar lendo state+0xE8/state+0x68 + get_Value. Bomb update e getInstance do MatchManager seguem sem RVA.
O patch de FormatException so pode alterar o sink invalido de System.Number.NumberToString para o handler General/G.
A libunity.so deve permanecer byte-identica ao baseline enquanto nao houver evidencia de defeito nela.
O runtime forca targetFrameRate=90 e vSyncCount=0 apenas em UnityMain.