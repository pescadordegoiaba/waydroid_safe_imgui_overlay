# Waydroid Safe ImGui Overlay

Overlay externo em C++ para Linux/Waydroid usando Dear ImGui, GLFW, OpenGL3 e X11.

O projeto cria uma janela flutuante para pesquisa, leitura e depuração de memória de processos Android executando via Waydroid no host Linux. A interface foi pensada para estudos autorizados de engenharia reversa, debugging, análise de apps próprios e experimentos locais.

> Use somente em processos, apps e ambientes onde voce tem autorizacao. Leitura, escrita e dump de memoria de terceiros pode violar termos de uso, leis locais e privacidade.

## Recursos

- Overlay desktop com Dear ImGui, GLFW e OpenGL3.
- Janela adaptavel para X11/XWayland.
- Deteccao simples do estado do Waydroid.
- Busca de PID host por package name.
- Leitura de `/proc/<pid>/maps` e `/proc/<pid>/mem`.
- Scanner de memoria para `int32`, padroes hexadecimais e strings.
- Scanner tipado para `bool`, inteiros de 8/16/32/64 bits, `float`, `double` e ponteiros.
- Busca seguinte por valor igual, diferente, alterado, inalterado, maior ou menor.
- Editor tipado e freeze em thread dedicada, reaplicado a cada 80 ms.
- Patches por endereco absoluto ou `modulo + offset`, sempre com backup e restauracao.
- Templates NOP/RET/`return false`/`return true` para x86_64, ARM64 e ARM32;
  retornos tipados completos em x86_64/ARM64 e inteiros em ARM32.
- Perfis locais de patches e resolucao novamente do modulo ao ativar, para respeitar ASLR.
- Lista consolidada dos modulos carregados e disassembler Capstone x86_64/ARM64/ARM32.
- Busca IL2CPP por nome em `dump.cs`, incluindo classes, metodos, campos, wildcards e envio de offsets para o patcher.
- Executor Lua 5.4 com API externa de scan, refine, read/write, module, patch/restore e freeze.
- Range scan para limitar a busca a regioes especificas.
- Editor de valor `int32` para enderecos selecionados.
- Pointer scan e busca de xrefs por endereco.
- Hex dump de regioes de memoria.
- Deteccao de `libil2cpp.so` e tentativa de localizar/dumpar metadata IL2CPP em apps autorizados.
- Subtab `Critical ops Dump` com perfil x86_64 fixo: valida os SHA-256 e a cadeia
  `libunity -> call [rax] -> il2cpp_init`, localiza o metadata descriptografado
  e extrai `global-metadata.dat` mais um ELF reconstruido de `libil2cpp.so`.
- Integracao com o `feng-xingzhe-cn/IL2CPP-Dumper` para dump dentro do processo Android.
- Compilacao Android de `libil2cpp_dumper.so` e `AndKittyInjector` para `x86_64` e `arm64-v8a`.
- Dois botoes de injecao: `Injetar lib x86_64` e `Injetar lib armv8a`.
- Coleta automatica de `dump.cs`, logcat, status e log de injecao em `/home/gullin/cops/`.
- Logs internos da sessao.

## Requisitos

- Linux com X11 ou XWayland.
- Waydroid instalado e em execucao para uso com apps Android.
- CMake 3.20 ou superior.
- Compilador C++17.
- GLFW, OpenGL, Mesa, X11, Lua 5.4, Capstone e OpenSSL.
- Permissao suficiente para acessar `/proc/<pid>/mem` do processo alvo. Em muitos sistemas isso exige executar como root.
- Android NDK, Ninja e Git para compilar os payloads Android.
- ADB com acesso root ou uma sessao Waydroid ativa com o overlay executado como root.

## Instalar dependencias no Arch/Manjaro

```bash
sudo pacman -S --needed base-devel cmake glfw-x11 mesa libx11 lua54 capstone openssl
```

Instale o Android NDK pelo Android SDK. O script procura primeiro
`ANDROID_NDK_HOME`/`NDK_HOME` e tambem reconhece o SDK em
`/home/gullin/Android/Sdk`.

## Compilar

```bash
./build.sh
```

O binario sera gerado em:

```bash
build/waydroid_overlay
```

### Compilar os payloads Android

```bash
./tools/build_android_payloads.sh
```

O script baixa checkouts pinados do IL2CPP-Dumper e do AndKittyInjector dentro
de `build/android/sources/`, compila apenas `arm64-v8a` e `x86_64` e instala os
resultados em:

```text
/home/gullin/cops/payloads/
├── arm64-v8a/
│   ├── AndKittyInjector
│   └── libil2cpp_dumper.so
├── x86_64/
│   ├── AndKittyInjector
│   └── libil2cpp_dumper.so
└── manifest.txt
```

