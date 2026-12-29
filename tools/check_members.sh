#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when tools/members.txt and the folders of the repository disagree: a folder of the root that has a BUILD.bazel or a
# CMakeLists.txt and is not tools/, docs/ or a listed member is a member that was never listed (the checks of CI would
# skip it); a listed member without its folder is a typo or a member that was removed.
# Usage: check_members.sh [ROOT]   ROOT is the repository (default: this one) or a file of its root, such as MODULE.bazel
#        (the Bazel test gives that, and the script finds the real directory behind the link of the runfiles).
set -euo pipefail

root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}}"
if [ -f "$root" ]; then
  link="$root"
  while [ -L "$link" ]; do
    dir=$(cd "$(dirname "$link")" && pwd)
    link=$(readlink "$link")
    case "$link" in /*) ;; *) link="$dir/$link" ;; esac
  done
  root=$(cd "$(dirname "$link")" && pwd -P)
fi

members=()
while IFS= read -r line; do
  line="${line%%#*}"
  line="${line//[[:space:]]/}"
  [ -n "$line" ] && members+=("$line")
done < "$root/tools/members.txt"

status=0
for m in "${members[@]}"; do
  if [ ! -d "$root/$m" ]; then
    echo "FAIL: tools/members.txt lists \"$m\", but the repository has no folder $m/"
    status=1
  fi
done
for dir in "$root"/*/; do
  name=$(basename "$dir")
  case "$name" in tools | docs | bazel-*) continue ;; esac
  [ -e "$dir/BUILD.bazel" ] || [ -e "$dir/BUILD" ] || [ -e "$dir/CMakeLists.txt" ] || continue
  listed=0
  for m in "${members[@]}"; do [ "$m" = "$name" ] && listed=1; done
  if [ "$listed" -eq 0 ]; then
    echo "FAIL: $name/ has a BUILD.bazel or CMakeLists.txt but is not in tools/members.txt (and is not tools/ or docs/)"
    status=1
  fi
done
[ "$status" -eq 0 ] && echo "PASS: tools/members.txt matches the folders (${#members[@]} members)"
exit "$status"
