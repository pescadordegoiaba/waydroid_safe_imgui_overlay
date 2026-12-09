#!/usr/bin/env bash
# Rodar como root. Somente leitura: confirma que o processo mapeia a lib medida.
set -euo pipefail
PKG="com.criticalforceentertainment.criticalops"
OUT="/home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/live_maps.txt"
mkdir -p "$(dirname "$OUT")"

pid="$(for d in /proc/[0-9]*; do
  c="$(tr '\0' ' ' < "$d/cmdline" 2>/dev/null || true)"
  case "$c" in *"$PKG"*) echo "${d#/proc/}"; break;; esac
done)"

if [[ -z "${pid:-}" ]]; then
  echo "processo $PKG nao encontrado" | tee "$OUT"
  exit 1
fi

{
  echo "pid=$pid"
  echo "--- maps ---"
  grep -E 'libil2cpp\.so|libunity\.so|global-metadata' "/proc/$pid/maps" || true
  echo "--- hashes dos arquivos mapeados ---"
  grep -E 'libil2cpp\.so|libunity\.so' "/proc/$pid/maps" \
    | awk '{print $6}' | sort -u \
    | while read -r f; do sha256sum "$f" 2>/dev/null || true; done
} | tee "$OUT"
echo "gravado em $OUT"