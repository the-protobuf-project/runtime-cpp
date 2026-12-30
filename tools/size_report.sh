#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Size of the C core of a member: text, data and bss per object and in total, as Markdown tables, and a budget check.
# The budgets (SIZE_BUDGETS: a part, its text bytes, a regex of the configs it holds for and a regex of the objects that count; the config regex has no "|"), the libraries (SIZE_TARGETS) and the
# sources (CORE_SRC, CORE_INCLUDES, CORE_COUNTERS) are the member's: MEMBER/checks.conf.
# The exit status is 1 when a budget is exceeded or nothing was measured; the tables are printed first.
#
# Usage: tools/size_report.sh MEMBER CONFIG...  CI toolchain: bazelisk build and size of each --config (cortex_m4,
#                                          cortex_m4f, cortex_m0plus, cortex_m33, rv32imc, rv32imac). It builds with the GNU toolchain of the Bazel config: a machine
#                                          that has not fetched it yet (CI, a fresh clone) downloads it once; one that has it in its Bazel cache downloads nothing.
#        tools/size_report.sh MEMBER --host     host clang (not the CI toolchain): clang -target armv7m-none-eabi
#                                          -ffreestanding -Os -c on every .c under CORE_SRC, then llvm-size.
# Environment: BAZEL (default bazelisk), BAZEL_FLAGS (more build flags, e.g. "--@tpp_runtime_cc.link//:counters=false"), TARGETS (labels to measure), SIZE (size tool, overrides the toolchain's),
#              CLANG (default clang), COUNTERS (the CORE_COUNTERS macro in host mode, default 1), BUDGET_PERCENT (default 100: scales every budget; 85 is the negative control,
#              the run must then fail).
set -euo pipefail

member="${1:?usage: size_report.sh MEMBER --host | CONFIG...}"
shift
cd "${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
# shellcheck source=/dev/null
. "$member/checks.conf"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
read -r -a targets <<< "${TARGETS:-$SIZE_TARGETS}"
status=0

# Reads "size -B" output; prints "object text data bss" once per object (archive members and files alike).
parse() {
  awk '$1 ~ /^[0-9]+$/ && NF >= 6 {
    name = $6
    if (match(name, /\(.*\)/)) name = substr(name, RSTART + 1, RLENGTH - 2)
    sub(/^.*\//, "", name); sub(/\.o$/, "", name); sub(/\.pic$/, "", name); sub(/\.c$/, "", name)
    if (!(name in seen)) { seen[name] = 1; print name, $1, $2, $3 }
  }'
}

# check LABEL TEXT BUDGET: one row of the budget table; records a failure.
check() {
  local verdict=ok
  if [ "$2" -gt "$3" ]; then verdict="OVER BUDGET"; status=1; fi
  printf '| %s | %d | %d | %d | %s |\n' "$1" "$2" "$3" "$(($3 - $2))" "$verdict"
}

# report TITLE ROWS CONFIG: the per-object table, the totals and the budget table (the budgets whose config regex matches CONFIG).
report() {
  local data budget part bytes regex only n
  echo "### $1"
  echo
  if [ ! -s "$2" ]; then echo "Nothing was measured."; status=1; return; fi
  echo "| object | text | data | bss |"
  echo "| --- | ---: | ---: | ---: |"
  sort -k2,2nr -k1,1 "$2" | awk '{ printf("| %s | %d | %d | %d |\n", $1, $2, $3, $4); t += $2; d += $3; b += $4 }
    END { printf("| **total** | **%d** | **%d** | **%d** |\n", t, d, b) }'
  data=$(awk '{ d += $3 } END { print d + 0 }' "$2")
  echo
  echo "| part | text | budget | headroom | |"
  echo "| --- | ---: | ---: | ---: | --- |"
  for budget in "${SIZE_BUDGETS[@]}"; do
    IFS='|' read -r part bytes only regex <<< "$budget"
    [[ "$3" =~ $only ]] || continue
    n=$(awk -v re="$regex" '$1 ~ re { t += $2 } END { print t + 0 }' "$2")
    check "$part" "$n" "$((bytes * ${BUDGET_PERCENT:-100} / 100))"
  done
  if [ "$data" -gt 0 ]; then echo; echo "Note: the core has $data bytes of .data; $SIZE_NOTE"; fi
  echo
}

