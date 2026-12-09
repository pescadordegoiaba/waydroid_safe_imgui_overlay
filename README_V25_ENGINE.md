# Critical Ops 1.80.0.f3358 — Engine Patch V25

V25 é uma correção dirigida à regressão observada na V24: o loading do pós-partida termina, a música do lobby já toca, porém a imagem fica totalmente preta.

## Diagnóstico

A música do lobby confirma que a cena/áudio já avançou. A V24, entretanto, redirecionava o catch do coroutine `O2E0509941+O945EA4042.OC666A4BD0 @ 0x16EB0DA` para `0x16EB836`. O disassembly mostra que esse endereço não é apenas cleanup: ele executa `O2E0509941.O8D3D4E21E(parent, 4, 0) @ 0x16E8A87`, isto é, um handler explícito de failure código 4. Isso é compatível com cena carregada, mas estado visual/UI mantido em falha.

A V19 tinha uma segunda fragilidade: apenas pulava o throw de `Error 8720`, deixando `source` e `central/global` latched. Como `O2E0509941.Update()` copia o source para o central repetidamente, o lobby podia continuar carregado sob um estado de erro persistente.

## V25

- Quando `state==2` e o erro central está presente, `O2E0509941.Update()` limpa `source` e chama o setter central com `null`, depois retorna. Não deixa mais o erro latched.
- O catch pós-partida agora faz apenas `parent->busy=false` e `MoveNext=false`, saltando diretamente ao epílogo. Não chama mais handler code 4.
- O fallback global V23 em `System.Number.NumberToString` continua removido.
- As guardas localizadas V21/V22 permanecem por enquanto.
- 90 FPS permanece configurado, mas V25 só reaplica `vSyncCount=0` / `targetFrameRate=90` quando `Camera.main` é válida. Durante destruição/recriação da câmera o enforcement é adiado.

`libunity.so` continua byte-idêntica à build original Unity `6000.3.13f1`.

## Arquivos principais

- `libil2cpp-v25-fixed.so`
- `libunity-v25-verified.so`
- `tools/patch_engine_v25.py`
- `tools/verify_engine_patch_v25.py`
- `tools/install_engine_patch_v25.sh`
- `tools/restore_engine_patch_v25.sh`
- `tools/run_v25_validation.sh`
- `docs/LOBBY_BLACKSCREEN_RE_V25.md`
- `docs/VALIDATION_V25_FULL.log`
