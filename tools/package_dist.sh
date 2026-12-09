#!/usr/bin/env bash
# Empacota o overlay Linux e os payloads Android num diretorio reproducivel.
set -euo pipefail
project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
results_root="${COPS_RESULTS_DIR:-/home/gullin/cops}"
dist="${results_root}/dist"
payload_root="${results_root}/payloads"
ndk="${ANDROID_NDK_HOME:-/home/gullin/Android/Sdk/ndk/26.1.10909125}"

[[ -x "${project_root}/build/waydroid_overlay" ]] || {
    echo "ERRO: build/waydroid_overlay ausente; rode ./build.sh." >&2
    exit 1
}
[[ -f "${payload_root}/x86_64/libwaydroid_v25_runtime.so" ]] || {
    echo "ERRO: payload x86_64 ausente; rode tools/build_android_payloads.sh." >&2
    exit 1
}

rm -rf "${dist}"
install -d "${dist}/bin" "${dist}/payloads/x86_64"
install -m 0755 "${project_root}/build/waydroid_overlay" "${dist}/bin/waydroid_overlay"
install -m 0644 "${payload_root}/x86_64/libwaydroid_v25_runtime.so" "${dist}/payloads/x86_64/"
install -m 0755 "${payload_root}/x86_64/AndKittyInjector" "${dist}/payloads/x86_64/"
install -m 0644 "${project_root}/profiles/criticalops-x86_64-unity6000.3.29f1.ini" "${dist}/payloads/"
install -m 0644 "${payload_root}/manifest.txt" "${dist}/payloads/build-manifest.txt"

{
    echo "overlay_build=linux-x86_64"
    echo "overlay_glibc=$(ldd --version | head -1)"
    echo "linux_kernel=$(uname -r)"
    echo "target=waydroid lineagos x86_64 android-33"
    echo "ndk=${ndk}"
    echo "ndk_revision=$(sed -n 's/^Pkg.Revision *= *//p' "${ndk}/source.properties" 2>/dev/null || echo unknown)"
    echo "android_api=33"
    echo "--- overlay ---"
    sha256sum "${dist}/bin/waydroid_overlay"
    echo "--- payloads ---"
    sha256sum "${dist}/payloads/x86_64/libwaydroid_v25_runtime.so" "${dist}/payloads/x86_64/AndKittyInjector"
    echo "--- deps overlay ---"
    ldd "${dist}/bin/waydroid_overlay" | sed 's/^/  /'
} > "${dist}/build-info.txt"

echo "Dist pronto: ${dist}"
cat "${dist}/build-info.txt"