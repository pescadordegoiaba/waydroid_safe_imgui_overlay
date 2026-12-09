# Stable Engine Patch V21

Correção focada para `1.80.0.f3358`:

- mantém supressão do `Error 8720` da V19;
- remove o cleanup tardio da V20;
- suprime **antes do throw** o ramo `Failed to build header` em `O5E58190F6.OB10983347 @ 0x16099E3`;
- `libunity.so` permanece original/verificada.

Arquivos diretos:

- `libil2cpp-v21-fixed.so`
- `libunity-v21-verified.so`

Validação:

```bash
python3 tools/verify_engine_patch_v21.py
```

Instalação em uma pasta que já contenha as duas libs:

```bash
./tools/install_engine_patch_v21.sh /caminho/das/libs
```
