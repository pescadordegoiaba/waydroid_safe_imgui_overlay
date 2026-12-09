#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
results_root="${COPS_RESULTS_DIR:-/home/gullin/cops}"
payload_root="${results_root}/payloads"
android_build_root="${project_root}/build/android"
source_cache="${android_build_root}/sources"
build_log_dir="${results_root}/logs"

dumper_url="https://github.com/feng-xingzhe-cn/IL2CPP-Dumper.git"
dumper_commit="dfb7425ab332613c8f7a1a45479a214b19e93041"
injector_url="https://github.com/MJx0/AndKittyInjector.git"
injector_commit="a3fd7e6b3b9de54b55d77df8355bba23e5c53f9b"
dobby_url="https://github.com/jmpews/Dobby.git"
dobby_commit="0932d69c320e786672361ab53825ba8f4245e9d3"

mkdir -p "${payload_root}" "${source_cache}" "${build_log_dir}"
timestamp="$(date +%Y%m%d-%H%M%S)"
build_log="${build_log_dir}/android-payloads-${timestamp}.log"
exec > >(tee -a "${build_log}") 2>&1

find_ndk() {
    local candidate
    for candidate in \
        "${ANDROID_NDK_HOME:-}" \
        "${NDK_HOME:-}" \
        "${ANDROID_HOME:-}/ndk/26.1.10909125" \
        "${ANDROID_SDK_ROOT:-}/ndk/26.1.10909125" \
        "/home/gullin/Android/Sdk/ndk/26.1.10909125"; do
        if [[ -n "${candidate}" && -f "${candidate}/build/cmake/android.toolchain.cmake" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done

    for candidate in \
        "${ANDROID_HOME:-}/ndk"/* \
        "${ANDROID_SDK_ROOT:-}/ndk"/* \
        /home/gullin/Android/Sdk/ndk/*; do
        if [[ -f "${candidate}/build/cmake/android.toolchain.cmake" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done
    return 1
}

sync_repo() {
    local url="$1"
    local commit="$2"
    local destination="$3"
    local recursive="$4"

    if [[ ! -d "${destination}/.git" ]]; then
        if [[ -e "${destination}" ]]; then
            echo "ERRO: ${destination} existe, mas nao e um checkout Git." >&2
            return 1
        fi
        if [[ "${recursive}" == "yes" ]]; then
            git clone --recursive "${url}" "${destination}"
        else
            git clone "${url}" "${destination}"
        fi
    fi

    git -C "${destination}" fetch --quiet origin "${commit}"
    git -C "${destination}" checkout --quiet --detach "${commit}"
    if [[ "${recursive}" == "yes" ]]; then
        git -C "${destination}" submodule update --init --recursive
    fi
}

ndk_path="$(find_ndk || true)"
if [[ -z "${ndk_path}" ]]; then
    echo "ERRO: Android NDK nao encontrado. Defina ANDROID_NDK_HOME ou NDK_HOME." >&2
    exit 1
fi

if ! command -v cmake >/dev/null 2>&1 || ! command -v ninja >/dev/null 2>&1; then
    echo "ERRO: cmake e ninja sao obrigatorios." >&2
    exit 1
fi

dumper_source="${source_cache}/IL2CPP-Dumper-${dumper_commit:0:12}"
injector_source="${source_cache}/AndKittyInjector-${injector_commit:0:12}"
dobby_source="${source_cache}/Dobby-${dobby_commit:0:12}"

echo "NDK: ${ndk_path}"
echo "Log: ${build_log}"
jobs="${BUILD_JOBS:-$(nproc)}"
android_api="${ANDROID_API:-33}"
build_dumper="${BUILD_DUMPER:-1}"
abis=(${ABIS:-arm64-v8a x86_64})

if [[ "${build_dumper}" == "1" ]]; then
    sync_repo "${dumper_url}" "${dumper_commit}" "${dumper_source}" no
fi
sync_repo "${injector_url}" "${injector_commit}" "${injector_source}" yes
sync_repo "${dobby_url}" "${dobby_commit}" "${dobby_source}" yes

# Restaura os arquivos que a integracao pode customizar e aplica a saida
# app-interna, evitando falhas de scoped storage no Android moderno.
if [[ "${build_dumper}" == "1" ]]; then
git -C "${dumper_source}" show "${dumper_commit}:src/generator/cs_generator.cpp" \
    > "${dumper_source}/src/generator/cs_generator.cpp"
git -C "${dumper_source}" show "${dumper_commit}:src/resolver/api_resolver.cpp" \
    > "${dumper_source}/src/resolver/api_resolver.cpp"
git -C "${dumper_source}" show "${dumper_commit}:CMakeLists.txt" \
    > "${dumper_source}/CMakeLists.txt"
git -C "${dumper_source}" show "${dumper_commit}:include/utils/config.hpp" \
    > "${dumper_source}/include/utils/config.hpp"
git -C "${dumper_source}" apply "${project_root}/patches/il2cpp-dumper-internal-output.patch"
git -C "${dumper_source}" apply "${project_root}/patches/il2cpp-dumper-dlsym-fallback.patch"
fi

if [[ -n "${IL2CPP_CONFIG_FILE:-}" && "${build_dumper}" == "1" ]]; then
    if [[ ! -f "${IL2CPP_CONFIG_FILE}" ]]; then
        echo "ERRO: IL2CPP_CONFIG_FILE nao existe: ${IL2CPP_CONFIG_FILE}" >&2
        exit 1
    fi
    cp "${IL2CPP_CONFIG_FILE}" "${dumper_source}/include/utils/config.hpp"
    echo "Configuracao de assinaturas aplicada: ${IL2CPP_CONFIG_FILE}"
fi

for abi in "${abis[@]}"; do
    if [[ "${build_dumper}" == "1" ]]; then
    echo "Compilando IL2CPP-Dumper para ${abi}..."
    dumper_build="${android_build_root}/dumper/${abi}"
    cmake -S "${dumper_source}" -B "${dumper_build}" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="${ndk_path}/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="${abi}" \
        -DANDROID_PLATFORM="android-${android_api}" \
        -DANDROID_STL=c++_static
    cmake --build "${dumper_build}" --parallel "${jobs}"

    dumper_library="${dumper_build}/libil2cpp_dumper.so"
    if [[ ! -f "${dumper_library}" ]]; then
        echo "ERRO: libil2cpp_dumper.so nao foi gerada para ${abi}." >&2
        exit 1
    fi
    fi

    echo "Compilando AndKittyInjector para ${abi}..."
    injector_build="${android_build_root}/injector/${abi}"
    cmake -S "${injector_source}/AndKittyInjector" -B "${injector_build}" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="${ndk_path}/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="${abi}" \
        -DANDROID_PLATFORM="android-${android_api}" \
        -DANDROID_STL=c++_static \
        -DKT_DISABLE_KEYSTONE=ON
    cmake --build "${injector_build}" --parallel "${jobs}"

    injector_binary="${injector_build}/AndKittyInjector"
    if [[ ! -f "${injector_binary}" ]]; then
        echo "ERRO: AndKittyInjector nao foi gerado para ${abi}." >&2
        exit 1
    fi

    install -d "${payload_root}/${abi}"
    if [[ "${build_dumper}" == "1" ]]; then
        install -m 0644 "${dumper_library}" "${payload_root}/${abi}/libil2cpp_dumper.so"
    fi
    install -m 0755 "${injector_binary}" "${payload_root}/${abi}/AndKittyInjector"

    if [[ "${abi}" == "x86_64" ]]; then
        echo "Compilando V25 ESP/hitbox runtime x86_64..."
        # Arquivos extraidos/copied de outro host podem ter mtime no futuro.
        # O Ninja compara esses mtimes com build.ninja e, nesse caso, entra em
        # um ciclo de reconfiguracao ate abortar com "manifest still dirty".
        # Monte uma arvore isolada com o mesmo conteudo e mtimes locais sem
        # alterar os tres artefatos de RE nem os fontes originais do projeto.
        runtime_stage="${android_build_root}/v25-runtime-stage"
        install -d "${runtime_stage}/android_runtime" "${runtime_stage}/v25_port"
        install -m 0644 \
            "${project_root}/android_runtime/CMakeLists.txt" \
            "${project_root}/android_runtime/v25_runtime.cpp" \
            "${runtime_stage}/android_runtime/"
        install -m 0644 \
            "${project_root}/v25_port/runtime_protocol.hpp" \
            "${project_root}/v25_port/hitbox_math.hpp" \
            "${project_root}/v25_port/esp_policy.hpp" \
            "${project_root}/v25_port/match_hub_policy.hpp" \
            "${runtime_stage}/v25_port/"
        runtime_build="${android_build_root}/v25-runtime-staged/${abi}"
        cmake -S "${runtime_stage}/android_runtime" -B "${runtime_build}" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE="${ndk_path}/build/cmake/android.toolchain.cmake" \
            -DANDROID_ABI=x86_64 \
            -DANDROID_PLATFORM="android-${android_api}" \
            -DANDROID_STL=c++_static \
            -DDOBBY_SOURCE_DIR="${dobby_source}"
        runtime_library="${runtime_build}/libwaydroid_v25_runtime.so"
        # Nunca aceitar uma .so antiga: um build que falha deixaria o artefato
        # anterior no lugar e o manifesto passaria a mentir sobre a origem.
        rm -f "${runtime_library}"
        cmake --build "${runtime_build}" --parallel "${jobs}"
        [[ -f "${runtime_library}" ]] || { echo "ERRO: runtime V25 nao gerado." >&2; exit 1; }
        if readelf -d "${runtime_library}" | grep -q 'Shared library: \[libdobby\.so\]'; then
            echo "ERRO: runtime V25 depende de libdobby.so externa; use dobby_static." >&2
            exit 1
        fi
        install -m 0644 "${runtime_library}" "${payload_root}/x86_64/libwaydroid_v25_runtime.so"
    fi
done

manifest="${payload_root}/manifest.txt"
v25_runtime_source_sha256="$(cat \
    "${project_root}/android_runtime/v25_runtime.cpp" \
    "${project_root}/android_runtime/CMakeLists.txt" \
    "${project_root}/v25_port/runtime_protocol.hpp" \
    "${project_root}/v25_port/hitbox_math.hpp" \
    "${project_root}/v25_port/esp_policy.hpp" \
    "${project_root}/v25_port/match_hub_policy.hpp" | sha256sum | awk '{print $1}')"
{
    echo "generated_at=${timestamp}"
    echo "v25_runtime_source_sha256=${v25_runtime_source_sha256}"
    echo "android_api=${android_api}"
    echo "ndk=${ndk_path}"
    echo "il2cpp_dumper_commit=${dumper_commit}"
    echo "andkittyinjector_commit=${injector_commit}"
    echo "dobby_commit=${dobby_commit}"
    files=()
    if [[ "${build_dumper}" == "1" ]]; then
        files+=("${payload_root}/arm64-v8a/libil2cpp_dumper.so" "${payload_root}/arm64-v8a/AndKittyInjector" "${payload_root}/x86_64/libil2cpp_dumper.so")
    fi
    files+=("${payload_root}/x86_64/AndKittyInjector" "${payload_root}/x86_64/libwaydroid_v25_runtime.so")
    for f in "${files[@]}"; do
        [[ -f "$f" ]] && sha256sum "$f"
    done
} > "${manifest}"

echo "Payloads prontos em ${payload_root}"
echo "Manifesto: ${manifest}"
