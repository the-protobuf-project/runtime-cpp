#!/usr/bin/env bash
# Size of the C core: text, data and bss per object and in total, as Markdown tables, and a budget check.
# Budget (docs/spec.md section 13 of the link repository, text bytes, Cortex-M4 at -Os):
#   whole core 8 KB (no .data); frame plus packet codec (cobs, crc32, packet, packet_parse, packet_put) 4 KB.
# The exit status is 1 when a budget is exceeded or nothing was measured; the tables are printed first.
#
# Usage: tools/size_report.sh CONFIG...    CI toolchain: bazelisk build and size of each --config (cortex_m4,
#                                          cortex_m4f, rv32imc). Downloads a toolchain: CI only.
#        tools/size_report.sh --host       host clang (not the CI toolchain): clang -target armv7m-none-eabi
#                                          -ffreestanding -Os -c on every .c under src/tpp, then llvm-size.
# Environment: BAZEL (default bazelisk), BAZEL_FLAGS (more build flags, e.g. "--//src/tpp:counters=false"), TARGETS (labels to measure), SIZE (size tool, overrides the toolchain's),
#              CLANG (default clang), COUNTERS (TPP_LINK_COUNTERS in host mode, default 1).
set -euo pipefail

core_budget=8192
codec_budget=4096
cd "${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
default_targets="//src/tpp:tpp_link //src/tpp:link_io //src/tpp:link_session //src/tpp:link_data //src/tpp:link_packet //src/tpp:link_frame //src/tpp:link_events"
read -r -a targets <<< "${TARGETS:-$default_targets}"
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
  printf '| %s | %d | %d | %s |\n' "$1" "$2" "$3" "$verdict"
}

# report TITLE ROWS: the per-object table, the totals and the budget table.
report() {
  local total codec data
  echo "### $1"
  echo
  if [ ! -s "$2" ]; then echo "Nothing was measured."; status=1; return; fi
  echo "| object | text | data | bss |"
  echo "| --- | ---: | ---: | ---: |"
  sort -k2,2nr -k1,1 "$2" | awk '{ printf("| %s | %d | %d | %d |\n", $1, $2, $3, $4); t += $2; d += $3; b += $4 }
    END { printf("| **total** | **%d** | **%d** | **%d** |\n", t, d, b) }'
  total=$(awk '{ t += $2 } END { print t + 0 }' "$2")
  data=$(awk '{ d += $3 } END { print d + 0 }' "$2")
  codec=$(awk '$1 ~ /^(cobs|crc32|packet|packet_parse|packet_put)$/ { t += $2 } END { print t + 0 }' "$2")
  echo
  echo "| part | text | budget | |"
  echo "| --- | ---: | ---: | --- |"
  check "whole core" "$total" "$core_budget"
  check "frame and packet codec" "$codec" "$codec_budget"
  if [ "$data" -gt 0 ]; then echo; echo "Note: the core has $data bytes of .data; spec.md section 13 says no .data."; fi
  echo
}

host_rows() { # OUT
  local clang="${CLANG:-clang}" f o objs=() size
  if [ -n "${SIZE:-}" ]; then read -r -a size <<< "$SIZE"
  elif xcrun -f llvm-size > /dev/null 2>&1; then size=(xcrun llvm-size)
  elif command -v llvm-size > /dev/null 2>&1; then size=(llvm-size)
  else echo "no llvm-size (xcrun llvm-size or llvm-size) and SIZE is not set" >&2; exit 2; fi
  while IFS= read -r f; do
    o="$work/$(basename "${f%.c}").o"
    [ ! -e "$o" ] || { echo "two sources named $(basename "$f")" >&2; exit 2; }
    "$clang" -target armv7m-none-eabi -ffreestanding -Os -std=c11 -DTPP_LINK_COUNTERS="${COUNTERS:-1}" -I src -c "$f" -o "$o"
    objs+=("$o")
  done < <(find src/tpp -name '*.c' | sort)
  "${size[@]}" -B "${objs[@]}" | parse > "$1"
}

bazel_rows() { # CONFIG OUT
  local bz="${BAZEL:-bazelisk}" label archives size_bin root
  case "$1" in
    cortex_m4 | cortex_m4f) label=@arm_none_eabi//:size ;;
    rv32imc) label=@riscv_none_elf//:size ;;
    *) echo "unknown config $1 (cortex_m4, cortex_m4f, rv32imc)" >&2; exit 2 ;;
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
}

if [ "$#" -eq 0 ]; then echo "usage: size_report.sh --host | CONFIG..." >&2; exit 2; fi
if [ "$1" = "--host" ]; then
  host_rows "$work/host.rows"
  echo "Host clang (clang -target armv7m-none-eabi -ffreestanding -Os), not the CI toolchain."
  echo
  report "host clang armv7m, TPP_LINK_COUNTERS=${COUNTERS:-1}" "$work/host.rows"
else
  for config in "$@"; do
    bazel_rows "$config" "$work/$config.rows"
    report "$config" "$work/$config.rows"
  done
fi
exit "$status"
