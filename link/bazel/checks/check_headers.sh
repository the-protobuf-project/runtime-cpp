#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Compiles every public header of a member on its own as C11, C17, C23 and C++20 with the strict warning set
# (-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow, as errors). Uses the host compiler.
# The headers (HEADERS, relative to MEMBER/include) come from MEMBER/checks.conf.
# Then the sweep: EVERY header under MEMBER/include (found, not listed: a header that a public header includes must be there, not in src/),
# compiled with ONLY MEMBER/include on the include path, as C11 and C++20 (.hpp as C++20 only), once for each of the 0/1 build options
# of HEADER_OPTIONS in checks.conf set to 0 and to 1. A consumer with only include/ on its path (CMake, ESP-IDF, PlatformIO, a generator) builds that way.
# Then the same sweep as C++26 (clang++ -std=c++2c; g++ -std=gnu++26 as well when a g++ of version 14 or later is found, or TPP_GXX names one): C++26 refuses what C++20 only
# deprecates (arithmetic between two enumeration types), and ESP-IDF 6.1 builds as gnu++26. CXX26 names the clang++ (default clang++, which must exist). Only g++ saw that
# break (Apple clang 21 accepts it); a TPP_GXX that is no program fails the check, so that CI can insist on g++-14.
# A member with more than one include root (firmware: one per module) lists them, relative to MEMBER, in INCLUDE_DIRS of checks.conf (default: include); the sweep takes
# every header under each. A member whose headers include another member's (firmware includes link's) names those include roots, relative to ROOT, in USES_INCLUDES of checks.conf: every run has them.
# In a member's Bazel test link is another module: TPP_LINK_ROOT names a file of its root, and the roots of USES_INCLUDES find link/ there.
# Usage: check_headers.sh MEMBER [ROOT]   (ROOT holds MEMBER; default: the repository)
set -euo pipefail

member="${1:?usage: check_headers.sh MEMBER [ROOT]}"
root="${2:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)}}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
cc="${CC:-cc}"
cxx="${CXX:-c++}"
dirs=("${INCLUDE_DIRS[@]:-include}")
inc=()
for d in "${dirs[@]}"; do inc+=(-I"$root/$member/$d"); done
uses="$root"
if [ -n "${TPP_LINK_ROOT:-}" ]; then
  uses=$(mktemp -d)
  trap 'rm -rf "$uses"' EXIT
  ln -s "$(cd "$(dirname "$TPP_LINK_ROOT")" && pwd)" "$uses/link"
fi
for d in "${USES_INCLUDES[@]+"${USES_INCLUDES[@]}"}"; do inc+=(-I"$uses/$d"); done
warn=(-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow -Werror)

status=0
for h in "${HEADERS[@]}"; do
  for std in c11 c17 c23; do
    if ! printf '#include "%s"\n' "$h" | "$cc" -x c -std="$std" "${inc[@]}" "${warn[@]}" -fsyntax-only - 2>&1; then
      echo "FAIL: ${h#tpp/} as $std"; status=1
    fi
  done
  if ! printf '#include "%s"\n' "$h" | "$cxx" -x c++ -std=c++20 "${inc[@]}" "${warn[@]}" -fsyntax-only - 2>&1; then
    echo "FAIL: ${h#tpp/} as c++20"; status=1
  fi
done
[ "$status" -eq 0 ] && echo "PASS: ${#HEADERS[@]} headers compile as C11, C17, C23 and C++20"

# The sweep over everything in include/, with that folder alone on the include path (a typedef follows the include: a header of macros only is an empty unit). Without -Wpadded: the layout of the internal structs is the business of the state checks.
warn=(-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
all=()
for d in "${dirs[@]}"; do
  while IFS= read -r f; do all+=("${f#"$root/$member/$d/"}"); done < <(find -L "$root/$member/$d" -type f \( -name '*.h' -o -name '*.hpp' \) | sort)
done
[ "${#all[@]}" -gt 0 ] || { echo "FAIL: no header found under the include roots of $member: the sweep would pass for nothing"; exit 1; }
combos=()   # each option at 0 and at 1; one run as the build comes when there is none
for opt in "${HEADER_OPTIONS[@]+"${HEADER_OPTIONS[@]}"}"; do combos+=("$opt=0" "$opt=1"); done
[ "${#combos[@]}" -gt 0 ] || combos=("")
runs=0
for combo in "${combos[@]}"; do
  def=(); [ -n "$combo" ] && def=("-D$combo")
  for h in "${all[@]}"; do
    runs=$((runs + 1))
    case "$h" in
      *.h)
        if ! printf '#include "%s"\ntypedef int tpp_unit_;\n' "$h" | "$cc" -x c -std=c11 "${inc[@]}" ${def[@]+"${def[@]}"} "${warn[@]}" -fsyntax-only - 2>&1; then
          echo "FAIL: $h alone, only include/ on the path, C11, ${combo:-no option}"; status=1
        fi ;;
    esac
    if ! printf '#include "%s"\ntypedef int tpp_unit_;\n' "$h" | "$cxx" -x c++ -std=c++20 "${inc[@]}" ${def[@]+"${def[@]}"} "${warn[@]}" -fsyntax-only - 2>&1; then
      echo "FAIL: $h alone, only include/ on the path, C++20, ${combo:-no option}"; status=1
    fi
  done
done

# The C++26 sweep: each header alone, as above, with every compiler that can do it.
gxx="${TPP_GXX:-}"
if [ -z "$gxx" ]; then
  for c in g++-15 g++-14 g++; do
    command -v "$c" > /dev/null 2>&1 || continue
    grep -qi clang <<< "$("$c" --version 2> /dev/null)" && continue   # the g++ of macOS is clang
    [ "$("$c" -dumpversion 2> /dev/null | cut -d. -f1)" -ge 14 ] 2> /dev/null && { gxx=$c; break; }
  done
fi
[ -z "${TPP_GXX:-}" ] || command -v "$TPP_GXX" > /dev/null 2>&1 || { echo "FAIL: TPP_GXX=$TPP_GXX is not a program"; exit 1; }
clang26="${CXX26:-clang++}"
command -v "$clang26" > /dev/null 2>&1 || { echo "FAIL: no $clang26 for the C++26 sweep (set CXX26)"; exit 1; }
compilers=("$clang26|-std=c++2c"); [ -z "$gxx" ] || compilers+=("$gxx|-std=gnu++26")
names=(); for entry in "${compilers[@]}"; do names+=("${entry%%|*} ${entry##*|}"); done; names=("${names[@]##*/}")
runs26=0
for combo in "${combos[@]}"; do
  def=(); [ -n "$combo" ] && def=("-D$combo")
  for h in "${all[@]}"; do
    for entry in "${compilers[@]}"; do
      runs26=$((runs26 + 1))
      if ! printf '#include "%s"\ntypedef int tpp_unit_;\n' "$h" | "${entry%%|*}" -x c++ "${entry##*|}" "${inc[@]}" ${def[@]+"${def[@]}"} "${warn[@]}" -fsyntax-only - 2>&1; then
        echo "FAIL: $h alone, only include/ on the path, ${entry##*|} with ${entry%%|*}, ${combo:-no option}"; status=1
      fi
    done
  done
done
[ -n "$gxx" ] || echo "NOTE: no g++ of version 14 or later found: gnu++26 was not checked (only clang++ -std=c++2c)"
[ "$status" -eq 0 ] && echo "PASS: ${#all[@]} headers of include/ compile alone with only include/ on the path (${runs} runs as C11 and C++20, ${runs26} as C++26 with ${names[0]}${names[1]:+ and ${names[1]}})"
exit "$status"
