#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when an include points up (runtime-cpp #33, rule 4). The members are layers: link includes nothing of updates or firmware, updates includes only link, firmware
# may include both. Inside firmware, the library of a module (its include/ and src/) includes only the modules before it in firmware/modules.cmake (docs/layout.md); its tests
# link the whole library, so they may use any module, but no member above their own. An include names its member by its path:
# tpp/link*, link/... are link's; tpp/updates/..., updates/... are updates'; tpp/firmware*, tpp/hw*, tpp/ctl/..., firmware/... are firmware's (tpp/firmware/<module>/
# names a module). Every #include "..." and #include <...> of a .c, .h, .cc, .cpp or .hpp file of a member counts; generated copies (golden/) are generated code and
# have their own rule, so they are left out.
# Usage: tools/check_layers.sh [ROOT]      ROOT is the repository (default: this one) or a file of its root, such as MODULE.bazel (the Bazel test gives that,
#        and the script finds the real directory behind the link of the runfiles, as check_members.sh does). tools/check_layers.sh --self-test (a copy with one include that points up must fail, and the clean copy must pass)
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ "${1:-}" = --self-test ]; then
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  mkdir -p "$work/link/src" "$work/updates/src" "$work/firmware/parts/src" "$work/firmware/core/src"
  echo 'set(TPP_FW_MODULES common parts core)' > "$work/firmware/modules.cmake"
  printf '#include "tpp/link.h"\n' > "$work/updates/src/a.c"
  printf '#include "tpp/firmware/parts/parts.hpp"\n#include "tpp/updates/updates.h"\n' > "$work/firmware/core/src/b.cpp"
  bash "$here/check_layers.sh" "$work" > /dev/null || { echo "FAIL: self-test: a clean tree failed"; exit 1; }
  for bad in "link/src/up.c|tpp/updates/updates.h" "updates/src/up.c|tpp/firmware.hpp" "firmware/parts/src/up.cpp|tpp/firmware/core/runner.hpp"; do
    printf '#include "%s"\n' "${bad#*|}" > "$work/${bad%%|*}"
    if bash "$here/check_layers.sh" "$work" > /dev/null; then echo "FAIL: self-test: ${bad%%|*} includes ${bad#*|} and the check passed"; exit 1; fi
    rm "$work/${bad%%|*}"
  done
  echo "PASS: self-test: a clean tree passes, and each of 3 includes that point up fails"
  exit 0
fi

root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$here/.." && pwd)}}"
if [ -f "$root" ]; then
  link="$root"
  while [ -L "$link" ]; do
    dir=$(cd "$(dirname "$link")" && pwd)
    link=$(readlink "$link")
    case "$link" in /*) ;; *) link="$dir/$link" ;; esac
  done
  root=$(cd "$(dirname "$link")" && pwd -P)
fi
cd "$root"
modules=$(sed -nE 's/^set\(TPP_FW_MODULES (.*)\)$/\1/p' firmware/modules.cmake 2> /dev/null || true)

# member_of PATH: the member an include path names, or nothing for a system or third-party header.
member_of() {
  case "$1" in
    tpp/link* | link/*) echo link ;;
    tpp/updates/* | updates/*) echo updates ;;
    tpp/firmware* | tpp/hw* | tpp/ctl/* | firmware/*) echo firmware ;;
  esac
}
# rank MODULE: its place in firmware/modules.cmake (1 is the bottom), or 0 for a folder that is no module of the list.
rank() {
  local i=0 m
  for m in $modules; do i=$((i + 1)); [ "$m" = "$1" ] && { echo "$i"; return; }; done
  echo 0
}

status=0
files=0
while IFS= read -r f; do
  files=$((files + 1))
  from=${f%%/*}
  mod=""
  if [ "$from" = firmware ]; then
    case "$(echo "$f" | cut -d/ -f3)" in include | src) mod=$(echo "$f" | cut -d/ -f2) ;; esac
  fi
  while IFS= read -r inc; do
    to=$(member_of "$inc")
    [ -n "$to" ] || continue
    case "$from>$to" in
      link\>updates | link\>firmware | updates\>firmware)
        echo "FAIL: $f includes $inc: $from may not include $to"; status=1 ;;
    esac
    if [ "$from>$to" = "firmware>firmware" ] && [[ "$inc" =~ ^tpp/firmware/([a-z_]+)/ ]]; then
      target=${BASH_REMATCH[1]}
      rf=0; [ -z "$mod" ] || rf=$(rank "$mod")
      rt=$(rank "$target")
      if [ "$rf" -gt 0 ] && [ "$rt" -gt "$rf" ]; then
        echo "FAIL: $f includes $inc: the module $mod may not include $target, which is above it in firmware/modules.cmake"; status=1
      fi
    fi
  done < <(sed -nE 's/^[[:space:]]*#[[:space:]]*include[[:space:]]*["<]([^">]+)[">].*/\1/p' "$f")
done < <(find link updates firmware \( -name golden -o -name target -o -name 'bazel-*' \) -prune -o -type f \
           \( -name '*.c' -o -name '*.h' -o -name '*.cc' -o -name '*.cpp' -o -name '*.hpp' \) -print 2> /dev/null | sort)
[ "$files" -gt 0 ] || { echo "FAIL: no source found under $root: the check would pass for nothing"; exit 1; }
[ "$status" -eq 0 ] && echo "PASS: $files files, no include points up (link < updates < firmware, and the firmware modules in their order)"
exit "$status"
