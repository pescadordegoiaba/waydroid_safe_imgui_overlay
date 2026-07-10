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
- Range scan para limitar a busca a regioes especificas.
- Editor de valor `int32` para enderecos selecionados.
- Pointer scan e busca de xrefs por endereco.
- Hex dump de regioes de memoria.
- Deteccao de `libil2cpp.so` e tentativa de localizar/dumpar metadata IL2CPP em apps autorizados.
- Logs internos da sessao.

## Requisitos

- Linux com X11 ou XWayland.
- Waydroid instalado e em execucao para uso com apps Android.
- CMake 3.20 ou superior.
- Compilador C++17.
- GLFW, OpenGL, Mesa e X11.
- Permissao suficiente para acessar `/proc/<pid>/mem` do processo alvo. Em muitos sistemas isso exige executar como root.

## Instalar dependencias no Arch/Manjaro

```bash
sudo pacman -S --needed base-devel cmake glfw-x11 mesa libx11
```

## Compilar

```bash
./build.sh
```

O binario sera gerado em:

```bash
build/waydroid_overlay
```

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
5. Use as abas de scanner, editor, range scan, pointer scan, xref ou IL2CPP conforme a necessidade da analise.

## Observacoes sobre Wayland/KDE

Em Wayland puro, o compositor pode bloquear sobreposicao global, foco e comportamento always-on-top por seguranca. Em KDE/Manjaro, o caminho mais previsivel e usar `glfw-x11` com XWayland ou criar uma regra de janela para manter `Waydroid IL2CPP Overlay` acima das outras janelas.

## Estrutura

- `main.cpp`: codigo principal do overlay, UI e rotinas de leitura/scanner.
- `CMakeLists.txt`: configuracao de build e download do Dear ImGui via `FetchContent`.
- `build.sh`: gera o build Release com CMake.
- `run.sh`: executa o binario gerado.

## Aviso

Este projeto nao inclui qualquer garantia de compatibilidade com apps especificos. Use como base educacional e de pesquisa autorizada.
