#!/usr/bin/env bash
set -euo pipefail
package="${1:-com.criticalforceentertainment.criticalops}"
project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
results_root="${COPS_RESULTS_DIR:-/home/gullin/cops}"
payload_root="${results_root}/payloads/x86_64"
manifest="${payload_root%/x86_64}/manifest.txt"
desired_source_hash="$(cat \
    "${project_root}/android_runtime/v25_runtime.cpp" \
    "${project_root}/android_runtime/CMakeLists.txt" \
    "${project_root}/v25_port/runtime_protocol.hpp" \
    "${project_root}/v25_port/hitbox_math.hpp" \
    "${project_root}/v25_port/esp_policy.hpp" | sha256sum | awk '{print $1}')"
built_source_hash="$(grep -m1 '^v25_runtime_source_sha256=' "${manifest}" 2>/dev/null | cut -d= -f2- || true)"
if [[ ! -f "${payload_root}/libwaydroid_v25_runtime.so" || ! -x "${payload_root}/AndKittyInjector" || "${built_source_hash}" != "${desired_source_hash}" ]]; then
    echo "Runtime ESP/hitbox ausente ou desatualizado; recompilando payload x86_64..."
    "${project_root}/tools/build_android_payloads.sh"
fi
if ! command -v waydroid >/dev/null 2>&1; then echo "ERRO: comando waydroid nao encontrado." >&2; exit 1; fi
if [[ "$(id -u)" -ne 0 ]]; then echo "ERRO: execute como root para waydroid shell/injecao." >&2; exit 1; fi
abi="$(waydroid shell -- getprop ro.product.cpu.abi | tr -d '\r')"
[[ "${abi}" == x86_64* || "${abi}" == x86* ]] || { echo "ERRO: build alvo exige Waydroid x86_64; ABI=${abi}" >&2; exit 1; }
remote=/data/local/tmp/waydroid_v25
waydroid shell -- sh -c "mkdir -p '${remote}' && chmod 0777 '${remote}'"
base64 -w0 "${payload_root}/AndKittyInjector" | waydroid shell -- sh -c "base64 -d > '${remote}/AndKittyInjector' && chmod 0755 '${remote}/AndKittyInjector'"
base64 -w0 "${payload_root}/libwaydroid_v25_runtime.so" | waydroid shell -- sh -c "base64 -d > '${remote}/libwaydroid_v25_runtime.so' && chmod 0644 '${remote}/libwaydroid_v25_runtime.so'"
pid="$(waydroid shell -- pidof "${package}" | tr -d '\r' | awk '{print $1}')"
[[ -n "${pid}" ]] || { echo "ERRO: abra ${package} antes de injetar." >&2; exit 1; }
echo "Injetando runtime x86_64 em ${package} pid=${pid}"
set +e
inject_output="$(waydroid shell -- "${remote}/AndKittyInjector" --package "${package}" --libs "${remote}/libwaydroid_v25_runtime.so" --delay 250000 --timeout 10000 2>&1)"
inject_rc=$?
set -e
printf '%s\n' "${inject_output}"
if [[ ${inject_rc} -ne 0 ]]; then
    echo "ERRO: AndKittyInjector retornou codigo ${inject_rc}." >&2
    waydroid shell -- sh -c "logcat -d -s V25_X86_RUNTIME:I '*:S' 2>/dev/null | tail -n 30" || true
    exit ${inject_rc}
fi

# Nao considere dlopen/mapping como sucesso do ESP. Espere pelo entrypoint e
# pela instalacao de TODOS os nove hooks; isso evita o falso positivo do v5.
map_lines=""
runtime_logs=""
for _attempt in $(seq 1 24); do
    map_lines="$(waydroid shell -- sh -c "grep -F libwaydroid_v25_runtime.so /proc/${pid}/maps 2>/dev/null | head -n 8" | tr -d '\r' || true)"
    runtime_logs="$(waydroid shell -- sh -c "logcat -d -s V25_X86_RUNTIME:I '*:S' 2>/dev/null | tail -n 60" | tr -d '\r' || true)"
    if [[ -n "${map_lines}" ]] &&
       grep -q "JNI_OnLoad pid=${pid} " <<<"${runtime_logs}" &&
       grep -Eqi "installed pid=${pid} .*hooks=0x0*1ff\b" <<<"${runtime_logs}"; then
        break
    fi
    sleep 0.25
done

if [[ -z "${map_lines}" ]]; then
    echo "ERRO: injector retornou sucesso, mas libwaydroid_v25_runtime.so nao apareceu em /proc/${pid}/maps." >&2
    [[ -n "${runtime_logs}" ]] && printf '%s\n' "${runtime_logs}" >&2
    exit 31
fi
printf '%s\n' "${map_lines}"

echo "--- V25_X86_RUNTIME ---"
[[ -n "${runtime_logs}" ]] && printf '%s\n' "${runtime_logs}"
if ! grep -q "JNI_OnLoad pid=${pid} " <<<"${runtime_logs}"; then
    echo "ERRO: biblioteca mapeada, mas JNI_OnLoad desta injecao nao foi executado." >&2
    echo "Verifique a linha 'Injector: JavaVM' / 'callEntryPoint' acima." >&2
    exit 32
fi
if ! grep -Eqi "installed pid=${pid} .*hooks=0x0*1ff\b" <<<"${runtime_logs}"; then
    echo "ERRO: runtime iniciou, mas as capabilities da runtime v18 nao fecharam em 0x1FF." >&2
    echo "Nao marque a injecao como funcional; consulte hook_error/status." >&2
    exit 33
fi
echo "OK: runtime v25 lobby-visual-recovery/fps90 ativo, JNI_OnLoad executado e hooks=0x1FF."
