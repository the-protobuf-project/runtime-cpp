#!/usr/bin/env bash
# Compiles every public header on its own as C11, C17, C23 and C++20 with the strict warning set
# (-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow, as errors). Uses the host compiler.
# Usage: check_headers.sh [ROOT]   (ROOT holds src/tpp; default: the repository)
set -euo pipefail

root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}}"
cc="${CC:-cc}"
cxx="${CXX:-c++}"
headers=(link.h link_typed.h link_transport.h link/codes.h link/types.h link/functions.h link/transport.h)
warn=(-Wall -Wextra -Wpedantic -Wpadded -Wconversion -Wshadow -Werror)

status=0
for h in "${headers[@]}"; do
  for std in c11 c17 c23; do
    if ! printf '#include "tpp/%s"\n' "$h" | "$cc" -x c -std="$std" -I"$root/src" "${warn[@]}" -fsyntax-only - 2>&1; then
      echo "FAIL: $h as $std"; status=1
    fi
  done
  if ! printf '#include "tpp/%s"\n' "$h" | "$cxx" -x c++ -std=c++20 -I"$root/src" "${warn[@]}" -fsyntax-only - 2>&1; then
    echo "FAIL: $h as c++20"; status=1
  fi
done
[ "$status" -eq 0 ] && echo "PASS: ${#headers[@]} headers compile as C11, C17, C23 and C++20"
exit "$status"
