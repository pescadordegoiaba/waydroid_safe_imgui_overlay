# waydroid_safe_imgui_overlay — Critical Ops Match Hub (V26) + Multi-alvo

Overlay externo em C++/Dear ImGui para pesquisa **autorizada** em apps Android rodando
no Waydroid (LineageOS x86_64, Android 13 / API 33). O processo host roda no Linux
(lado host do LXC), anexa ao processo do jogo via `/proc/<pid>/mem` e injeta um payload
de runtime (`libwaydroid_v25_runtime.so`) via `AndKittyInjector`.

> Uso restrito a ambientes de pesquisa próprios e autorizados. Sem garantias.

---

## 1. Estado atual (resumo)

| Componente | Estado |
|---|---|
| Overlay host (`build/waydroid_overlay`) | Compila e roda (CMake + ImGui 1.91.9b + GLFW/OpenGL3) |
| Runtime Android (`android_runtime/v25_runtime.cpp`) | Compila para x86_64 (NDK r26d) e é injetado no processo do jogo |
| Scanner Rust `ebperf` (`rust/ebperf`) | Integrado ao overlay via crate `modding_core` (link único da std) |
| Aba Modding (multi-alvo) | Critical Ops (IL2CPP), Estilo BR (IL2CPP custom/arm64+houdini), Drag Racing (libGDX/ART) |
| `modding.cpp` | **Shim C++ fino (UI ImGui)**; toda a lógica em **Rust** (`rust/modding_core`) |
| Offsets | Confirmados por metadata `-40` + CodeGenModule + disassembly para Unity **6000.3.29f1** |

Alvos já trabalhados no projeto:

- **Critical Ops** `com.criticalforceentertainment.criticalops` — Unity 6000.3.29f1 x86_64 (alvo principal, ESP/hitbox/match hub/90 FPS).
- **Estilo BR** `com.rfentertainment.estilobr` — Unity 6000.4.10f1 **arm64-v8a** traduzido por libhoudini; metadata cifrado, sem exports `il2cpp_*`.
- **Drag Racing: Streets** `mobi.square.sr.android` — libGDX + Java (DEX/ART), nada de Unity.

---

## 2. Arquitetura

```
Linux host (root)
└── waydroid_overlay (ImGui/GLFW)          ← build/waydroid_overlay
    ├── main.cpp                           — janelas Alvo/Memória/Scanner/Patches/ESP
    ├── modding.cpp                        — SHIM C++: abas ImGui + colagem da ABI C
    ├── rust/modding_core                  — NÚCLEO EM RUST: toda a lógica do modding
    │                                        (memória, scanners, patches, freeze,
    │                                        explorer TSV, error log, relatório, ESP)
    │                                        exposta via ABI C (mc_*)
    │   └── dependência: rust/ebperf       — scanner de instâncias/mailbox (Rust)
    ├── v25_port/                          — shared headers + menu do match hub
    │   ├── offset_registry.cpp            — carrega profiles/*.ini
    │   ├── feature_controller.cpp         — toggles de feature
    │   ├── runtime_bridge.cpp             — fala com o payload injetado (protocolo compartilhado)
    │   ├── runtime_protocol.hpp           — contrato host<->runtime (v29)
    │   └── menu.cpp                       — UI do match hub
    └── (libmodding_core.a embute ebperf + std UMA vez — não linkar libebperf.a junto)

Waydroid (LXC, PID namespace próprio)
└── processo do jogo (x86_64, uid app)
    └── libwaydroid_v25_runtime.so         — hooks Dobby, publica snapshot em shared block
```

Comunicação host↔runtime: bloco de memória compartilhada (`RuntimeSharedBlock`), com
snapshot de atores, câmera e capabilities (`HB_*`). O runtime só age quando **o próprio
jogo** aciona os hooks — nunca sonda por conta própria no lobby (regra anti-tela-preta).

O `modding_core` localiza o bloco compartilhado espelhando `RuntimeBridge::locate`
(regiões da runtime → anônimas adjacentes → fallback RW com orçamento) e lê o snapshot
por offsets medidos no C++ real (`Control=80 Snapshot=8776 Actor=136 Status=1352`,
`off_status=8888` — ver `rust/modding_core/src/report.rs`).

---

## 3. Estrutura do repositório

