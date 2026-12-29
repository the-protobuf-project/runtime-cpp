#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Shared by the build scripts of the boards (link/platforms/boards/<board>/build.sh): sourced, never run on its own. It holds what the three scripts do alike: find a tool
# or fail with status 3 naming it, make the output directory, run one build and keep its log, and count what an image holds into the table that every script ends with.
# Nothing here knows a path of a machine: every location comes from the environment of the caller, and nothing is downloaded.

tpp_boards=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
tpp_repo=$(cd "$tpp_boards/../../.." && pwd -P) # runtime-cpp: link/platforms/boards is three folders below it
tpp_failed=0

# tpp_die STATUS MESSAGE...: says it on stderr and ends the script.
tpp_die() {
  local status=$1
  shift
  echo "build.sh: $*" >&2
  exit "$status"
}

# tpp_exe VARIABLE DEFAULT_NAME: the executable that $VARIABLE names (a path, or a name looked up on PATH; DEFAULT_NAME when it is empty) is put in VARIABLE; status 3 if none.
tpp_exe() {
  local want=${!1:-$2} found=""
  case "$want" in
    */*) [ -x "$want" ] && found=$want ;;
    *) found=$(command -v "$want" 2> /dev/null) || found="" ;;
  esac
  [ -n "$found" ] || tpp_die 3 "missing tool: $2 (set $1 to it, or put it on PATH)"
  printf -v "$1" %s "$found"
}

# tpp_dir VARIABLE WHAT [FILE]: $VARIABLE must name a directory (that holds FILE, when given); status 3 naming WHAT if not.
tpp_dir() {
  local dir=${!1:-}
  if [ -z "$dir" ] || [ ! -d "$dir" ] || { [ -n "${3:-}" ] && [ ! -e "$dir/$3" ]; }; then
    tpp_die 3 "missing tool: $2 (set $1 to its directory${3:+, which holds $3})"
  fi
}

# tpp_out DIRECTORY: the output directory of the script: made if it is not there, never inside the repository. Sets TPP_OUT to its absolute path.
tpp_out() {
  [ -n "${1:-}" ] || tpp_die 2 "usage: build.sh OUTPUT_DIRECTORY (outside the repository)"
  local probe=$1 # the nearest folder of the path that exists: if it is in the repository, nothing is made
  while [ ! -d "$probe" ]; do probe=$(dirname "$probe"); done
  case "$(cd "$probe" && pwd -P)/" in "$tpp_repo"/*) tpp_die 2 "the output directory must be outside the repository: $1" ;; esac
  mkdir -p "$1" || tpp_die 2 "cannot make $1"
  TPP_OUT=$(cd "$1" && pwd -P)
  : > "$TPP_OUT/table.tsv"
}

# tpp_step NAME COMMAND...: runs a command with its output in OUTPUT/NAME.log; false (and the end of the log on stderr) when it failed.
tpp_step() {
  local name=$1
  shift
  "$@" > "$TPP_OUT/$name.log" 2>&1 || { echo "build.sh: $name FAILED, last lines of $TPP_OUT/$name.log:" >&2; tail -20 "$TPP_OUT/$name.log" >&2; return 1; }
}

# tpp_ours MAPFILE: the bytes that the linker took from our archives (libtpp_link*.a: the runtime, its stack ports and drivers) into the image: the sizes of the input
# sections that have an address, in the part of the map after "Linker script and memory map" (what was discarded is listed before it).
tpp_ours() {
  awk '
    function hex(s,   i, c, n) { n = 0; s = tolower(substr(s, 3)); for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)) - 1; n = n * 16 + c } return n }
    function take(name, size, file) {   # the sections of the debugger, the compiler and the toolchain are in the map with an offset as address: not in the image
      if (file ~ /libtpp_link[A-Za-z0-9_]*\.a\(/ && name !~ /^\.(debug|comment|xt\.|xtensa|stab|note|gnu)/ && name !~ /attributes/) total += hex(size)
    }
    /^Linker script and memory map/ { on = 1; next }
    !on { next }
    pending && /^ +0x[0-9a-fA-F]+ +0x[0-9a-fA-F]+ / { take(name, $2, $3); pending = 0; next }
    /^ [^ ]+ *$/ { name = $1; pending = 1; next }
    /^ [^ ]+ +0x[0-9a-fA-F]+ +0x[0-9a-fA-F]+ / { take($1, $3, $4); pending = 0; next }
    { pending = 0 }
    END { print total + 0 }' "$1"
}

# tpp_sum SIZE_TOOL ELF REGEX: the bytes of the sections of "size -A" whose names match the regex.
tpp_sum() {
  "$1" -A "$2" | awk -v re="$3" '$1 ~ re { n += $2 } END { print n + 0 }'
}

# tpp_record NAME ELF MAP SIZE_TOOL [TEXT_RE DATA_RE RAM_RE]: one row of the table. text, data and the static RAM (data + bss) are the Berkeley columns of the size tool,
# unless a regex of section names is given for one of them: a linker script that places its sections in ways the Berkeley rule does not know (an ESP-IDF image has
# link-time dummy sections in its bss that take no memory; the Pico SDK keeps its stacks in sections that the rule counts as flash) needs the names.
tpp_record() {
  local name=$1 elf=$2 map=$3 size=$4 text data bss ram
  read -r text data bss < <("$size" "$elf" | awk 'NR == 2 { print $1, $2, $3 }')
  ram=$((data + bss))
  [ -z "${5:-}" ] || text=$(tpp_sum "$size" "$elf" "$5")
  [ -z "${6:-}" ] || data=$(tpp_sum "$size" "$elf" "$6")
  [ -z "${7:-}" ] || ram=$(tpp_sum "$size" "$elf" "$7")
  printf '%s\t%s\t%s\t%s\t%s\n' "$name" "$text" "$data" "$ram" "$(tpp_ours "$map")" >> "$TPP_OUT/table.tsv"
}

# tpp_fail_row NAME: a project that did not build is in the table, so that nobody reads a short table as a complete one.
tpp_fail_row() {
  printf '%s\tFAILED\t-\t-\t-\n' "$1" >> "$TPP_OUT/table.tsv"
  tpp_failed=1
}

# tpp_finish: prints the table (bytes) and ends the script: non-zero when a build failed.
tpp_finish() {
  echo
  awk -F'\t' 'BEGIN { printf "%-34s %10s %10s %12s %10s\n", "project", "text", "data", "static RAM", "ours" }
    { printf "%-34s %10s %10s %12s %10s\n", $1, $2, $3, $4, $5 }' "$TPP_OUT/table.tsv"
  echo "bytes. text: code and constants; data: initialised data (also in flash); static RAM: data + bss + reserved stacks and heap; ours: the input sections of libtpp_link*.a in the map"
  exit "$tpp_failed"
}
