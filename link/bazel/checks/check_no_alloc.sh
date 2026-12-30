#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when a static archive references malloc, calloc, realloc, free or
# operator new (undefined symbols in the archive, read with nm).
# Usage: check_no_alloc.sh [ARCHIVE.a ...]    Set NM to use a cross nm.
# With archives, exactly those are checked. With none, the core archives are
# checked: every .a under bazel-bin/MEMBER of the repository, and under each folder of NO_ALLOC_DIRS of its checks.conf (a small library beside the core, such as
# link/hub), for each member of tools/members.txt that has a checks.conf (build //MEMBER:all and those libraries first). The fuzz harnesses, the drivers
# and the tests are not the core and may allocate, so they are not part of the default.
set -euo pipefail

nm_tool="${NM:-nm}"
root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)}"
if [ "$#" -eq 0 ]; then
  while IFS= read -r m; do
    [ -f "$root/$m/checks.conf" ] || continue # a member without checks has no core to check
    dirs=("$m")
    # shellcheck disable=SC1090
    while IFS= read -r d; do [ -z "$d" ] || dirs+=("$d"); done < <(NO_ALLOC_DIRS=(); . "$root/$m/checks.conf"; printf '%s\n' "${NO_ALLOC_DIRS[@]+"${NO_ALLOC_DIRS[@]}"}")
    for d in "${dirs[@]}"; do
      for a in "$root/bazel-bin/$d"/*.a; do
        [ -e "$a" ] || { echo "no core archives in $root/bazel-bin/$d: run bazel build //$m:all and the libraries of NO_ALLOC_DIRS, or give the archives" >&2; exit 2; }
        set -- "$@" "$a"
      done
    done
  done < <("$root/tools/members.sh")
fi

# A leading underscore (Mach-O) is optional. _Znwm, _Znam and friends are
# operator new; the sized and aligned forms start with _Zn[wa] as well.
pattern='^_?(malloc|calloc|realloc|free|aligned_alloc|posix_memalign)$|^_?_Zn[wa]'

status=0
for archive in "$@"; do
  [ -f "$archive" ] || { echo "FAIL: $archive is not a file (a member name checks nothing: give bazel-bin/MEMBER/libMEMBER.a, or no argument)"; status=1; continue; }
  refs=$("$nm_tool" -u "$archive" 2>/dev/null | awk 'NF { print $NF }' | grep -E "$pattern" || true)
  if [ -n "$refs" ]; then
    echo "FAIL: $archive references allocation: $(echo "$refs" | sort -u | tr '\n' ' ')"
    status=1
  else
    echo "PASS: $archive references no allocation"
  fi
done
exit "$status"
