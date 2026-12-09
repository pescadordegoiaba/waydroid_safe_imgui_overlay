# Estilo BR — análise IL2CPP e aba do match_hub

Package: `com.rfentertainment.estilobr` (Estilo BR — Roxforge Games)
Engine: Unity **6000.4.10f1**, IL2CPP, **arm64-v8a** (roda no Waydroid x86_64 via `libhoudini`).
Splits: `base.apk`, `split_config.arm64_v8a.apk`, `split_UnityDataAssetPack.apk`.

## Situação real do build (verificada)

A premissa de que "não está criptografado" **não se confirma**. O build é endurecido:

1. **`global-metadata.dat` com formato próprio.**
   - Sem o magic `0xFAB11BAF` no arquivo **nem em qualquer ponto da memória do processo**
     (varredura vetorizada de todas as regiões legíveis: 0 ocorrências, inclusive no heap).
   - O jogo extrai o metadata para `Android/data/.../files/il2cpp/Metadata/global-metadata.dat`
     — arquivo idêntico ao do APK. Não existe cópia "clara" em formato padrão.
   - O blob de **strings sobrevive em claro**, porém em formato composto `namespace|Classe`
     (ex.: `Roxforge.Inventory|Item`). Não existe `Item` isolado nem `Roxforge.Inventory`
     como namespace separado.
2. **`libil2cpp.so` sem os símbolos `il2cpp_*`** (`readelf --dyn-syms` e `strings` → 0).
   Também não exporta `lua_*` (`libebr_luau.so` também stripped).
3. **Runtime com estrutura própria.** Em memória:
   - `Il2CppMetadataRegistration`/`Il2CppCodeRegistration` não existem no formato padrão.
   - Há **184.783 ponteiros** para o blob do metadata (o runtime referencia o arquivo direto),
     e o tipo é um registro custom com o nome **inline** e um hash.
   - Foi localizado o array de **228.841 ponteiros de método** (`0x40002b29bc60`, primeiro
     `0x400027d33254`) — é o grande "methodPointers" deste runtime.
   - Registros de tipo (ex.: `ItemCollection`): `fieldCount`=44, tabela em `+0x78`, nome inline.
     O layout da tabela de campos **não** é o `FieldInfo` padrão; ainda em decodificação.
4. **Mapeamento duplo (libhoudini)**: lib em `0x4000_23xx…` (traduzida) e `0x7fd6…` (nativa).

## Entregue agora

### Catálogo de tipos (nomes)
`reports/estilobr/metadata_names.txt` — **5.080 tipos** `namespace|Classe` extraídos do blob.
`reports/estilobr/metadata_names_interesse.txt` — **1.488 tipos** ligados a
itens/carros/inventário/customização (inclui `Roxforge.Inventory.*`, `Roxforge.Customization.*`,
`Roxforge.Vehicles.*`, `Roxforge.EstiloBR.*`, além de `PlayFab` de catálogo).

### Aba "Estilo BR" no overlay
Em `modding.cpp` (`draw_estilo_br`), registrada na barra como **Estilo BR**:
- anexa ao PID do package (aguarda aparecer; exige anexar na aba **Alvo**);
- lista todas as bases de `libil2cpp.so` (traduzida e nativa);
- editor por **instância + offset**: label, offset hex, tipo
  (`float/int32/bool/int64/double/uint8`), leitura ao vivo, **Ler**, **Escrever**, **Congelar**
  (via `FreezeManager`) e **Remover**;
- reaproveita Typed Scanner / Freeze / Patches para descobrir a instância em runtime.

## Ferramentas de RE construídas (em `reports/estilobr/`)
- `find_metadata_mem2.py`, `find_magic.py` — varredura do metadata/magic na memória.
- `scan_meta_ptrs.py` — 184k ponteiros para o blob (numpy).
- `find_methodptrs.py` — acha arrays de ponteiros de código (228.841 métodos).
- `decode_record.py`, `dump_fields.py`, `dump_ptr.py`, `dump_mem.py` — leitura de estruturas.
- `extract_names.py` — gera o catálogo de tipos a partir do blob.
- `enum_classes.py`, `probe_class_struct.py`, `find_class_by_name.py` — busca de classes.

