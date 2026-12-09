#!/usr/bin/env bash
set -euo pipefail
package="${1:-com.criticalforceentertainment.criticalops}"
if ! command -v waydroid >/dev/null 2>&1; then echo 'ERRO: waydroid nao encontrado.' >&2; exit 1; fi
if [[ "$(id -u)" -ne 0 ]]; then echo 'ERRO: execute com sudo.' >&2; exit 1; fi
pid="$(waydroid shell -- pidof "$package" | tr -d '\r' | awk '{print $1}')"
[[ -n "$pid" ]] || { echo "ERRO: $package nao esta aberto." >&2; exit 1; }
echo "package=$package android_pid=$pid"
echo '--- mapping runtime ---'
waydroid shell -- sh -c "grep -F libwaydroid_v25_runtime.so /proc/$pid/maps 2>/dev/null | head -n 8" || true
echo '--- ultimos logs runtime ---'
logs="$(waydroid shell -- sh -c "logcat -d -s V25_X86_RUNTIME:I '*:S' 2>/dev/null | tail -n 100" | tr -d '\r' || true)"
printf '%s\n' "$logs"
echo '--- diagnostico rapido ---'
if ! grep -Eqi "installed pid=$pid .*hooks=0x0*1ff\b" <<<"$logs"; then
  echo 'FAIL hooks: esperado runtime v17 verbose com hooks=0x1FF.'
fi
telemetry="$(grep 'telemetry flags=' <<<"$logs" | tail -n 1 || true)"
if [[ -z "$telemetry" ]]; then
  echo 'SEM TELEMETRIA: LateUpdate pode nao estar executando ou o payload v17 ainda nao esta carregado.'
  exit 0
fi
printf 'latest: %s\n' "$telemetry"
flags="$(sed -n 's/.*flags=\(0x[0-9a-fA-F]*\).*/\1/p' <<<"$telemetry")"
mgr="$(sed -n 's/.*mgr=\([^ ]*\).*/\1/p' <<<"$telemetry")"
roster="$(sed -n 's/.*roster=\([0-9]*\).*/\1/p' <<<"$telemetry")"
proj="$(sed -n 's/.*proj=\([0-9]*\).*/\1/p' <<<"$telemetry")"
policy="$(sed -n 's/.*candidates=\([0-9]*\).*/\1/p' <<<"$telemetry")"
if [[ "$flags" == '0x0' || "$flags" == '0x00' || -z "$flags" ]]; then
  echo 'CAUSA PROVAVEL: control_flags=0; overlay esta lendo/escrevendo outro PID host ou estado ainda nao foi sincronizado.'
elif [[ "$mgr" == '(nil)' || "$mgr" == '0x0' || -z "$mgr" ]]; then
  echo 'CAUSA PROVAVEL: RuntimeActorManager nao foi resolvido; veja src/calls no telemetry.'
elif [[ "${roster:-0}" == 0 ]]; then
  echo 'ESP: manager existe, mas roster=0; fluxo/scene do roster precisa nova RE.'
elif [[ "${proj:-0}" == 0 ]]; then
  echo 'ESP: roster existe, mas proj=0; proximo foco e Camera/W2S/posicoes.'
else
  echo 'ESP runtime: roster/projecao ativos; se nao houver desenho, foco e viewport/overlay.'
fi
if [[ "${policy:-0}" == 0 ]]; then
  echo 'HITBOX: candidates=0. Verifique flags/bodyparts/roster no telemetry.'
else
  echo 'HITBOX: candidatos ativos; confira ray/threshold, caller RVAs e eventos RAY_DECISION/THRESHOLD_DECISION no error.log.'
fi
