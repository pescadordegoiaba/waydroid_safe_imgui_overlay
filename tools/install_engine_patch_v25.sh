#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PATCH="$ROOT/engine_patches/patched"
ORIG='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
V19='71b44ef3919186147705aa3f1ce2dcf72f1ff01d055bc5b32080723b2fb7f13f'
V20='b020ab727a7971662f1896761160251aabb6cf0e2b5450291ccbf6029ea294ab'
V21='3a3faea66fce72840d4e5a02036a926108b9c169259802c6b584c72d0c7415ea'
V22='04903a73dfd6f8838a0134c85188d02e7cd5a822c73a92a336e8f042395d5b08'
V23='71eb3c7e2981ec874a6d3d12f50333b7071b25b4fa0ce6218afcce3eaf0fd701'
V24='d7966d2df4a1943c22f82a29338fc3a8445f517456060f9c9e3a75303b2353e8'
V25='d99b5be076840cdf9390a8aabc96e5a13bdc2d7d56cafb99028f88f48c14bace'
UNITY='54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d'
if [[ $# -ne 1 ]]; then echo "uso: $0 /diretorio/com/libil2cpp.so/libunity.so" >&2; exit 2; fi
T="$1"; [[ -f "$T/libil2cpp.so" && -f "$T/libunity.so" ]] || { echo "libs alvo nao encontradas" >&2; exit 3; }
sha(){ sha256sum "$1" | awk '{print $1}'; }
cur="$(sha "$T/libil2cpp.so")"
case "$cur" in "$ORIG"|"$V19"|"$V20"|"$V21"|"$V22"|"$V23"|"$V24"|"$V25") ;; *) echo "libil2cpp alvo nao pertence a build conhecida 1.80.0.f3358" >&2; exit 4;; esac
[[ "$(sha "$T/libunity.so")" == "$UNITY" ]] || { echo "libunity alvo nao e a build esperada" >&2; exit 5; }
ts="$(date +%Y%m%d-%H%M%S)"; B="$T/backup-v25-$ts"; mkdir -p "$B"
cp -a "$T/libil2cpp.so" "$T/libunity.so" "$B/"
cp -f "$PATCH/libil2cpp.so" "$T/libil2cpp.so"
cp -f "$PATCH/libunity.so" "$T/libunity.so"
[[ "$(sha "$T/libil2cpp.so")" == "$V25" ]] || { echo 'falha verificando libil2cpp instalada' >&2; exit 6; }
echo "PASS: engine patch V25 instalado. backup=$B"
sha256sum "$T/libil2cpp.so" "$T/libunity.so"
