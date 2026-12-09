# BRIEF — Critical Ops x86_64 / Unity 6000.3.29f1 (leitura para agentes)

Projeto: /home/gullin/Downloads/stable-match-hub-v26
Alvo vivo: Waydroid LineageOS x86_64, Android 13 (API 33), pacote
`com.criticalforceentertainment.criticalops`, processo atual PID 89375 (uid 10147).

Artefatos:
- libil2cpp instalada:
  /home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so
  SHA256 ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab
- libunity.so (mesma pasta), Unity `6000.3.29f1 (96d2fe17529c)`
- metadata extraido da base.apk:
  /home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/global-metadata.dat
  versao protegida `-40`
- payload compilado:
  /home/gullin/cops/payloads/x86_64/libwaydroid_v25_runtime.so
  /home/gullin/cops/payloads/x86_64/AndKittyInjector
- dist: /home/gullin/cops/dist
- NDK: /home/gullin/Android/Sdk/ndk/26.1.10909125 (r26d)

Modulo Python pronto (parser metadata -40 + ELF + indices):
/home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/lib_ctx.py
Uso:
    import sys; sys.path.insert(0,'/home/gullin/.hermes/cache/scratch/cops-6000.3.29f1')
    import lib_ctx as C
    C.elf, C.meta40, C.rvas, C.blob, C.base, C.owner(va), C.info_rva(rva), C.tn(ti)

Layout do metadata -40 (confirmado): tabela 2 = strings, 14 = imagens (stride 36),
27 = tipos (stride 76), 28 = campos (stride 10), 29 = metodos (stride 30).
Elf64 via tools/re_x86_il2cpp.py; metodo -> RVA por CodeGenModule
(`C.elf.method_rva(image, token)`); RVA -> type/method por `C.info_rva`.

## Ja confirmado (nao re-derivar sem evidencia contraria)

Roster/ator:
- get_actors RVA 0x1B44E30, campo manager+0x70 (Span em RAX/RDX)
- get_current RVA 0x1B56016
- get_current_player_data RVA 0x1B5313E (manager+0x58)
- current player id RVA 0x1B506E5 (manager+0x88)
- PlayerData no ator: +0x138; id int em PlayerData+0x30
- team: RVA 0x1B870A7; PlayerData.state +0xA8; reactive +0xC8
- reactive.get_value RVA 0x1ECDE25 (self,out,MethodInfo em RDI/RSI/RDX)
- MethodInfo slot do team: 0x31CB830
- provider: slot 0x319F888 -> static_fields+0xB8 -> +0x8 -> +0x30

Posicao (RECEM-CORRIGIDO, validar):
- RVA 0x1B80044 le cache +0x2B8 (xmm0 x,y / xmm1 z); NAO e posicao viva
- o jogo le Transform em actor+0xE0 (raiz) e actor+0x170 (cabeca) via
  Transform.get_position RVA 0x2BD059A (call sites 0x1B7CAE5, 0x1B8018F)
- runtime agora usa Transform e deixa +0x2B8 de fallback

Hitbox:
- raycast 0x1A5D102, threshold 0x1A5CDC3, Ray na pilha +0x100
- owners: array em manager+0x48; array de hitboxes do owner em +0x110
- entry: BodyPart +0x20, Geometry +0x28, definition +0x30
- Geometry: center +0x20, cached Transform +0x38
- o ator do roster NAO expoe array de hitboxes nesta build

Unity:
- Camera.main 0x2B822F1, W2S 0x2B81880, pixelW/H 0x2B80250/0x2B802E4
- Transform.position 0x2BD059A, worldToLocal 0x2BD102F,
  TransformPoint 0x2BD1B67, GameObject.transform 0x2BC30E8
- metadata.initialize 0x13F3983
- set_targetFrameRate 0x2B7A2DB, set_vSyncCount 0x2B92E53
- LateUpdate (frame hook) 0x1AB06AC, audio 0x1721FBB

Ainda EM ABERTO (objetivo desta rodada):
1. nome do jogador: Reactive<string> no state e o MethodInfo slot de get_Value<string>
2. vida atual: campo/decoder e o slot do MethodInfo (int ou float)
3. morte (is_dead): metodo/propriedade
4. confirmar semantica de +0xE0/+0x170 (raiz x cabeca) e se existe Transform melhor
5. por que o ESP detecta atores mas nao movimenta as caixas (runtime x cache)
6. crash no fim da partida com runtime injetado

## Restricoes

- NAO modificar binarios do jogo, APK, libunity.so nem a libil2cpp.
- NAO escrever em /var/lib/waydroid, nem em dados de save.
- Analise estatica: somente leitura. Pode gerar scripts e relatorios.
- Root atualmente NAO disponivel (sudo pede senha). Nao tente obter credenciais.
  Se precisar de /proc do jogo, produza o script/comando exato e registre no relatorio.
- Nao inventar offset: todo valor reportado precisa de fingerprint (bytes, RVA,
  call site) que outra pessoa consiga reproduzir com os comandos do relatorio.

## Formato de saida

Relatorio markdown em /home/gullin/Downloads/stable-match-hub-v26/reports/
com: contrato, RVA/offset, ABI, evidencia (bytes e call sites), confianca
(confirmado / provavel / descartado), e comandos reproduziveis.
Resumo final curto no retorno do agente.