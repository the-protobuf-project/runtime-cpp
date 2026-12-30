#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Deepest stack use of the C core per public entry point, as a Markdown table, from -fstack-usage (the frame of each
# function, pushed registers and return address included) and the call graph read from the relocations of the objects.
# With --cross CONFIG the compiler is the CI toolchain's GCC (arm-none-eabi-gcc for cortex_m4, cortex_m4f, cortex_m0plus and cortex_m33, riscv-none-elf-gcc
# for rv32imc and rv32imac) with the machine flags of link/bazel/defs.bzl, -Os -ffreestanding -ffunction-sections as in .bazelrc.
# Every .c under CORE_SRC is compiled with -ffunction-sections, so each function is its own section and each call is a
# relocation. A R_ARM_THM_CALL adds the frame of the caller; a tail call (R_ARM_THM_JUMP24 or JUMP19) does not: the caller's
# frame is gone when it jumps (shown as "~" in the path). Calls through function pointers are not relocations: the
# application's callbacks are left out, so a figure is the library's own frames, including the frame of the function
# that calls the callback. memcpy and memset count as 0 bytes (a libc leaf; newlib-nano and picolibc use 0 to 16).
# The call graph must have no cycle (the script says so and exits 1 when it has one).
# The entry points are the functions of STACK_ENTRIES that start with STACK_PREFIX; the sources, the include roots and the
# counters macro (CORE_SRC, CORE_INCLUDES, CORE_COUNTERS) are the member's: MEMBER/checks.conf.
# On RISC-V a call and a tail call have the same relocation (R_RISCV_CALL); the script reads the instruction before it:
# auipc t1 (or a jal x0) is a tail call, auipc ra is a call.
# Usage: tools/stack_report.sh [--cross CONFIG] MEMBER;   bazel run //tools:stack_report -- MEMBER. --cross runs bazelisk once to get the toolchain: a machine that has not fetched it
# (CI, a fresh clone) downloads it, one that has it in its Bazel cache does not.
# Environment: CLANG (default clang; the compiler of --host mode), BAZEL (default bazelisk), OBJDUMP and NM (default: xcrun
#              llvm-objdump and llvm-nm, else the same on the path; with --cross, the toolchain's own),
#              OPT (default -Os), CFLAGS (more compile flags, e.g. -DTPP_LINK_COUNTERS=0), COUNTERS (the CORE_COUNTERS macro, default 1).
# The deepest entry point is held to the budget of STACK_BUDGETS (checks.conf, spec.md section 13) for CONFIG; the host run has none. BUDGET_PERCENT (default 100) scales it:
# 85 is the negative control, the run must then fail.
# The exit status is 1 when the graph has a cycle, nothing was measured or the stack is over the budget. Without --cross it is the host clang for armv7m,
# not the CI toolchain: the figures change with the compiler.
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cross=""
if [ "${1:-}" = "--cross" ]; then cross="${2:?--cross needs a config (cortex_m4, cortex_m4f, cortex_m0plus, cortex_m33, rv32imc, rv32imac)}"; shift 2; fi
member="${1:?usage: stack_report.sh [--cross CONFIG] MEMBER}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
includes=()
for i in "${CORE_INCLUDES[@]}"; do includes+=(-I "$root/$i"); done
clang="${CLANG:-clang}"
target_flags=(-target armv7m-none-eabi)
arch=arm
label="host clang armv7m"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

tool() { # NAME OVERRIDE: the override if it is set, else llvm-NAME from xcrun or from the path
  if [ -n "${2:-}" ]; then echo "$2"
  elif xcrun -f "llvm-$1" > /dev/null 2>&1; then echo "xcrun llvm-$1"
  else echo "llvm-$1"; fi
}
read -r -a objdump <<< "$(tool objdump "${OBJDUMP:-}")"
read -r -a nm <<< "$(tool nm "${NM:-}")"