## O que FALTA para "controle total de todas as propriedades"
Os **offsets de campo** dependem de decodificar a tabela custom do runtime (formato não-padrão).
O caminho é:
1. Decodificar o registro de tipo (nome em +0x20 aprox., `fieldCount` em +0x50, tabela em +0x78)
   e validar com uma classe simples (ex.: `Inventory.Item`).
2. Achar a tabela de campos real e o layout de `FieldInfo` próprio (nome + tipo + offset).
3. Gerar um `dump` (classe, campo, offset, RVA de método) e embutir na aba (ou no loader de
   catálogo do overlay, que já aceita `dump.cs`).

## O bloqueio final

Os **nomes de campos + offsets** e **nomes de métodos + RVAs** estão nas tabelas
criptografadas do metadata (região 0-8MB, entropia 8.0). Nenhuma tabela referencia os
offsets das strings em claro (testado: u32/u64 absoluto e relativo a múltiplas bases → 0 hits).
A decriptação acontece dentro do `il2cpp_init` do runtime customizado (que não expõe a API
padrão e roda como ARM64 traduzido pelo libhoudini — Frida não consegue chamar as funções).

Para completar o dump seria necessário reverter o algoritmo de decriptação do loader:
1. Identificar `il2cpp_init` entre os 179 thunks ofuscados (é a maior função do boot, faz mmap+decrypt).
2. Disassemblar (Ghidra/r2 em arm64) para extrair o algoritmo e a chave.
3. Decriptar as tabelas do `global-metadata.dat` → gerar dump.cs padrão com Il2CppDumper →
   alimentar a aba "IL2CPP By Name" do overlay automaticamente.

Trabalho de RE de vários dias. As 179 funções ofuscadas estão mapeadas em
`reports/estilobr/thunks_map.txt` (nome → RVA real) como ponto de partida.

## Referências
- `reports/ESTILOBR_PAIRIP_LOG.md` (remoção do PairIP, assinatura, instalação dos splits).
- `reports/estilobr/game/` (libs e metadata extraídos).
- `reports/estilobr/thunks_map.txt` — mapa dos 179 thunks da API.
- `reports/estilobr/typecache.txt`, `metadata_names.txt` — catálogos de tipos.
- `reports/estilobr/decode_thunks.py` — extrator de thunks (decodifica `b` ARM64 direto do ELF).

## Explorer Roxforge (2026-12-09)

Layout do Il2CppClass (v29+) CONFIRMADO na memoria do jogo (nao requer exports):
- name +0x10, namespace +0x18, parent +0x58, fields +0x80, klass self-ptr +0x78.
- FieldInfo stride 32: name +0x00, type +0x08, parent +0x10 (terminador exato: parent == classe), offset +0x18.
- Campos com offset < 0x18 sao estaticos.

Pipeline:
1. probe_roxforge.py <pid>  — varre regioes rw com numpy (assinatura self-ptr) e grava roxforge_records.txt
2. dump_full2.py <pid>      — segue fields, resolve tipos, grava roxforge_dump.tsv/.json
3. Aba Estilo BR > "Carregar dump de classes" — Explorer no overlay

Resultado: 497 classes Roxforge, 869 fields com offsets reais. Destaques:
- Inventory.Item: _price int32 @0x40, _stackLimit @0x3c, _stackable bool @0x38, _name/_description/_id string
- Vehicles.Engine: _throttle @0x60, _lambda @0x74, _realThrottle @0x64, RPM_TO_RAD_SEC STATIC @0x00
- Vehicles.Gearbox: _currentGear int32 @0x3c, _reverseRatio float @0x38
- Vehicles.Brakes: _minTorque/_maxTorque/_value/_outputTorque float

UI: filtro por categoria (Inventory/Vehicles/EstiloBR/Lua) e busca; painel duplo
classes|fields; "Adicionar" cria a linha na lista de Propriedades ja com offset e
tipo mapeados (float/int32/bool/int64/double/uint8; refs apenas informativos).
Editar: definir a instancia (hex) do objeto e usar Ler/Escrever/Congelar normalmente.

## Libtool_RE integrado (2026-12-09, criterios de aceitacao 6/6 PASS)

Novidades na aba Estilo BR (Explorer):
- Scanner de instancias: varre o heap do jogo (rw, chunk 8MB, exclude tabelas de
  usage via sanity do monitor) e lista objetos vivos da classe selecionada;
  clique preenche a instancia; leitura/gravacao inline por field.
