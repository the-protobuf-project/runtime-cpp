#!/usr/bin/env bash
# Fails when a static archive references malloc, calloc, realloc, free or
# operator new (undefined symbols in the archive, read with nm).
# Usage: check_no_alloc.sh ARCHIVE.a [...]    Set NM to use a cross nm.
set -euo pipefail

nm_tool="${NM:-nm}"
if [ "$#" -eq 0 ]; then
  echo "usage: check_no_alloc.sh ARCHIVE.a [...]" >&2
  exit 2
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