```
.
├── main.cpp                     Entrada do overlay; painéis e CLI (--find-pid, --inject-runtime, --self-test, --runtime-report)
├── modding.cpp / modding.hpp    Abas de modding (ver seção 9 sobre o estado vazio)
├── CMakeLists.txt               Build do overlay + integração do crate Rust
├── build.sh / run.sh            Configure+build / executar
├── android_runtime/
│   └── v25_runtime.cpp          Payload injetado (hooks, ESP, hitbox, match hub, FPS)
├── v25_port/                    Headers e menu compartilhados host↔runtime
├── rust/
│   ├── modding_core/            — NÚCLEO DO MODDING EM RUST (ABI C mc_*)
│   └── ebperf/                  — scanner de instâncias/mailbox (path dep)
├── profiles/                    Offsets por build (INI)
├── tools/                       Build, injeção, validação, engine patches (v11→v26)
├── tests/                       38 testes/simulações (C++, Python, shell)
├── docs/                        Relatórios RE, disassembly, hashes e logs de validação (V5→V26)
├── reports/                     Análises V26→V29 + workspaces por alvo
│   ├── CHANNEL_V27/28/29.md     Canal entre agentes de código e análise
│   ├── estilobr/                Recon do Estilo BR (scripts, dumps, APKs)
│   └── drs/                     Recon do Drag Racing (jadx, frida, scripts bypass)
├── engine_patches/              Libs originais e patcheadas (Critical Ops 6000.3.13f1)
├── patches/                     Patches do Il2CppDumper (dlsym fallback, internal output)
├── third_party/imgui/           Dear ImGui vendored
└── lib/                         Amostra estática IL2CPP Critical Ops 6000.3.13f1 (dump toolkit)
```

---

## 4. Build

Dependências do host: `cmake>=3.20`, `g++` (C++17), `glfw`, `OpenGL`, `X11`,
`OpenSSL`, `lua5.4`, `capstone`, `pkg-config`, e opcionalmente `cargo` (Rust, para o
`ebperf` — sem ele o build continua com fallback C++).

```bash
./build.sh                 # cmake -S . -B build -DCMAKE_BUILD_TYPE=Release + build
./run.sh                   # executa build/waydroid_overlay (requer root p/ /proc/*/mem)
cmake --build build        # rebuild incremental
```

Binário: `build/waydroid_overlay`.

### Payload Android (runtime injetável)

```bash
# a partir da raiz do projeto
cmake --build build                                  # overlay primeiro
BUILD_DUMPER=0 ABIS=x86_64 ANDROID_API=33 \
ANDROID_NDK_HOME=/home/gullin/Android/Sdk/ndk/26.1.10909125 \
  tools/build_android_payloads.sh                    # libwaydroid_v25_runtime.so
python3 tools/verify_offsets_6000_3_29.py            # espera OFFSETS_6000_3_29=PASS
tools/package_dist.sh                                # dist em /home/gullin/cops/dist
```

Artefatos finais: `/home/gullin/cops/dist/bin/waydroid_overlay` e
`/home/gullin/cops/dist/payloads/x86_64/libwaydroid_v25_runtime.so` (+ `AndKittyInjector`).

### Injeção

Via aba do overlay (**Injetar Runtime**) ou CLI:

```bash
sudo build/waydroid_overlay --find-pid com.criticalforceentertainment.criticalops
sudo build/waydroid_overlay --inject-runtime com.criticalforceentertainment.criticalops
```

Regras: o overlay precisa de root (`/proc/<pid>/mem`); o log de injeção imprime o PID
**do container** — re-resolva o PID do host depois (`find_injected_host_pid_by_package`).

---

## 5. Modos de CLI (verificação headless)

| Modo | Função |
|---|---|
| `--find-pid <pkg>` | Resolve o melhor PID host para o package (mesmo caminho do callback de anexar) |
| `--inject-runtime <pkg>` | Roda a injeção e re-resolve o PID host (mesmo caminho do callback de injetar) |
| `--self-test` | Auto-teste interno do `Modding` (relatório em texto) |
| `--runtime-report <pid>` | Relatório do runtime Unity ativo no PID |

---

## 6. Alvos e workflows por jogo

### 6.1 Critical Ops (Unity 6000.3.29f1 x86_64) — alvo principal

- libil2cpp SHA256 `ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab`
  (Unity `6000.3.29f1 (96d2fe17529c)`). **Não reutilizar RVA da 6000.3.13f1.**
- Perfil: `profiles/criticalops-x86_64-unity6000.3.29f1.ini` (get_actors `0x1B44E30`,
  get_current `0x1B56016`, player data `0x1B5313E`, team/state, Transform `0x2BD059A`,
  câmera/W2S, hitbox raycast `0x1A5D102`, etc.).
- Features: ESP (caixas, time, nome, vida), hitbox multiplier, 90 FPS,
  **Match Hub** (Partidas: Jogar/Party/Comunidade/Diagnóstico) via `StartMatchmaking`
  confirmado LIVE (`0x16FBF92`, token `0x0600512D` — build 6000.3.13f1).
