# Engine Patch V20

V20 mantém o patch experimental do `Error 8720` da V19 e adiciona contenção do crash pós-partida `Failed to build header`.

A `libunity.so` permanece byte-idêntica porque a engenharia reversa não encontrou o erro nela.

Use `tools/install_engine_patch_v20.sh <diretorio-das-libs>` e mantenha o backup gerado.

Consulte `docs/POSTMATCH_HEADER_RE_V20.md` antes do teste.
