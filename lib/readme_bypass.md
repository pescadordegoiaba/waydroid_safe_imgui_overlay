# Bypass da Proteção do IL2CPP e Metadata

## Visão geral

Este projeto implementa um bypass **estático e offline** para gerar `dump.cs` a partir do `libil2cpp.so` e do `global-metadata.dat` protegidos do Critical Ops. O sistema não modifica o APK, não injeta código no jogo e não desativa mecanismos de runtime ou anti-cheat. Ele adapta os arquivos para o formato esperado pelo Il2CppDumper e fornece manualmente os registros que a proteção ocultou.

A build analisada usa Unity `6000.3.13f1`, identificada na seção ELF `.note.unity` de `libunity.so`. Os artefatos originais permanecem somente leitura durante todo o processo.

```text
global-metadata.dat protegido
          │
          ▼
normalize_metadata.py ──► metadata v31 normalizado
                                  │
libil2cpp.so + registros manuais ─┤
                                  ▼
                         Il2CppDumpRunner
                                  │
                                  ▼
                         out/il2cpp/dump.cs
```

## Proteções encontradas

### Metadata compactado

O arquivo mantém o magic IL2CPP `0xFAB11BAF`, mas usa o marcador de versão `-30` em vez de uma versão convencional. O cabeçalho protegido tem `0x17C` bytes e armazena 31 triplas:

```text
(offset, tamanho_em_bytes, quantidade_de_elementos)
```

O metadata v31 normal usa um cabeçalho de `0x100` bytes com pares `(offset, tamanho)`. Além disso, as tabelas protegidas foram reordenadas e vários índices de 32 bits foram compactados para 16 bits. O valor `0xFFFF` representa o índice inválido `-1`.

As estruturas de métodos, tipos, eventos, campos, parâmetros, imagens, interfaces e genéricos também possuem tamanhos menores. Portanto, apenas trocar a versão do cabeçalho produz registros desalinhados e falhas como chaves duplicadas ou índices fora dos limites.

### Registros removidos dos símbolos

O `libil2cpp.so` é stripped e a descoberta automática não encontra `g_CodeRegistration` nem `g_MetadataRegistration`. A análise do inicializador nativo revelou os endereços virtuais desta build:

| Registro | Endereço |
| --- | ---: |
| `CodeRegistration` | `0x2d76390` |
| `MetadataRegistration` | `0x2e04760` |

Esses endereços são passados diretamente ao parser ELF64. O próprio parser aplica as relocações ELF antes de interpretar ponteiros, módulos de geração de código, tipos e offsets de campos.

## Etapa 1: normalização do metadata

O script [`tools/normalize_metadata.py`](tools/normalize_metadata.py) valida o magic, o marcador protegido e todos os limites das tabelas antes de produzir `out/metadata/global-metadata-v31.dat`.

As principais conversões são:

- reconstrução do cabeçalho canônico v31;
- reordenação das 31 tabelas para a ordem esperada pelo Il2CppDumper;
- expansão de índices compactados e preservação do sentinela `-1`;
- conversão dos limites de string literal em registros `(length, dataIndex)`;
- expansão de métodos de 30 para 36 bytes;
- expansão de tipos de 76 para 88 bytes;
- reconstrução de eventos, campos, parâmetros, imagens e pares de interface;
- adaptação dos containers genéricos do Unity 6 ao layout aceito pelo dumper.

O Unity 6 removeu o antigo `elementTypeIndex` da definição de tipo, mas a biblioteca usada pelo projeto ainda espera esse campo. O normalizador o restaura como `-1` e, para enums, recupera o tipo subjacente pelo campo correspondente.

O array `converters` no script é a fonte de verdade para o mapeamento entre as tabelas protegidas e a ordem canônica. Esse mapeamento foi validado cruzando `start + count` das definições de tipo com o número real de campos, métodos, interfaces, vtables e constraints.

## Etapa 2: inicialização manual do IL2CPP

O runner [`tools/Il2CppDumpRunner/Program.cs`](tools/Il2CppDumpRunner/Program.cs) abre o metadata normalizado e o ELF em streams graváveis, requisito do parser para aplicar relocações. Em vez da busca automática por símbolos, ele executa:

```text
Elf64.Init(0x2d76390, 0x2e04760)
```

Os tipos genéricos `VAR` e `MVAR` mudaram no Unity 6: o valor armazenado referencia um container genérico, enquanto o dumper legado interpreta o valor como índice direto do parâmetro. O runner percorre esses tipos e substitui o índice do container por `genericParameterStart`. Nesta amostra, 4.659 referências são remapeadas.

A proteção também contém um valor padrão propositalmente inválido. Antes da decompilação, o runner testa os valores de campos e parâmetros usando `TryGetDefaultValue`. Valores que lançam exceção são marcados como ausentes (`dataIndex = -1`), evitando que um único registro interrompa o restante da imagem. Nesta build, exatamente um valor é descartado; classes, campos e métodos continuam presentes.

## Execução

Execute a partir da raiz do projeto:

```bash
./tools/generate_dump.sh
```

O script:

1. normaliza o metadata protegido;
2. compila o runner .NET;
3. inicializa o ELF com os registros manuais;
4. gera `out/il2cpp/dump.cs`.

Para usar outro executável `dotnet`:

```bash
COPS_DOTNET=/caminho/para/dotnet ./tools/generate_dump.sh
```

Uma execução válida deve informar os dois registros, `Remapped Unity 6 generic types: 4659`, `Skipped invalid protected defaults: 1` e finalizar com `Done!`.

## Validação atual

O resultado validado contém 19.415 ocorrências de `TypeDefIndex`, exatamente a quantidade de definições presente no metadata:

```bash
rg -c 'TypeDefIndex:' out/il2cpp/dump.cs
rg -n 'System\..*Exception:|ERROR: Some errors' out/il2cpp/dump.cs
```

O segundo comando não deve produzir saída. Hashes da execução validada:

```text
global-metadata.dat original  4eb47983738ed59d56967bb96a9a9a027c5933dbb1e635cb959d35372d0e4d1c
libil2cpp.so original          150d0acfcbde1fc6cfea130f0fb9d8d2a508175abb4c5b9d1740d2b0b1e84f18
global-metadata-v31.dat        c4e6bba561b520803aca30e55c40254e1c334ebe74a738f2dea780893487ccf0
dump.cs                        5434403caa5cda2a08d38de3d49c7659238e575dbeb884fc2dfae84b1139ba3a
```

## Limitações e manutenção

Os endereços de registro, o marcador `-30`, os tamanhos e a ordem das tabelas são específicos desta build. Após uma atualização do jogo, não reutilize os endereços sem validar o ELF. Confirme primeiro a versão em `.note.unity`, os hashes, o cabeçalho do metadata e os limites semânticos das tabelas.

Se o parser voltar a informar `No symbol is detected`, os registros manuais podem ter mudado. Se ocorrerem erros durante `Initializing metadata`, revise o mapeamento ou as larguras dos índices. Nunca corrija essas falhas sobrescrevendo `libil2cpp.so` ou o metadata original; gere sempre novos artefatos em `out/`.