- Regras duras do runtime (resumo; detalhe em `AGENTS.md` e `reports/`):
  - nunca chamar getter de team nem `get_current_player_data` dentro do hook (NRE);
  - snapshot nunca depende de contexto do jogador local; varredura completa a cada 3 s;
  - não descartar ator por "morto" ou caixa pequena — marcar e desenhar;
  - `vSyncCount=0` só durante partida; restaurar no frame em que o roster esvazia;
  - nada de sonda própria no lobby (roster>0 é o gatilho de sessão).

### 6.2 Estilo BR (Unity 6000.4.10f1 arm64-v8a via houdini)

- Metadata 100% cifrado (magic `0xFAB11BAF` ausente em disco e memória), strings em
  formato `namespace|Classe`; `libil2cpp.so` sem símbolos `il2cpp_*` (thunk table).
- PairIP removido via patch smali (`LicenseClient.checkLicense → return-void`), splits
  reassinados com `uber-apk-signer` e instalados via `cmd package install-create/write/commit`.
- Explorer IL2CPP por estruturas vivas (sem exports): layout do `Il2CppClass` confirmado
  (name +0x10, fields +0x80, self-ptr +0x78; FieldInfo stride 32, terminador `parent==klass`).
- Pipeline: `reports/estilobr/probe_roxforge.py` → `dump_full2.py` → `roxforge_dump.tsv`
  (1.890 métodos + 539 properties) → aba **Estilo BR** do overlay carrega o dump.
- Bridge de chamadas: mailbox magic `0xEB5BB001` em `libebbridge.so`, escaneada pelo
  `ebperf` (`eb_find_mailbox`); chamadas nativas nunca gated em instância selecionada.

### 6.3 Drag Racing: Streets (libGDX + ART)

- Engine Java: lógica em `classes*.dex` (4 DEX), libs nativas só `libgdx*.so`.
- `frida-server` não funciona nesta build — usar `frida-inject` 16.7.19 (`-e -p <pid> -s script.js`).
- Nomes reais do DEX (jadx renomeia): tabela completa em `reports/DRS_MODDING_LOG.md`.
- Restrição mapeada: deny-all `xy1.a(enum)→false`; UI `bL0$c.D()`; servidor envia
  `GameException errorMessage="USER_RESTRICTION"`. Scripts em `reports/drs/bypass*.js`.

---

## 7. Documentação e relatórios (catálogo)

### Raiz
| Arquivo | Conteúdo |
|---|---|
| `README_V20..V26.md` | Notas de release de cada versão do engine patch / match hub |
| `AGENTS.md` | Mapa de offsets confirmados e regras do runtime (V26+) |

### `reports/` — análise V26→V29 e workspaces
| Arquivo | Conteúdo |
|---|---|
| `BRIEF_RE_V26.md` | Brief completo do alvo Critical Ops 6000.3.29f1 (paths, RVAs, restrições) |
| `STATIC_RE_MAP_V26/28.md` | Mapa de RE estático por versão |
| `RUNTIME_ANALYSIS_V26/28.md` | Análise do runtime |
| `ANALYSIS_V27_LOCAL_ACTOR.md` | Ator local, roster, posições |
| `FIX_V27_LIFECYCLE.md` | Correções de ciclo de vida (tela preta, vSync) |
| `CHANNEL_V27/28/29.md` | Canal de coordenação entre agentes (anexar no fim) |
| `STATIC_SPREAD_RECOIL_V29.md` / `RUNTIME_SPREAD_RECOIL_V29.md` | Spread/recoil (V29, em aberto) |
| `ESTILOBR_IL2CPP.md` | Estilo BR: build endurecido, explorer, pipeline Roxforge |
| `ESTILOBR_PAIRIP_LOG.md` | Remoção PairIP + reassinatura |
| `DRS_MODDING_LOG.md` | Drag Racing: DEX, restrições, bypass passo a passo |
| `probe_runtime.sh` | Sonda de runtime (host) |

### `docs/` — histórico V5→V26
~150 arquivos organizados por prefixo:
- `DISASM*/DISASSEMBLY_*` — disassembly por área (hitbox, postmatch, FPS90, match manager…)
- `CHANGES_*`, `PATCH_MANIFEST_*`, `IL2CPP_BYTE_DIFF_*` — diffs e manifests dos engine patches
- `*_RE_*.md`, `*_SOLUTION_*.md` — relatórios de engenharia reversa (Erro 8720, header,
  blackscreens, FormatException, hitbox native scale, shot ray, match hub…)
- `SOURCE_SHA256_*`, `ENGINE_PATCH_SHA256_*`, `DOWNLOAD_SHA256_*`, `*_SUMS.txt` — integridade
- `VALIDATION_*.log` — logs de validação de cada versão
- `MATCH_HUB_RE_V26.md`, `MATCH_HUB_BINDINGS_V26.md`, `OFFSETS_V26_UNITY6000_3_29.md` — V26

