#!/usr/bin/env bash
# Prints text, data and bss of the C core for each embedded platform as a Markdown table. The core is
# several static libraries (one per module group); their archives are added up. Set TARGETS (space
# separated labels) to measure something else.
# Usage: tools/size_report.sh        (run from anywhere in the repository)
set -euo pipefail

cd "${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
default_targets="//src/tpp:tpp_link //src/tpp:link_io //src/tpp:link_session //src/tpp:link_data //src/tpp:link_packet //src/tpp:link_frame //src/tpp:link_events"
read -r -a targets <<< "${TARGETS:-$default_targets}"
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
  "$bazel_cmd" build "${flags[@]}" "${targets[@]}" >&2
  archives=$("$bazel_cmd" cquery "${flags[@]}" --output=files "${targets[@]}" 2>/dev/null | grep '\.a$' | sort -u)
  "$bazel_cmd" build "$size_label" >&2
  size_bin=$("$bazel_cmd" cquery --output=files "$size_label" 2>/dev/null | head -n 1)
  [ -x "$size_bin" ] || size_bin="$("$bazel_cmd" info execution_root 2>/dev/null)/$size_bin"
  # Berkeley format prints one row per archive member; add the rows up.
  # shellcheck disable=SC2086
  "$size_bin" -B $archives | awk -v p="$platform" \
    '$1 ~ /^[0-9]+$/ { t += $1; d += $2; b += $3 } END { printf("| %s | %d | %d | %d |\n", p, t, d, b) }'
done