Os botoes tambem executam essa compilacao automaticamente quando o payload
selecionado ainda nao existe.

### Fallback estático e offline para Critical Ops

O diretório [`lib/`](lib/) contém a amostra x86-64 validada e um pipeline
independente para reconstruir `dump.cs` sem injetar código no processo. Esse
fluxo complementa a subtab `Critical ops Dump`: o overlay extrai os artefatos
da memória já inicializada, enquanto o toolkit estático normaliza o metadata
compactado e inicializa manualmente o ELF pelos registros recuperados.

```bash
cd lib
./tools/generate_dump.sh
```

O resultado atual está em `lib/out/il2cpp/dump.cs`, com 19.415 definições de
tipo. Os binários originais, metadata protegido, metadata v31 normalizado,
runner .NET e saídas reproduzidas estão incluídos no repositório privado.
Consulte [`lib/README.md`](lib/README.md) para uso e hashes e
[`lib/readme_bypass.md`](lib/readme_bypass.md) para a análise técnica completa
da proteção.

## Executar

```bash
./run.sh
```

Se o acesso a `/proc/<pid>/mem` falhar por permissao:

```bash
sudo ./build/waydroid_overlay
```

## Fluxo basico

1. Inicie o Waydroid e abra o app alvo.
2. Execute o overlay.
3. Na aba `Alvo`, informe o package name do app.
4. Clique em `Anexar PID`.
5. Use a aba `Modding` para scan, freeze, patches, busca por nome, Lua ou a
   subtab `Critical ops Dump`.
6. Para gerar `dump.cs`, abra `IL2CPP Dumper`, informe o package e escolha o ABI.
7. Consulte a aba `Logs` e o diretorio de sessao criado em `/home/gullin/cops/`.

## Funcoes de modding portadas

A aba `Modding` concentra a parte do Libtool que pode operar de forma externa
no host Linux:

- `Typed Scanner`: primeira busca, filtros sucessivos, ranges, alinhamento,
  escrita e criacao de freeze para 12 tipos de valor.
- `Freeze`: liga, desliga ou remove escritas periodicas. Todos os freezes sao
  descartados ao trocar de PID.
- `Patches`: aceita endereco absoluto ou `libil2cpp.so + offset`, cria backup
  antes da primeira escrita e restaura ao desligar, excluir, trocar de PID ou
  fechar normalmente o overlay. Os perfis ficam em `modding_profiles/`.
- `Modulos`: mostra base, fim, permissoes e caminho dos ELF mapeados.
- `Disassembler`: usa Capstone e permite escolher x86_64, ARM64 ou ARM32.
- `Critical ops Dump`: exige o package
  `com.criticalforceentertainment.criticalops` e o build x86_64 identificado
  pelos hashes registrados. O perfil confirma `il2cpp_init` em RVA
  `0x13481CA`, `Runtime::Init` em `0x13A022A`, `call [rax]` em
  `libunity + 0x80A1A1` e o slot em `libunity + 0x17BEC30`. Depois extrai da
  memoria ja inicializada `global-metadata.dat`, `libil2cpp-runtime.so` e
  `dump-info.txt` em uma nova pasta atomica no diretorio escolhido. A rotina
  nao chama `il2cpp_init` novamente e nao apresenta esses dois artefatos como
  se fossem um `dump.cs`.
- `IL2CPP By Name`: abre um `dump.cs` manualmente ou encontra o mais recente em
  `/home/gullin/cops/`, pesquisa classes/metodos/campos com `*` e `?` e envia o
  offset de um metodo diretamente para o patcher.
- `Unity Classes`: aplica o perfil x86_64 validado desse build, calcula as bases
  ASLR usando o load bias real dos ELF, verifica os SHA-256 de `libil2cpp.so` e
  `libunity.so`, confere `call [rax]` e o slot `libunity + 0x17BEC30`, e mostra
  classes `UnityEngine`/`System` em arvore de namespace. Metodos podem ser
  enviados diretamente ao patcher ou disassembler.
- `Lua`: oferece `mod.module`, `mod.read`, `mod.write`, `mod.scan`,
  `mod.refine`, `mod.results`, `mod.patch`, `mod.restore`, `mod.freeze` e
  `mod.unfreeze`.

O ModMenu original tambem contem codigo que depende de rodar dentro do processo
Android: invocacao direta de metodos IL2CPP, enumeracao de objetos gerenciados,
tracer/hook via Dobby/Frida e alteracao de campos por `Il2CppObject*`. Essas
rotinas nao podem ser chamadas com seguranca por um overlay externo usando
somente `/proc/<pid>/mem`. Alem disso, a propria documentacao daquela arvore
marca partes do Object Inspector, Enhanced Tracer e By Name como planejadas ou
parciais. Neste projeto, a alternativa externa implementada e verificavel e o
fluxo `dump.cs -> busca por nome -> modulo+offset -> patch reversivel`.

