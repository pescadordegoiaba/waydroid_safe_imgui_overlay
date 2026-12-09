# Validacao ao vivo V25 x86_64 - ESP e hitbox

Data: 2026-08-16

Alvo: `com.criticalforceentertainment.criticalops`, processo Android PID 2275,
em partida no Waydroid. A validacao usou somente o perfil V25 x86_64 atual e
os artefatos em `/home/gullin/waydroid-cops/libs/`; nenhum offset de outra
versao ou arquitetura foi usado.

## Identidade do alvo

- `libunity.so`: `54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d`
- `libil2cpp.so`: `f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30`
- `global-metadata.dat`: `213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d`
- runtime injetado: `23623f21db3c8cb14ad9cf8ae7183a6a49056df4d027d923139ef45fe8b61a28`

Os hashes das imagens `libunity.so` e `libil2cpp.so` mapeadas pelo processo
foram iguais aos arquivos de engenharia reversa. O hash do runtime em
`/data/local/tmp/waydroid_v25/libwaydroid_v25_runtime.so` foi igual ao payload
x86_64 recompilado nesta sessao.

## Resultado

- Perfil estatico, fingerprints, ABI, matematica, bridge e simulacao de
  injecao: **PASS** (`V25_X86_64_VALIDATION=PASS`).
- Injecao real: **PASS**. `JNI_OnLoad` retornou `0x10006`, a biblioteca ficou
  mapeada e o instalador informou `hooks=0xff`.
- Runtime/main thread: **PASS**. `LateUpdate` executou continuamente e o
  `RuntimeActorManager` foi resolvido com `src=2`.
- ESP: **PASS**. Telemetria observada com `roster=9`, `actors=8`, `proj=8` e
  `esp_err=0`; o desenho continuou visivel com o menu oculto.
- Hitbox de cabeca: **PASS**. Com `flags=0x1001b`, a policy cobriu 7-8 atores,
  leu 77-88 geometrias, identificou `bodypart_mask=0x7ff`, executou os hooks
  `ray` e `threshold` e elevou `expanded_hits` de 0 para 699 durante a partida.
- Hitbox de peito e pernas: **NOT_RUN**. Essas duas opcoes nao foram ativadas
  na coleta final e nao sao apresentadas como validadas.

## Diagnostico da janela do ESP

Uma primeira tentativa nao exibiu o ESP porque a janela do overlay estava
minimizada: `WM_STATE=Iconic`, `_NET_WM_STATE_HIDDEN` e `map_state=Unmapped`.
Nesse estado o runtime continuava publicando snapshots, mas o compositor nao
apresentava a superficie OpenGL.

A janela foi desminimizada e o menu foi fechado pelo botao `Ocultar`, que e o
fluxo correto para entrar no modo overlay click-through. O estado passou para
`WM_STATE=Normal`, `map_state=Viewable`, geometria `1280x1024` e
`_NET_WM_STATE_ABOVE`. Nessa configuracao foram observados o HUD
`ESP x86_64: snapshot OK`, boxes, nomes e barras de health sobre a partida.

O botao `Minimizar` minimiza toda a janela e, portanto, tambem o desenho do
ESP. Durante o uso, mantenha a janela no modo `Ocultar` ou alterne com `F10` /
`Insert`.

## Evidencia resumida

```text
JNI_OnLoad pid=2275 key=0x539; starting installer
installed pid=2275 base=0x7f2e98c2f000 hooks=0xff
telemetry flags=0x1001b ... roster=8 actors=8 proj=8 policy=8
          hbseen=88 geom=88 mask=0x7ff ... esp_err=0
telemetry flags=0x1001b ... calls={...,ray:3795,thr:7710}
          ... expanded=699 esp_err=0
```

Conclusao: a injecao e a execucao do ESP e da hitbox de cabeca foram
confirmadas dinamicamente nesta build V25 x86_64. O resultado nao e inferido
apenas do build ou da simulacao host.