host_rows() { # OUT
  local clang="${CLANG:-clang}" f o objs=() size includes=() i
  for i in "${CORE_INCLUDES[@]}"; do includes+=(-I "$i"); done
  if [ -n "${SIZE:-}" ]; then read -r -a size <<< "$SIZE"
  elif xcrun -f llvm-size > /dev/null 2>&1; then size=(xcrun llvm-size)
  elif command -v llvm-size > /dev/null 2>&1; then size=(llvm-size)
  else echo "no llvm-size (xcrun llvm-size or llvm-size) and SIZE is not set" >&2; exit 2; fi
  while IFS= read -r f; do
    o="$work/$(basename "${f%.c}").o"
    [ ! -e "$o" ] || { echo "two sources named $(basename "$f")" >&2; exit 2; }
    "$clang" -target armv7m-none-eabi -ffreestanding -Os -std=c11 -D"$CORE_COUNTERS"="${COUNTERS:-1}" "${includes[@]}" -c "$f" -o "$o"
    objs+=("$o")
  done < <(find "$CORE_SRC" -name '*.c' | sort)
  "${size[@]}" -B "${objs[@]}" | parse > "$1"
}

bazel_rows() ( # CONFIG OUT; in the member's folder, its Bazel workspace (the labels of checks.conf are the member's own)
  cd "$member"
  local bz="${BAZEL:-bazelisk}" label archives size_bin root
  case "$1" in
    cortex_m4 | cortex_m4f | cortex_m0plus | cortex_m33) label=@arm_none_eabi//:size ;;
    rv32imc | rv32imac) label=@riscv_none_elf//:size ;;
    *) echo "unknown config $1 (cortex_m4, cortex_m4f, cortex_m0plus, cortex_m33, rv32imc, rv32imac)" >&2; exit 2 ;;
  esac
  # shellcheck disable=SC2206
  local flags=(--config="$1" ${BAZEL_FLAGS:-})
  "$bz" build "${flags[@]}" "${targets[@]}" >&2
  # One archive per library; the .pic.a twin of a library is the same objects again.
  # cquery takes one expression: the labels joined with "+" (a set union).
  archives=$("$bz" cquery "${flags[@]}" --output=files "$(printf '%s + ' "${targets[@]}" | sed 's/ + $//')" 2> /dev/null | grep '\.a$' | grep -v '\.pic\.a$' | sort -u)
  root=$("$bz" info execution_root 2> /dev/null)
  if [ -n "${SIZE:-}" ]; then size_bin="$SIZE"
  else
    "$bz" build "$label" >&2
    size_bin=$("$bz" cquery --output=files "$label" 2> /dev/null | head -n 1)
    [ -x "$size_bin" ] || size_bin="$root/$size_bin"
  fi
  # shellcheck disable=SC2086
  "$size_bin" -B $archives | parse > "$2"
)

if [ "$#" -eq 0 ]; then echo "usage: size_report.sh MEMBER --host | CONFIG..." >&2; exit 2; fi
if [ "$1" = "--host" ]; then
  host_rows "$work/host.rows"
  echo "Host clang (clang -target armv7m-none-eabi -ffreestanding -Os), not the CI toolchain: it is larger than GCC, so the budgets of the cores (checks.conf, per config) do not apply to it."
  echo
  report "host clang armv7m, $CORE_COUNTERS=${COUNTERS:-1}" "$work/host.rows" host
else
  for config in "$@"; do
    bazel_rows "$config" "$work/$config.rows"
    report "$config" "$work/$config.rows" "$config"
  done
fi
exit "$status"