- Edicao inline ao vivo: primitivos (float/int32/bool/int64/double/uint8) com
  Gravar; strings in-place (len@0x10, UTF16@0x14, so encolhe); refs/structs
  brutos; statics via static_fields (+0xB8 do Il2CppClass).
- Scanner C++ replica 1:1 o pipeline validado em Python.

Limitacoes conhecidas (build endurecido):
- Tipo de campo class/struct: aponta para type-records CUSTOM (regiao 0x7faced...)
  nao resolvivel sem reverter o layout — exibidos como kind17/kind18; kind17
  (struct/enum inline) editavel como int32 bruto.
- Strings crescem? Nao — in-place so encolhe (heap do jogo, sem alocacao).
- instancias de Item/Engine: aparecem quando o inventario carrega (menu nao tem).

Testes (reports/estilobr/acceptance.py, live_edit_test.py, --modding-self-test):
PASS T1 dump parse 497 classes / 327 fields editaveis
PASS T2 scanner instancias (Heartbeat: 182)
PASS T3 gravacao roundtrip (_lastUpdateTime int32 @+0x60)
PASS T4 string in-place (LuaAttachment._configuration, len 40)
PASS T5 statics resolviveis (38 classes)
PASS T6 jogo vivo sem FATAL (logcat 0, roundtrips sem alterar estado)
PASS roundtrip multi-classe: 42 instancias vivas (Luau/Lua/Vehicles) OK
PASS self-test C++ 11/11

## il2cpp_api direto no Explorer (2026-12-09, fase 2)

Layouts v31 confirmados no processo vivo:
- MethodInfo: code@0x00 (espaco traduzido houdini 0x4000...), name@0x18, klass@0x20
- PropertyInfo stride 40: parent@0x00, name@0x08, get MethodInfo*@0x10, set*@0x18
- class->image @+0x00 (Il2CppImage com nome .dll do assembly)
- s_GlobalMetadata @0x40002bab94f8 aponta blob DECRYPTED @0x7facece00000 (em memoria!)

Dump (dump_api.py, formato il2cpp_api):
C=classe (addr, ns, name, assembly) F=field M=metodo(code ptr) P=propriedade(get/set)
Resultado: 497 classes | 869 fields | 1890 metodos | 539 propriedades
Engine: 30 metodos, 17 props (get_GizmosColor @0x40002a0cbdb4, etc.)
Item: get_Sprite/get_Name/get_Description/get_Id/get_Stackable/get_StackLimit/get_Price/GetExtraInfo

Explorer (combo Visao): Fields (editavel inline) | Metodos (nome + code ptr +
Copiar RVA p/ clipboard) | Propriedades (get/set ptrs).
Tooltip de classe mostra assembly + contagens.

Nota (interacao com a API): os simbolos il2cpp_* foram renomeados pelo protetor
(241 thunks ofuscados, 0 exports nomeados; libunity nao linka libil2cpp). A
enumeracao usa os MESMOS objetos internos que a API opera (domain->assembly->
image->class->fields/methods/properties) com entrada alternativa class->image
(a il2cpp_domain_get e um 'ldr global; ret' cujo global ainda nao localizamos
no .bss). Edicao de valores e leitura/escrita de strings/estaticos feitas com a
mesma semantica de il2cpp_field_get_value/il2cpp_field_set_value.
Proximo passo para chamadas in-process: bridge no runtime injetado + mailbox
(Houdini ja provou executar codigo ARM64 traduzido: method ptrs 0x4000...).

## BRIDGE NATIVA il2cpp_api (2026-12-09) — INTERACAO IN-PROCESS FUNCIONAL

Arquitetura (apos 3 descobertas de bloqueio):
1. System.load(path) de lib arm64 a partir do runtime x86 injetado CRASHA o
   houdini (pc=0, lr=0, SIGKILL) — independentemente do conteudo da lib.
2. Caminho que funciona: bridge EMBEDADA NO APK (lib/arm64-v8a/) carregada via
   System.loadLibrary no UnityPlayerActivity.onCreate (smali patchado com try/
   catch + logs EBBRIDGE). O jogo carrega as proprias libs arm64 assim.
3. Causa raiz do primeiro fracasso do loadLibrary: NDK STL dinamico
   (libc++_shared.so ausente no namespace). Fix: -static-libstdc++.

