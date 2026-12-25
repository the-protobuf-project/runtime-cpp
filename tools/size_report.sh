#!/usr/bin/env bash
# Prints text, data and bss of the placeholder C core for each embedded
# platform as a Markdown table. Set TARGET to measure another library.
# Usage: tools/size_report.sh        (run from anywhere in the repository)
set -euo pipefail

cd "${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
target="${TARGET:-//placeholder:core}"
bazel_cmd="${BAZEL:-bazel}"

# platform name | label of the size tool for its toolchain
rows=(
  "cortex_m4|@arm_none_eabi//:size"
  "cortex_m4f|@arm_none_eabi//:size"
  "rv32imc|@riscv_none_elf//:size"
)

echo "| platform | text | data | bss |"
echo "| --- | ---: | ---: | ---: |"
for row in "${rows[@]}"; do
  platform="${row%%|*}"
  size_label="${row##*|}"
  flags=(--config="$platform")
  "$bazel_cmd" build "${flags[@]}" "$target" >&2
  archive=$("$bazel_cmd" cquery "${flags[@]}" --output=files "$target" 2>/dev/null | grep '\.a$' | head -n 1)
  "$bazel_cmd" build "$size_label" >&2
  size_bin=$("$bazel_cmd" cquery --output=files "$size_label" 2>/dev/null | head -n 1)
  [ -x "$size_bin" ] || size_bin="$("$bazel_cmd" info execution_root 2>/dev/null)/$size_bin"
  # Berkeley format prints one row per archive member; add the rows up.
  "$size_bin" -B "$archive" | awk -v p="$platform" \
    'NR > 1 { t += $1; d += $2; b += $3 } END { printf("| %s | %d | %d | %d |\n", p, t, d, b) }'
done