### `lib/` — dump toolkit estático (6000.3.13f1)
Pipeline offline que normaliza o metadata protegido para v31 e gera `dump.cs`
(19.415 tipos, 670k linhas). Entrada: `./tools/generate_dump.sh` dentro de `lib/`.
Hashes e limitações em `lib/README.md` e `lib/readme_bypass.md`.

---

## 8. Testes e validação

`tests/` — 38 itens: unit tests C++ (`esp_policy_test`, `hitbox_math_test`,
`error8720_logic_test`), simulações Python (fps90 gate, format fallback, header prethrow)
e simulações de fluxo de injeção por versão (`injection_flow_sim_v6..v26.sh`).

Validação por versão (exemplos):

```bash
./tools/run_v25_validation.sh
./tools/run_v26_validation.sh
python3 tools/verify_offsets_6000_3_29.py     # OFFSETS_6000_3_29=PASS esperado
python3 tools/verify_engine_patch_v25.py
```

---

## 9. `modding.cpp` — regenerado com núcleo em Rust

O `modding.cpp` original (~3.500 linhas C++) foi perdido do disco em 2026-12-09 17:52
(0 bytes; base antiga de 2026-08-17 no `stable-match-hub-v26.zip`). Em vez de restaurar
o código antigo, o modding foi **reescrito em Rust**:

- **`rust/modding_core/`** — núcleo com toda a lógica, módulos:
  `procio` (maps/mem, cache de fd, scan genérico), `scanner` (UTF-8/UTF-16, padrão IDA
  com `??`, hex dump), `patches` (aplicar com backup, restaurar antes de trocar),
  `freeze` (worker em background reescrevendo valores), `explorer` (TSV Roxforge:
  14.588 classes, F/M/P por classe), `report` (localiza o bloco V25X, lê snapshot ESP,
  relatório textual do runtime), `state` (anexo, error log, fila de logs da UI),
  `ffi` (ABI C `mc_*`, sem panics atravessando a fronteira).
- **`modding.cpp`** — shim C++ fino (~700 linhas): abas ImGui (Alvo, Editor, Scanner,
  Patches, IL2CPP Explorer, ESP), templates NOP/RET/ret0/ret1, congelar/descongelar,
  reanexar/injetar assíncronos, ESP no modo overlay (F10) desenhando do snapshot real.
- **`ebperf`** agora é `crate-type = ["rlib", "staticlib"]` e é **path dependency** do
  `modding_core` — a std é embutida uma única vez (linkar as duas staticlibs duplica
  `rust_eh_personality`/`EMPTY_PANIC`).

Verificação executada (`./build/waydroid_overlay --modding-self-test`):

```text
read_mem proprio processo: OK
patch apply/restore: OK
scan_pattern com wildcards: OK
padrao invalido reportado: OK
explorer TSV: 14588 classes
explorer classes: OK (14588 no filtro vazio)
explorer members: OK
RESULTADO: PASS
```

Armadilha registrada: abrir `/proc/<pid>/mem` com `File::open` (read-only) e
`try_clone` faz toda escrita falhar com **EBADF** — o cache de fd do `procio` abre
com `OpenOptions::read(true).write(true)` e só cai para leitura se rw falhar.

Limitações conhecidas desta regeneração: sem o histórico de abas completo do arquivo
original (typed scanner por tipo editável, xrefs, pointer scan e a aba DRS do
`draw_estilo_br` voltam como incrementos sobre o shim atual — os contratos
`modding.hpp` e a ABI `mc_*` já suportam).

---

## 10. Regras de operação (resumo duro)

1. Rodar o overlay como **root** (sudo) — `/proc/<pid>/mem` exige privilégio.
2. Host PID ≠ container PID: re-resolver sempre pelo package no host.
3. Nunca hookar getter para devolver valor que não é seu (NPE/SIGKILL dentro do engine).
4. Nunca bloquear o render loop da GUI: varreduras pesadas no `ebperf`/`std::async` com poll por frame.
5. Metadata protegido: indexar por stride + row count (confirmar `size % count == 0`), nunca pela ordem desktop.
6. Todo offset reportado precisa de evidência reproduzível (bytes, RVA, call site).
7. `libunity.so` permanece byte-idêntica ao baseline salvo evidência de defeito nela.
8. UI e mensagens em **português**.

---

## 11. Licença e autorização

Projeto privado de pesquisa. O uso contra aplicativos de terceiros exige autorização
expressa do detentor dos direitos. Sem garantia, sem suporte para uso em contas/servidores
de produção.