Bridge (reports/estilobr/bridge/ebbridge.cpp, arm64-v8a, api 33, -static-libstdc++):
- EbMailbox (72 bytes, magic EB5BB001 v1) em .data; poll thread 1ms;
- ret kinds: void/i32/i64/f32/f64/ptr; 4 regs de args (instance + 3);
- mesma .so empacotada no split arm64 e em /home/gullin/cops/payloads/arm64-v8a/.

Explorer (match_hub): descoberta da mailbox por magic scan nas maps; Chamar em
Metodos (heuristica: get_Is*/get_Has* -> bool; outros i64) e Chamar get em
Propriedades (ptr -> le string il2cpp se aplicavel). Requer instancia
selecionada (o mesmo scanner de instancias alimenta).

Testes (mailbox_test.py / mailbox_call2.py, host -> /proc/pid/mem -> jogo):
PASS T-MB1 ping mailbox (seq roundtrip, method_ptr=0 -> EB_ERR_NO_FN)
PASS Heartbeat.get_UserLoginToken (15 instancias, ptr ret, status 0, jogo vivo)
PASS ObjectInventory.get_Instances (3 instancias)
PASS VehicleSetup.get_Index (4 instancias, i32=0)
PASS 3x repeticao Heartbeat sem FATAL no logcat
PASS self-test overlay 27/27 apos integracao

Limitacoes: getters sem alocacao de GC (sem il2cpp_thread_attach — ptr nao
resolvido); metodos com >4 args exigem extensao da mailbox; chamadas com efeito
colateral podem quebrar o jogo (mesmo risco de qualquer modding runtime).

## Explorer v2 estilo Libtool_RE + Rust ebperf (2026-12-09)

Layout (paleta REIMGUI do Libtool_RE, rotina 0x7a9b28):
- Cabecalho: titulo + chips (PID / bridge OK / contagens) + Reanexar/Injetar/Recarregar
- Corpo: coluna esquerda = busca + chips de categoria + lista de classes
  (ImGuiListClipper, cap 250 renderizados como no Libtool); coluna direita =
  card da classe + TabBar Overview/Fields/Metodos/Propriedades
- Props manuais e bases mapeadas recolhidos em CollapsingHeader

Performance (modo "partes lentas em Rust"):
- rust/ebperf (staticlib std-only): scan de instancias paralelo por regiao
  (scoped threads), find_mailbox magic-scan, eb_read_batch
- Bench (Heartbeat, 2GB rw): Rust 1077ms vs C++ 1600ms = 1.50x
- Cache de fd de /proc/pid/mem no C++ (era open/close por chamada:
  ~3600 syscalls/s nas leituras ao vivo)
- Chamada nativa da mailbox agora async (future + poll) — GUI nao trava
- Leitura ao vivo dos fields com throttle 10 Hz + cache entre frames
- CMake: cargo build automatico; sem cargo -> fallback C++ intacto

## Explorer v3: instancias com identidade + feedback inline + console (2026-12-09)

Correcoes das quebras do v2:
- PopStyleColor(26->25): stack de cores corrompia a cada frame e o ImGui
  abortava a renderizacao das listas (nenhum campo/classe aparecia)
- dump carrega automaticamente na primeira abertura da aba

Funcionalidades novas:
- Instancias com IDENTIDADE: le o primeiro campo string da classe e mostra no
  card (ex.: "[3] Item_2H_Sword_Epic @ 7f5x.."); scan poll movido para fora
  das tabs (funciona com qualquer aba ativa)
- Fields: feedback inline verde/vermelho apos Gravar/Salvar ("OK 100" /
  "ERRO: valor invalido"); input NAO apaga apos gravar; cache atualiza
- TODOS os tipos escalares editaveis: bool/int/float/double/string + refs
  agora editaveis como ponteiro hex (8 bytes)
- Metodos: Chamar SEMPRE habilitado (sem instancia = chamada estatica, args
  extras via campo "args extras (hex, ate 3)"); output INLINE "= resultado"
  ao lado de cada metodo
- Propriedades: Chamar get sempre habilitado + output inline
- Console: painel fixo no rodape do painel direito com as ultimas 8 saidas
  (retorno de chamadas, gravacoes, scans) — o retorno nao se perde mais
