#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "Uso: $0 <package> <x86_64|arm64-v8a>" >&2
}

if [[ $# -ne 2 ]]; then
    usage
    exit 2
fi

package="$1"
library_abi="$2"
if [[ ! "${package}" =~ ^[A-Za-z0-9._:-]+$ ]]; then
    echo "ERRO: package name invalido: ${package}" >&2
    exit 2
fi
if [[ "${library_abi}" != "x86_64" && "${library_abi}" != "arm64-v8a" ]]; then
    usage
    exit 2
fi

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
results_root="${COPS_RESULTS_DIR:-/home/gullin/cops}"
safe_package="${package//[^A-Za-z0-9._-]/_}"
timestamp="$(date +%Y%m%d-%H%M%S)"
session_dir="${results_root}/${timestamp}-${safe_package}-${library_abi}"
payload_root="${results_root}/payloads"
mkdir -p "${session_dir}"
exec > >(tee -a "${session_dir}/injection.log") 2>&1
finalize_session() {
    local final_code=$?
    echo "final_exit_code=${final_code}" >> "${session_dir}/status.txt"
}
trap finalize_session EXIT

echo "Sessao: ${session_dir}"
echo "Package: ${package}"
echo "Biblioteca solicitada: ${library_abi}"

if [[ ! -f "${payload_root}/${library_abi}/libil2cpp_dumper.so" ]]; then
    echo "Payload ausente; iniciando compilacao Android..."
    "${project_root}/tools/build_android_payloads.sh"
fi

adb_bin="${ADB:-}"
if [[ -z "${adb_bin}" ]]; then
    if command -v adb >/dev/null 2>&1; then
        adb_bin="$(command -v adb)"
    elif [[ -x /home/gullin/Android/Sdk/platform-tools/adb ]]; then
        adb_bin="/home/gullin/Android/Sdk/platform-tools/adb"
    fi
fi

transport=""
if [[ -n "${adb_bin}" ]] && [[ "$("${adb_bin}" get-state 2>/dev/null || true)" == "device" ]]; then
    transport="adb"
elif command -v waydroid >/dev/null 2>&1 && waydroid status 2>/dev/null | grep -q 'Session:[[:space:]]*RUNNING'; then
    if [[ "$(id -u)" -ne 0 ]]; then
        echo "ERRO: sem ADB conectado, o transporte waydroid shell exige executar o overlay como root." >&2
        exit 1
    fi
    transport="waydroid"
else
    echo "ERRO: nenhum Android conectado por ADB e a sessao Waydroid nao esta ativa." >&2
    exit 1
fi
echo "Transporte: ${transport}"

android_exec() {
    local command_text="$1"
    if [[ "${transport}" == "adb" ]]; then
        if [[ "$("${adb_bin}" shell id -u 2>/dev/null | tr -d '\r')" == "0" ]]; then
            "${adb_bin}" shell "${command_text}"
        else
            local escaped_command="${command_text//\'/\'\\\'\'}"
            "${adb_bin}" shell "su -c '${escaped_command}'"
        fi
    else
        waydroid shell -- sh -c "${command_text}"
    fi
}

push_file() {
    local local_path="$1"
    local remote_path="$2"
    if [[ "${transport}" == "adb" ]]; then
        "${adb_bin}" push "${local_path}" "${remote_path}" >/dev/null
    else
        base64 -w 0 "${local_path}" | waydroid shell -- sh -c "base64 -d > '${remote_path}'"
    fi
}

pull_file() {
    local remote_path="$1"
    local local_path="$2"
    if [[ "${transport}" == "adb" ]]; then
        android_exec "cat '${remote_path}'" > "${local_path}"
    else
        waydroid shell -- cat "${remote_path}" > "${local_path}"
    fi
}

device_abi="$(android_exec 'getprop ro.product.cpu.abi' | tr -d '\r' | tail -n 1)"
case "${device_abi}" in
    x86_64|x86) injector_abi="x86_64" ;;
    arm64-v8a|arm64*) injector_abi="arm64-v8a" ;;
    *)
        echo "ERRO: ABI Android nao suportada pelo fluxo: ${device_abi}" >&2
        exit 1
        ;;
