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
    "${project_root}/v25_port/esp_policy.hpp" \
    "${project_root}/v25_port/match_hub_policy.hpp" | sha256sum | awk '{print $1}')"
built_source_hash="$(grep -m1 '^v25_runtime_source_sha256=' "${manifest}" 2>/dev/null | cut -d= -f2- || true)"

# Deriva a mascara esperada dos RVAs/slots realmente preenchidos nesta build.
rva_value() {
    grep -m1 -E "^constexpr std::uintptr_t ${1}[[:space:]]*=" \
        "${project_root}/android_runtime/v25_runtime.cpp" \
        | sed -E 's/.*= *0x([0-9A-Fa-f]+).*/\1/; s/.*= *0 *;.*/0/' || true
}
expected_hooks=0
add_bit() {
    local bit="$1" rva="$2" value
    value="$(rva_value "${rva}")"
    if [[ -n "${value}" && "${value}" != "0" ]]; then
        expected_hooks=$((expected_hooks | bit))
    fi
}
add_bit 0x001 RVA_GET_ACTORS
add_bit 0x002 RVA_FRAME_LATEUPDATE
add_bit 0x004 RVA_HITBOX_RAY
add_bit 0x008 RVA_HITBOX_THRESHOLD
add_bit 0x010 RVA_AUDIO_EVENT
add_bit 0x020 RVA_BOMB_UPDATE
add_bit 0x040 RVA_GET_CURRENT
add_bit 0x080 RVA_REGISTER_ACTOR
add_bit 0x200 RVA_MATCH_MANAGER_CTOR
if [[ "$(rva_value SLOT_ERROR8720_SOURCE_CLASS)" != "0" && "$(rva_value SLOT_ERROR8720_GLOBAL_CLASS)" != "0" ]]; then
    expected_hooks=$((expected_hooks | 0x100))
fi
expected_hooks_hex="$(printf '0x%x' "${expected_hooks}")"
echo "hooks esperados nesta build: ${expected_hooks_hex}"
if [[ ! -f "${payload_root}/libwaydroid_v25_runtime.so" || ! -x "${payload_root}/AndKittyInjector" || "${built_source_hash}" != "${desired_source_hash}" ]]; then
    echo "Runtime ESP/hitbox ausente ou desatualizado; recompilando payload x86_64..."
    BUILD_DUMPER=0 ABIS=x86_64 ANDROID_API=33 "${project_root}/tools/build_android_payloads.sh"
    # O inject roda como root; devolver os artefatos ao dono real evita build
    # quebrado (Operation not permitted) na proxima compilacao do usuario.
    if [[ -n "${SUDO_USER:-}" ]]; then
        chown -R "${SUDO_USER}:" "${project_root}/build/android" "${results_root}/payloads" 2>/dev/null || true
    fi
fi
WAYDROID_PY="${WAYDROID_PY:-/usr/bin/python3.14}"
WAYDROID_MAIN="${WAYDROID_MAIN:-/usr/lib/waydroid/waydroid.py}"
if [[ ! -x "${WAYDROID_PY}" || ! -f "${WAYDROID_MAIN}" ]]; then
    echo "ERRO: python/main do waydroid do sistema nao encontrados (${WAYDROID_PY}, ${WAYDROID_MAIN})." >&2
    exit 1
fi
wd() { "${WAYDROID_PY}" "${WAYDROID_MAIN}" "$@"; }
if [[ "$(id -u)" -ne 0 ]]; then echo "ERRO: execute como root para waydroid shell/injecao." >&2; exit 1; fi
abi="$(wd shell -- getprop ro.product.cpu.abi | tr -d '\r')"
[[ "${abi}" == x86_64* || "${abi}" == x86* ]] || { echo "ERRO: build alvo exige Waydroid x86_64; ABI=${abi}" >&2; exit 1; }
remote=/data/local/tmp/waydroid_v25
wd shell -- sh -c "mkdir -p '${remote}' && chmod 0777 '${remote}'"
base64 -w0 "${payload_root}/AndKittyInjector" | wd shell -- sh -c "base64 -d > '${remote}/AndKittyInjector' && chmod 0755 '${remote}/AndKittyInjector'"
base64 -w0 "${payload_root}/libwaydroid_v25_runtime.so" | wd shell -- sh -c "base64 -d > '${remote}/libwaydroid_v25_runtime.so' && chmod 0644 '${remote}/libwaydroid_v25_runtime.so'"
# Bridge ARM64 do Estilo BR (mailbox p/ chamadas il2cpp in-process). Ausencia
# do artefato nao bloqueia a injecao do runtime ESP (jogos sem bridge seguem).
bridge_lib="${payload_root%/x86_64}/arm64-v8a/libebbridge.so"
if [[ -f "${bridge_lib}" ]]; then
    base64 -w0 "${bridge_lib}" | wd shell -- sh -c "base64 -d > '${remote}/libebbridge.so' && chmod 0644 '${remote}/libebbridge.so'"
    echo "bridge arm64 empurrada: ${bridge_lib}"
fi
pid="$(wd shell -- pidof "${package}" | tr -d '\r' | awk '{print $1}')"
[[ -n "${pid}" ]] || { echo "ERRO: abra ${package} antes de injetar." >&2; exit 1; }
echo "Injetando runtime x86_64 em ${package} pid=${pid}"
set +e
inject_output="$(wd shell -- "${remote}/AndKittyInjector" --package "${package}" --libs "${remote}/libwaydroid_v25_runtime.so" --delay 250000 --timeout 10000 2>&1)"
inject_rc=$?
set -e
printf '%s\n' "${inject_output}"
if [[ ${inject_rc} -ne 0 ]]; then
    echo "ERRO: AndKittyInjector retornou codigo ${inject_rc}." >&2
    wd shell -- sh -c "logcat -d -s V25_X86_RUNTIME:I '*:S' 2>/dev/null | tail -n 30" || true
    exit ${inject_rc}
fi

# Nao considere dlopen/mapping como sucesso do ESP. Espere pelo entrypoint e
# pela instalacao de TODOS os nove hooks; isso evita o falso positivo do v5.
map_lines=""
runtime_logs=""
for _attempt in $(seq 1 24); do
    map_lines="$(wd shell -- sh -c "grep -F libwaydroid_v25_runtime.so /proc/${pid}/maps 2>/dev/null | head -n 8" | tr -d '\r' || true)"
    runtime_logs="$(wd shell -- sh -c "logcat -d -s V25_X86_RUNTIME:I '*:S' 2>/dev/null | tail -n 60" | tr -d '\r' || true)"
    if [[ -n "${map_lines}" ]] &&
       grep -q "JNI_OnLoad pid=${pid} " <<<"${runtime_logs}" &&
       grep -Eqi "installed pid=${pid} .*hooks=${expected_hooks_hex}\b" <<<"${runtime_logs}"; then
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
if ! grep -Eqi "installed pid=${pid} .*hooks=${expected_hooks_hex}\b" <<<"${runtime_logs}"; then
    echo "ERRO: runtime iniciou, mas os hooks confirmados (${expected_hooks_hex}) nao fecharam." >&2
    echo "Nao marque a injecao como funcional; consulte hook_error/status." >&2
    exit 33
fi
echo "OK: runtime v26 ativo, JNI_OnLoad executado e hooks=${expected_hooks_hex}."
