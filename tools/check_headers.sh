#!/usr/bin/env bash
# Compiles every public header of a member on its own as C11, C17, C23 and C++20 with the strict warning set
# (-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow, as errors). Uses the host compiler.
# The headers (HEADERS, relative to MEMBER/include) come from MEMBER/checks.conf.
# Usage: check_headers.sh MEMBER [ROOT]   (ROOT holds MEMBER; default: the repository)
set -euo pipefail

member="${1:?usage: check_headers.sh MEMBER [ROOT]}"
root="${2:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}}"
# shellcheck disable=SC1090
. "$root/$member/checks.conf"
cc="${CC:-cc}"
cxx="${CXX:-c++}"
headers=("${HEADERS[@]}")
warn=(-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow -Werror)

status=0
for h in "${headers[@]}"; do
  for std in c11 c17 c23; do
    if ! printf '#include "%s"\n' "$h" | "$cc" -x c -std="$std" -I"$root/$member/include" "${warn[@]}" -fsyntax-only - 2>&1; then
      echo "FAIL: ${h#tpp/} as $std"; status=1
    fi
  done
  if ! printf '#include "%s"\n' "$h" | "$cxx" -x c++ -std=c++20 -I"$root/$member/include" "${warn[@]}" -fsyntax-only - 2>&1; then
    echo "FAIL: ${h#tpp/} as c++20"; status=1
  fi
done
[ "$status" -eq 0 ] && echo "PASS: ${#headers[@]} headers compile as C11, C17, C23 and C++20"
exit "$status"