esac
echo "ABI do Android: ${device_abi}; injetor: ${injector_abi}"

if [[ ! -f "${payload_root}/${injector_abi}/AndKittyInjector" ]]; then
    echo "Injetor ${injector_abi} ausente; recompilando payloads..."
    "${project_root}/tools/build_android_payloads.sh"
fi

if ! android_exec "pm path '${package}'" | grep -q '^package:'; then
    echo "ERRO: package nao instalado no Android: ${package}" >&2
    exit 1
fi

remote_dir="/data/local/tmp/waydroid_il2cpp_dumper"
remote_injector="${remote_dir}/AndKittyInjector-${injector_abi}"
remote_library="${remote_dir}/libil2cpp_dumper-${library_abi}.so"
remote_internal_dump="/data/data/${package}/files/il2cpp-dump.cs"
remote_external_dump="/sdcard/Download/dump.cs"

android_exec "mkdir -p '${remote_dir}' && chmod 0777 '${remote_dir}' && rm -f '${remote_internal_dump}' '${remote_external_dump}'"
push_file "${payload_root}/${injector_abi}/AndKittyInjector" "${remote_injector}"
push_file "${payload_root}/${library_abi}/libil2cpp_dumper.so" "${remote_library}"
android_exec "chmod 0755 '${remote_injector}' && chmod 0644 '${remote_library}'"

target_pid="$(android_exec "pidof '${package}'" | tr -d '\r' | awk '{print $1}')"
if [[ -z "${target_pid}" ]]; then
    echo "App nao esta aberto; tentando iniciar o launcher do package..."
    android_exec "monkey -p '${package}' -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1"
    for _ in 1 2 3 4 5; do
        sleep 1
        target_pid="$(android_exec "pidof '${package}'" | tr -d '\r' | awk '{print $1}')"
        [[ -n "${target_pid}" ]] && break
    done
fi
if [[ -z "${target_pid}" ]]; then
    echo "ERRO: nao foi possivel iniciar/encontrar o processo ${package}." >&2
    exit 1
fi
echo "PID Android: ${target_pid}"

set +e
android_exec "'${remote_injector}' --package '${package}' --libs '${remote_library}' --delay 500000 --timeout 5000"
inject_status=$?
set -e
if [[ ${inject_status} -ne 0 ]]; then
    echo "ERRO: AndKittyInjector retornou ${inject_status}." >&2
fi

dump_found=""
if [[ ${inject_status} -eq 0 ]]; then
    for _ in $(seq 1 30); do
        if android_exec "test -s '${remote_internal_dump}'" >/dev/null 2>&1; then
            dump_found="${remote_internal_dump}"
            break
        fi
        if android_exec "test -s '${remote_external_dump}'" >/dev/null 2>&1; then
            dump_found="${remote_external_dump}"
            break
        fi
        sleep 2
    done
fi

set +e
android_exec "logcat -d -s 'IL2CPP_DUMPER:*'" > "${session_dir}/logcat-il2cpp-dumper.txt" 2>&1
logcat_status=$?
set -e
echo "logcat_status=${logcat_status}" > "${session_dir}/status.txt"
echo "inject_status=${inject_status}" >> "${session_dir}/status.txt"
echo "package=${package}" >> "${session_dir}/status.txt"
echo "library_abi=${library_abi}" >> "${session_dir}/status.txt"
echo "device_abi=${device_abi}" >> "${session_dir}/status.txt"

if [[ -n "${dump_found}" ]]; then
    pull_file "${dump_found}" "${session_dir}/dump.cs"
    echo "dump_status=collected" >> "${session_dir}/status.txt"
    echo "SUCESSO: dump coletado em ${session_dir}/dump.cs"
    exit "${inject_status}"
fi

echo "dump_status=not_found" >> "${session_dir}/status.txt"
echo "AVISO: a injecao terminou, mas dump.cs nao apareceu em 60 segundos." >&2
echo "Consulte ${session_dir}/logcat-il2cpp-dumper.txt" >&2
if [[ ${inject_status} -ne 0 ]]; then
    exit "${inject_status}"
fi
exit 4
