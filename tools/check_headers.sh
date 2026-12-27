#!/usr/bin/env bash
# Compiles every public header of a member on its own as C11, C17, C23 and C++20 with the strict warning set
# (-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow, as errors). Uses the host compiler.
# The headers (HEADERS, relative to MEMBER/include) come from MEMBER/checks.conf.
# Then the sweep: EVERY header under MEMBER/include (found, not listed: a header that a public header includes must be there, not in src/),
# compiled with ONLY MEMBER/include on the include path, as C11 and C++20 (.hpp as C++20 only), once for each of the 0/1 build options
# of HEADER_OPTIONS in checks.conf set to 0 and to 1. A consumer with only include/ on its path (CMake, ESP-IDF, PlatformIO, a generator) builds that way.
# Usage: check_headers.sh MEMBER [ROOT]   (ROOT holds MEMBER; default: the repository)
set -euo pipefail

member="${1:?usage: check_headers.sh MEMBER [ROOT]}"
root="${2:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
cc="${CC:-cc}"
cxx="${CXX:-c++}"
warn=(-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow -Werror)

status=0
for h in "${HEADERS[@]}"; do
  for std in c11 c17 c23; do
    if ! printf '#include "%s"\n' "$h" | "$cc" -x c -std="$std" -I"$root/$member/include" "${warn[@]}" -fsyntax-only - 2>&1; then
      echo "FAIL: ${h#tpp/} as $std"; status=1
    fi
  done
  if ! printf '#include "%s"\n' "$h" | "$cxx" -x c++ -std=c++20 -I"$root/$member/include" "${warn[@]}" -fsyntax-only - 2>&1; then
    echo "FAIL: ${h#tpp/} as c++20"; status=1
  fi
done
[ "$status" -eq 0 ] && echo "PASS: ${#HEADERS[@]} headers compile as C11, C17, C23 and C++20"

# The sweep over everything in include/, with that folder alone on the include path (a typedef follows the include: a header of macros only is an empty unit). Without -Wpadded: the layout of the internal structs is the business of the state checks.
warn=(-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
all=()
while IFS= read -r f; do all+=("${f#"$root/$member/include/"}"); done < <(find -L "$root/$member/include" -type f \( -name '*.h' -o -name '*.hpp' \) | sort)
[ "${#all[@]}" -gt 0 ] || { echo "FAIL: no header found under $member/include: the sweep would pass for nothing"; exit 1; }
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
        if ! printf '#include "%s"\ntypedef int tpp_unit_;\n' "$h" | "$cc" -x c -std=c11 -I"$root/$member/include" ${def[@]+"${def[@]}"} "${warn[@]}" -fsyntax-only - 2>&1; then
          echo "FAIL: $h alone, only include/ on the path, C11, ${combo:-no option}"; status=1
        fi ;;
    esac
    if ! printf '#include "%s"\ntypedef int tpp_unit_;\n' "$h" | "$cxx" -x c++ -std=c++20 -I"$root/$member/include" ${def[@]+"${def[@]}"} "${warn[@]}" -fsyntax-only - 2>&1; then
      echo "FAIL: $h alone, only include/ on the path, C++20, ${combo:-no option}"; status=1
    fi
  done
done
[ "$status" -eq 0 ] && echo "PASS: ${#all[@]} headers of include/ compile alone with only include/ on the path (${runs} runs, each build option at 0 and 1)"
exit "$status"
