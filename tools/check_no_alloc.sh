#!/usr/bin/env bash
# Fails when a static archive references malloc, calloc, realloc, free or
# operator new (undefined symbols in the archive, read with nm).
# Usage: check_no_alloc.sh [ARCHIVE.a ...]    Set NM to use a cross nm.
# With archives, exactly those are checked. With none, the core archives are
# checked: every .a under bazel-bin/MEMBER of the repository, for each member of
# tools/members.txt that has a checks.conf (build //MEMBER:all first). The fuzz harnesses, the drivers
# and the tests are not the core and may allocate, so they are not part of the default.
set -euo pipefail

nm_tool="${NM:-nm}"
root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
if [ "$#" -eq 0 ]; then
  while IFS= read -r m; do
    [ -f "$root/$m/checks.conf" ] || continue # a member without checks has no core to check
    for a in "$root/bazel-bin/$m"/*.a; do
      [ -e "$a" ] || { echo "no core archives in $root/bazel-bin/$m: run bazel build //$m:all, or give the archives" >&2; exit 2; }
      set -- "$@" "$a"
    done
  done < <("$root/tools/members.sh")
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
