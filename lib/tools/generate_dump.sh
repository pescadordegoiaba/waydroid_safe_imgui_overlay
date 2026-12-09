#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
current_sha="$(sha256sum "$project_root/libil2cpp.so" 2>/dev/null | awk '{print $1}')"
if [[ "$current_sha" == "f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30" ]]; then
  echo "ERRO: este generate_dump.sh pertence ao perfil v31 legado." >&2
  echo "Para a build Unity 6000.3.13f1 atual use ../tools/re_x86_il2cpp.py e ../tools/verify_x86_64_profile.py." >&2
  exit 2
fi
dotnet_bin="${COPS_DOTNET:-/home/gullin/.dotnet/dotnet}"
metadata_source="$project_root/base/assets/bin/Data/Managed/Metadata/global-metadata.dat"
metadata_output="$project_root/out/metadata/global-metadata-v31.dat"
dump_output="$project_root/out/il2cpp"

python3 "$project_root/tools/normalize_metadata.py" \
  "$metadata_source" "$metadata_output"

DOTNET_ROLL_FORWARD=Major "$dotnet_bin" build \
  "$project_root/tools/Il2CppDumpRunner/Il2CppDumpRunner.csproj"

DOTNET_ROLL_FORWARD=Major "$dotnet_bin" run \
  --project "$project_root/tools/Il2CppDumpRunner/Il2CppDumpRunner.csproj" \
  --no-build -- \
  "$project_root/libil2cpp.so" "$metadata_output" "$dump_output" \
  0x2d76390 0x2e04760
