#!/usr/bin/env bash
# Deepest stack use of the C core per public entry point, as a Markdown table, from clang's -fstack-usage (the frame of each
# function, pushed registers and return address included) and the call graph read from the relocations of the objects.
# Every .c under src/tpp is compiled with -ffunction-sections, so each function is its own section and each call is a
# relocation. A R_ARM_THM_CALL adds the frame of the caller; a tail call (R_ARM_THM_JUMP24 or JUMP19) does not: the caller's
# frame is gone when it jumps (shown as "~" in the path). Calls through function pointers are not relocations: the
# application's callbacks are left out, so a figure is the library's own frames, including the frame of the function
# that calls the callback. memcpy and memset count as 0 bytes (a libc leaf; newlib-nano and picolibc use 0 to 16).
# The call graph must have no cycle (the script says so and exits 1 when it has one).
# The entry points are the functions declared in src/tpp/link/functions.h.
# Usage: tools/stack_report.sh [SRC_ROOT]   SRC_ROOT is a directory that holds tpp/ (default: src of this repository); bazel run //tools:stack_report.
# Environment: CLANG (default clang), OBJDUMP and NM (default: xcrun llvm-objdump and llvm-nm, else the same on the path),
#              OPT (default -Os), CFLAGS (more compile flags, e.g. -DTPP_LINK_COUNTERS=0), COUNTERS (default 1).
# The exit status is 1 when the graph has a cycle or nothing was measured. Host clang for armv7m, not the CI toolchain:
# the figures change with the compiler.
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
src="${1:-$root/src}"
clang="${CLANG:-clang}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

tool() { # NAME OVERRIDE: the override if it is set, else llvm-NAME from xcrun or from the path
  if [ -n "${2:-}" ]; then echo "$2"
  elif xcrun -f "llvm-$1" > /dev/null 2>&1; then echo "xcrun llvm-$1"
  else echo "llvm-$1"; fi
}
read -r -a objdump <<< "$(tool objdump "${OBJDUMP:-}")"
read -r -a nm <<< "$(tool nm "${NM:-}")"

# Compile every source of the core, one object per source.
compile_all() {
  local f b
  while IFS= read -r f; do
    b=$(basename "${f%.c}")
    [ ! -e "$work/$b.o" ] || { echo "two sources named $b.c" >&2; exit 2; }
    # shellcheck disable=SC2086
    "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 "${OPT:--Os}" -ffunction-sections -fstack-usage \
      -DTPP_LINK_COUNTERS="${COUNTERS:-1}" ${CFLAGS:-} -I "$src" -c "$f" -o "$work/$b.o"
  done < <(find "$src/tpp" -name '*.c' | sort)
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
grep -o 'tpp_link_[a-z_0-9]*(' "$src/tpp/link/functions.h" | tr -d '(' | sort -u > "$work/entries.txt"
if [ ! -s "$work/frames.txt" ] || [ ! -s "$work/entries.txt" ]; then echo "Nothing was measured." >&2; exit 1; fi

# depth(f) = max(frame(f), frame(f) + depth(g) for a call, depth(g) for a tail call); path(f) is the deepest path.
status=0
awk '
  function show(n) { sub(/^[a-z_0-9]+:/, "", n); sub(/^tpp_link_/, "", n); return n }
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
echo "Stack of the C core per entry point (bytes, host clang armv7m ${OPT:--Os}, callbacks excluded)."
echo
echo '| entry point | bytes | deepest path ("~" is a tail call: that frame does not add) |'
echo "| --- | ---: | --- |"
cat "$work/rows.txt"
exit "$status"