# --cross: the GCC of the Bazel toolchain, found in the output base after one build of its gcc target.
if [ -n "$cross" ]; then
  bz="${BAZEL:-bazelisk}"
  case "$cross" in
    cortex_m4) repo=arm_none_eabi; prefix=arm-none-eabi; target_flags=(-mcpu=cortex-m4 -mthumb -mfloat-abi=soft) ;;
    cortex_m4f) repo=arm_none_eabi; prefix=arm-none-eabi; target_flags=(-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16) ;;
    cortex_m0plus) repo=arm_none_eabi; prefix=arm-none-eabi; target_flags=(-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft) ;;
    cortex_m33) repo=arm_none_eabi; prefix=arm-none-eabi; target_flags=(-mcpu=cortex-m33 -mthumb -mfloat-abi=soft) ;;
    rv32imc) repo=riscv_none_elf; prefix=riscv-none-elf; arch=riscv; target_flags=(-march=rv32imc -mabi=ilp32) ;;
    rv32imac) repo=riscv_none_elf; prefix=riscv-none-elf; arch=riscv; target_flags=(-march=rv32imac -mabi=ilp32) ;;
    *) echo "unknown config $cross (cortex_m4, cortex_m4f, cortex_m0plus, cortex_m33, rv32imc, rv32imac)" >&2; exit 2 ;;
  esac
  (cd "$root/$member" && "$bz" build "@$repo//:gcc" >&2) # the member's Bazel workspace, which declares the toolchains
  base=$(cd "$root/$member" && "$bz" info output_base 2> /dev/null)
  tcdir=$(find "$base"/external -maxdepth 1 -type d -name "*+$repo"_'*' | grep -v '_config_repo' | head -n 1)
  [ -x "$tcdir/bin/$prefix-gcc" ] || { echo "no $prefix-gcc under $base/external" >&2; exit 2; }
  clang="$tcdir/bin/$prefix-gcc"
  objdump=("$tcdir/bin/$prefix-objdump")
  nm=("$tcdir/bin/$prefix-nm")
  label="$("$clang" --version | head -n 1) $cross"
fi

# Compile every source of the core, one object per source.
compile_all() {
  local f b
  while IFS= read -r f; do
    b=$(basename "${f%.c}")
    [ ! -e "$work/$b.o" ] || { echo "two sources named $b.c" >&2; exit 2; }
    # shellcheck disable=SC2086
    "$clang" "${target_flags[@]}" -ffreestanding -std=c11 "${OPT:--Os}" -ffunction-sections -fstack-usage \
      -D"$CORE_COUNTERS"="${COUNTERS:-1}" ${CFLAGS:-} "${includes[@]}" -c "$f" -o "$work/$b.o"
  done < <(find "$root/$CORE_SRC" -name '*.c' | sort)
}

