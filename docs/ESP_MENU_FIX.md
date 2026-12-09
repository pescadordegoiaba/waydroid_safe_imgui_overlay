# Correção ESP + ocultação do menu (x86_64 / Waydroid)

## Problemas encontrados

1. **Filtro de equipe podia zerar o ESP**
   - `esp_show_unknown` vinha desativado.
   - Se a cadeia de team ainda não resolvesse um ator, ele era descartado mesmo no modo **Todos**.
   - Correção: modo Todos é tolerante a team desconhecido e `esp_show_unknown` passa a iniciar habilitado.

2. **Bridge dependia apenas do mapping nomeado da runtime**
   - O bloco compartilhado pode cair em `.bss`/mapping anônimo adjacente ao ELF.
   - Correção: busca em mapping nomeado, mapping RW adjacente e fallback RW limitado/validado por magic+version+size.

3. **Publicação do snapshot dependia demais de `LateUpdate`**
   - Correção: `GetActorValues` e `GetCurrentActor` agora também podem reconstruir/publicar snapshot quando estiverem na main thread e ele estiver stale.

4. **Ausência de BodyPart reconhecido podia remover todos os boxes**
   - Correção: cabeça/pés possuem fallback baseado na posição raiz do `RuntimeActor`; hitboxes reais continuam tendo prioridade quando disponíveis.

5. **Menu só alternava por F10 com foco GLFW**
   - Correção: F10 e Insert funcionam por GLFW e captura global X11/XWayland, além do botão **Ocultar** no próprio painel.

## Diagnóstico no HUD

Com `HUD de diagnostico ESP` habilitado, o canto superior esquerdo mostra o estado do pipeline.

- **Marcador de teste aparece, snapshot indisponível**: ImGui/overlay está desenhando; problema está no bridge/runtime.
- **hooks = 0 / manager = 0**: payload não foi injetado corretamente ou os hooks não foram instalados.
- **camera = 0 / dimensão 0x0**: câmera principal ainda não foi obtida nessa cena.
- **roster > 0 e actors = 0**: atores chegaram, mas foram removidos por validação/filtros/getters.
- **actors > 0 e projected = 0**: investigar posição/W2S/câmera.
- **projected > 0 e nenhuma box**: investigar viewport/limites de tela.

## Teste recomendado

```bash
./tools/run_v25_x86_validation.sh
./tools/build_android_payloads.sh
./tools/inject_v25_runtime.sh
```

O protocolo compartilhado mudou de **v3 para v4**. Portanto, após atualizar o overlay, **recompile e reinjete o payload**. Um payload v3 já residente no processo é intencionalmente rejeitado pelo bridge v4.

No menu, abra `Modding -> V25 Features -> Visual` e use **Preset ESP tolerante / diagnostico**.

## Engenharia reversa preservada

Esta correção não substituiu RVAs confirmados por palpites. A suíte continua verificando fingerprints/disassembly de `GetActorValues`, `GetCurrentActor`, PlayerId, posição, health, team, hitbox Geometry/Transform, Camera W2S e LateUpdate na build x86_64 analisada.
