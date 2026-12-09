#!/usr/bin/env bash
set -euo pipefail
if [[ $# -ne 2 ]]; then echo "uso: $0 /diretorio/alvo /diretorio/alvo/backup-v20-YYYY..." >&2; exit 2; fi
T="$1"; B="$2"; [[ -f "$B/libil2cpp.so" && -f "$B/libunity.so" ]] || { echo "backup invalido" >&2; exit 3; }
cp -f "$B/libil2cpp.so" "$T/libil2cpp.so"; cp -f "$B/libunity.so" "$T/libunity.so"
echo "PASS: restaurado"; sha256sum "$T/libil2cpp.so" "$T/libunity.so"
