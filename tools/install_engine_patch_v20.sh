#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PATCH="$ROOT/engine_patches/patched"
ORIG_IL2CPP='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
V19_IL2CPP='71b44ef3919186147705aa3f1ce2dcf72f1ff01d055bc5b32080723b2fb7f13f'
ORIG_UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
if [[ $# -ne 1 ]]; then echo "uso: $0 /caminho/que/contem/libil2cpp.so/libunity.so" >&2; exit 2; fi
T="$1"; [[ -f "$T/libil2cpp.so" && -f "$T/libunity.so" ]] || { echo "libs alvo nao encontradas" >&2; exit 3; }
sha(){ sha256sum "$1" | awk '{print $1}'; }
cur="$(sha "$T/libil2cpp.so")"
[[ "$cur" == "$ORIG_IL2CPP" || "$cur" == "$V19_IL2CPP" ]] || { echo "libil2cpp alvo nao e original/v19 da build 1.80.0.f3358" >&2; exit 4; }
[[ "$(sha "$T/libunity.so")" == "$ORIG_UNITY" ]] || { echo "libunity alvo nao e a build esperada" >&2; exit 5; }
ts="$(date +%Y%m%d-%H%M%S)"; mkdir -p "$T/backup-v20-$ts"
cp -a "$T/libil2cpp.so" "$T/libunity.so" "$T/backup-v20-$ts/"
cp -f "$PATCH/libil2cpp.so" "$T/libil2cpp.so"
cp -f "$PATCH/libunity.so" "$T/libunity.so"
echo "PASS: engine patch v20 instalado. backup=$T/backup-v20-$ts"
sha256sum "$T/libil2cpp.so" "$T/libunity.so"
