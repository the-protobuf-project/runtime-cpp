#!/usr/bin/env bash
# Fails when a static archive references malloc, calloc, realloc, free or
# operator new (undefined symbols in the archive, read with nm).
# Usage: check_no_alloc.sh [ARCHIVE.a ...]    Set NM to use a cross nm.
# With archives, exactly those are checked. With none, the core archives are
# checked: every .a under bazel-bin/src/tpp of the repository (build //src/tpp:all
# first). The C++ fuzz harnesses (bazel-bin/fuzz), the host tools and the tests
# are not the core and may allocate, so they are not part of the default.
set -euo pipefail

nm_tool="${NM:-nm}"
root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
if [ "$#" -eq 0 ]; then
  set -- "$root"/bazel-bin/src/tpp/*.a
  if [ ! -e "$1" ]; then
    echo "no core archives in $root/bazel-bin/src/tpp: run bazel build //src/tpp:all, or give the archives" >&2
    exit 2
  fi
fi

# A leading underscore (Mach-O) is optional. _Znwm, _Znam and friends are
# operator new; the sized and aligned forms start with _Zn[wa] as well.
pattern='^_?(malloc|calloc|realloc|free|aligned_alloc|posix_memalign)$|^_?_Zn[wa]'

status=0
for archive in "$@"; do
  refs=$("$nm_tool" -u "$archive" 2>/dev/null | awk 'NF { print $NF }' | grep -E "$pattern" || true)
  if [ -n "$refs" ]; then
    echo "FAIL: $archive references allocation: $(echo "$refs" | sort -u | tr '\n' ' ')"
    status=1
  else
    echo "PASS: $archive references no allocation"
  fi
done
exit "$status"