# graph OBJECT: appends the frames ("function bytes") and the calls ("caller callee call|tail") of one object to
# frames.txt and calls.txt. A static function is named "object:function", so equal names in two files do not meet.
graph() {
  local b
  b=$(basename "${1%.o}")
  "${nm[@]}" "$1" | awk '$2 == "t" || $2 == "T" { print $2, $3 }' > "$work/$b.sym"
  [ -e "$work/$b.su" ] || return 0 # an object with no function (a source that the build options leave empty) has no .su
  awk -F'\t' -v b="$b" -v symfile="$work/$b.sym" -v out="$work/frames.txt" '
    BEGIN { while ((getline l < symfile) > 0) { split(l, p, " "); local[p[2]] = (p[1] == "t") } }
    { n = $1; sub(/^.*:[0-9]+:/, "", n); print ((n in local && local[n]) ? b ":" n : n), $2 >> out }
  ' "$work/$b.su"
  if [ "$arch" = riscv ]; then
    # objdump -dr: the instruction line, then its relocation line. auipc t1 (or jal x0 / j) before it is a tail call.
    "${objdump[@]}" -dr "$1" | awk -v b="$b" -v symfile="$work/$b.sym" -v out="$work/calls.txt" '
      BEGIN { while ((getline l < symfile) > 0) { split(l, p, " "); local[p[2]] = (p[1] == "t") } }
      function key(n) { return (n in local && local[n]) ? b ":" n : n }
      /^Disassembly of section \.text\./ { s = $0; sub(/^Disassembly of section \.text\./, "", s); sub(/:$/, "", s); from = key(s); next }
      /^Disassembly of section/ { from = ""; next }
      $2 ~ /^R_RISCV_(CALL|CALL_PLT|JAL)$/ && from != "" && $1 ~ /:$/ {
        tail = (prev ~ /auipc[ \t]+t[0-6],/ || prev ~ /(jal|j)[ \t]+(zero,)?[^,]*$/ && prev !~ /jal[ \t]+ra/)
        print from, key($3), (tail ? "tail" : "call") >> out; next }
      $1 ~ /:$/ && NF >= 3 { prev = $0 }
    '
    return 0
  fi
  "${objdump[@]}" -r "$1" | awk -v b="$b" -v symfile="$work/$b.sym" -v out="$work/calls.txt" '
    BEGIN { while ((getline l < symfile) > 0) { split(l, p, " "); local[p[2]] = (p[1] == "t") } }
    function key(n) { return (n in local && local[n]) ? b ":" n : n }
    /^RELOCATION RECORDS FOR \[\.text\./ { s = $0; sub(/^.*\[\.text\./, "", s); sub(/\].*$/, "", s); from = key(s); next }
    /^RELOCATION RECORDS/ { from = ""; next }
    from != "" && $2 ~ /^R_ARM_THM_(CALL|JUMP24|JUMP19)$/ { print from, key($3), ($2 == "R_ARM_THM_CALL" ? "call" : "tail") >> out }
  '
}

compile_all
: > "$work/frames.txt"
: > "$work/calls.txt"
for o in "$work"/*.o; do graph "$o"; done
grep -o "${STACK_PREFIX}[a-z_0-9]*(" "$root/$STACK_ENTRIES" | tr -d '(' | sort -u > "$work/entries.txt"
if [ ! -s "$work/frames.txt" ] || [ ! -s "$work/entries.txt" ]; then echo "Nothing was measured." >&2; exit 1; fi

# depth(f) = max(frame(f), frame(f) + depth(g) for a call, depth(g) for a tail call); path(f) is the deepest path.
status=0
awk -v prefix="$STACK_PREFIX" '
  function show(n) { sub(/^[a-z_0-9]+:/, "", n); sub("^" prefix, "", n); return n }
  function depth(f,   i, g, d, best, bestpath, k) {
    if (f in memo) return memo[f]
    if (f in onpath) { cyc = cyc " " f; return 0 }
    onpath[f] = 1
    best = (f in frame) ? frame[f] : 0
    bestpath = show(f) "(" best ")"
    for (i = 1; i <= ncall[f]; i++) {
      g = callee[f, i]
      if (!(g in frame)) continue
      d = depth(g)
      if (kind[f, i] == "tail") { if (d > best) { best = d; bestpath = show(f) "~" path[g] } }
      else if (frame[f] + d > best) { best = frame[f] + d; bestpath = show(f) "(" frame[f] ") > " path[g] }
    }
    delete onpath[f]
    path[f] = bestpath
    return memo[f] = best
  }
  FILENAME == ARGV[1] { frame[$1] = $2; next }
  FILENAME == ARGV[2] { n = ++ncall[$1]; callee[$1, n] = $2; kind[$1, n] = $3; next }
  { e = $1; d = depth(e); printf("| %s | %d | %s |\n", show(e), d, path[e]); if (d > max) { max = d; who = show(e) } }
  END { printf("\n| deepest | %d | %s |\n", max, who); if (cyc != "") { print "CYCLE in the call graph:" cyc; exit 1 } }
' "$work/frames.txt" "$work/calls.txt" "$work/entries.txt" > "$work/rows.txt" || status=$?
echo "Stack of the C core per entry point (bytes, $label ${OPT:--Os}, callbacks excluded)."
echo
echo '| entry point | bytes | deepest path ("~" is a tail call: that frame does not add) |'
echo "| --- | ---: | --- |"
cat "$work/rows.txt"
# The budget of this config: the deepest figure against the first STACK_BUDGETS entry whose regex matches.
budgets=()
if [[ -n "${STACK_BUDGETS+x}" ]]; then budgets=("${STACK_BUDGETS[@]}"); fi
deepest=$(awk -F'|' '$2 ~ /^ *deepest *$/ { print $3 + 0 }' "$work/rows.txt")
for b in ${budgets[@]+"${budgets[@]}"}; do
  IFS='|' read -r bytes re <<< "$b"
  [[ "${cross:-host}" =~ $re ]] || continue
  bytes=$((bytes * ${BUDGET_PERCENT:-100} / 100))
  verdict=ok
  if [ "$deepest" -gt "$bytes" ]; then verdict="OVER BUDGET"; status=1; fi
  echo
  echo "| stack | deepest | budget | headroom | |"
  echo "| --- | ---: | ---: | ---: | --- |"
  echo "| ${cross:-host} | $deepest | $bytes | $((bytes - deepest)) | $verdict |"
  break
done
exit "$status"
