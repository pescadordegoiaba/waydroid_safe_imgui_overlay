#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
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
