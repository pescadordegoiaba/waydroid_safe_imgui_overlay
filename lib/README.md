# Critical Ops IL2CPP Static Dump Toolkit

Ferramentas e artefatos para reconstruir `dump.cs` offline a partir de uma build
x86-64 protegida do Critical Ops em Unity `6000.3.13f1`. Este diretório é o
fallback estático do fluxo runtime disponível no overlay: ele não injeta código,
não altera o APK e não modifica os binários de entrada.

## Resultado validado

O pipeline converte o metadata compactado para um layout IL2CPP v31 compatível,
inicializa manualmente o `libil2cpp.so` pelos registros recuperados e gera:

```text
out/metadata/global-metadata-v31.dat
out/il2cpp/dump.cs
```

O `dump.cs` atual possui 19.415 definições de tipo, 670.045 linhas e nenhum
marcador de exceção produzido pelo decompilador.

## Uso

Execute a partir deste diretório:

```bash
./tools/generate_dump.sh
```

Para selecionar outro runtime .NET:

```bash
COPS_DOTNET=/caminho/para/dotnet ./tools/generate_dump.sh
```

O script normaliza o metadata, compila o runner e fornece os endereços desta
build ao parser ELF64:

- `CodeRegistration`: `0x2d76390`
- `MetadataRegistration`: `0x2e04760`

Consulte [`readme_bypass.md`](readme_bypass.md) para a explicação do cabeçalho
protegido, tabelas compactadas, adaptações do Unity 6 e limitações por versão.

## Estrutura

- `libil2cpp.so` e `libunity.so`: binários x86-64 originais da amostra.
- `base/assets/bin/Data/Managed/Metadata/global-metadata.dat`: metadata original.
- `tools/normalize_metadata.py`: reconstrói o metadata canônico v31.
- `tools/Il2CppDumpRunner/`: runner .NET com inicialização manual do ELF.
- `tools/generate_dump.sh`: entrada reproduzível do pipeline.
- `out/metadata/`: metadata intermediário e normalizado.
- `out/il2cpp/dump.cs`: catálogo C# final.

## Integridade dos artefatos

```text
libunity.so                       8a370d995bb3958ea4b424c67f0d73633b579b29ba048494222531dc7fc66508
libil2cpp.so                      150d0acfcbde1fc6cfea130f0fb9d8d2a508175abb4c5b9d1740d2b0b1e84f18
global-metadata.dat original      4eb47983738ed59d56967bb96a9a9a027c5933dbb1e635cb959d35372d0e4d1c
global-metadata-v31.dat           c4e6bba561b520803aca30e55c40254e1c334ebe74a738f2dea780893487ccf0
dump.cs                           5434403caa5cda2a08d38de3d49c7659238e575dbeb884fc2dfae84b1139ba3a
```

## Limitações

Os endereços, larguras de índices, ordem das tabelas e marcador `-30` são
específicos desta build. Atualizações do jogo exigem nova validação. Use estes
artefatos somente em pesquisa autorizada e não trate o fluxo como um bypass de
anti-cheat: ele é um adaptador offline de formato para ferramentas de análise.