### Autoteste

O autoteste opera apenas na memoria do proprio processo e valida conversoes,
scanner/refine, escrita, freeze, templates, catalogo IL2CPP, parser do metadata,
trava de versao Critical Ops, Capstone e Lua:

```bash
./build/waydroid_overlay --modding-self-test
```

Para gerar um relatorio somente leitura do perfil Unity de um PID host:

```bash
sudo ./build/waydroid_overlay --unity-runtime PID_HOST
```

O explorador informa separadamente o estado da cadeia runtime e o estado do
catalogo. Bases/hashes podem estar corretos mesmo quando `dump.cs` esta vazio;
nesse caso, nenhuma classe e inventada ou exibida.

Tambem e possivel executar o fluxo sem a interface:

```bash
sudo ./tools/inject_il2cpp.sh com.exemplo.jogo x86_64
sudo ./tools/inject_il2cpp.sh com.exemplo.jogo arm64-v8a
```

Cada tentativa cria um diretorio separado:

```text
/home/gullin/cops/AAAAMMDD-HHMMSS-package-ABI/
├── dump.cs                       # quando o dumper conclui
├── injection.log
├── logcat-il2cpp-dumper.txt
└── status.txt
```

O fluxo usa injecao normal e visivel; ele nao ativa as opcoes de ocultacao do
AndKittyInjector.

Uma pequena adaptacao local faz o dumper gravar primeiro em
`/data/data/<package>/files/il2cpp-dump.cs`, onde o processo do app tem acesso.
Isso evita a restricao de scoped storage de Androids recentes; o orquestrador
entao copia o arquivo para o diretorio de sessao no host. Se o diretorio
interno nao puder ser resolvido, permanece o fallback upstream em
`/sdcard/Download/dump.cs`.

## Assinaturas IL2CPP

O integrador tenta primeiro resolver os exports IL2CPP com `dlsym`. Quando o
`libil2cpp.so` esta stripped, ele usa as assinaturas especificas da versao do
Unity. As assinaturas `arm64-v8a` fornecidas pelo upstream sao apenas um ponto
de partida e o registro `x86_64` vem vazio. Assim, os dois ABIs compilam e
funcionam diretamente quando os exports existem; em binarios stripped, gerar
`dump.cs` exige assinaturas compativeis com o alvo.

Para compilar com um `config.hpp` ajustado ao alvo:

```bash
IL2CPP_CONFIG_FILE=/caminho/para/config.hpp ./tools/build_android_payloads.sh
```

O logcat completo do dumper e salvo mesmo quando uma assinatura nao resolve.

## Observacoes sobre Wayland/KDE

Em Wayland puro, o compositor pode bloquear sobreposicao global, foco e comportamento always-on-top por seguranca. Em KDE/Manjaro, o caminho mais previsivel e usar `glfw-x11` com XWayland ou criar uma regra de janela para manter `Waydroid IL2CPP Overlay` acima das outras janelas.

## Estrutura

- `main.cpp`: codigo principal do overlay, UI e rotinas de leitura/scanner.
- `modding.cpp`/`modding.hpp`: backend externo e interface das funcoes portadas do ModMenu.
- `CMakeLists.txt`: configuracao de build e download do Dear ImGui via `FetchContent`.
- `build.sh`: gera o build Release com CMake.
- `run.sh`: executa o binario gerado.
- `tools/build_android_payloads.sh`: baixa dependencias pinadas e compila os dois ABIs Android.
- `tools/inject_il2cpp.sh`: envia, injeta, aguarda e coleta os resultados para `/home/gullin/cops/`.
- `patches/il2cpp-dumper-internal-output.patch`: adapta somente o destino do dump para armazenamento interno do app.
- `patches/il2cpp-dumper-dlsym-fallback.patch`: usa exports IL2CPP quando disponiveis antes do scanner de assinaturas.
- `lib/`: toolkit estático, binários da amostra, metadata protegido e `dump.cs` validado.
- `lib/README.md`: execução reproduzível, estrutura e hashes dos artefatos estáticos.
- `lib/readme_bypass.md`: formato da proteção, registros manuais e adaptações do Unity 6.

## Aviso

Este projeto nao inclui qualquer garantia de compatibilidade com apps especificos. O IL2CPP-Dumper e o AndKittyInjector sao projetos externos baixados nos commits registrados em `/home/gullin/cops/payloads/manifest.txt`. Use como base educacional e de pesquisa autorizada.
