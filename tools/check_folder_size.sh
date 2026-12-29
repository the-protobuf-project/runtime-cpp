#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Warns when one folder holds more than 15 files of code (runtime-cpp #33, rule 3: a folder that grows past about 15 files is split into submodules, docs/layout.md).
# A file of code is C or C++ (.c .h .cc .cpp .hpp), Rust (.rs) or shell (.sh); build files, docs and data do not count. Generated copies (golden/), fuzz corpora and build
# output are left out. It is a warning and never a failure: the exit status is 0, and the last line says how many folders are over.
# Usage: tools/check_folder_size.sh [ROOT] [LIMIT]   (default: this repository, 15). ROOT may be a file of the root, such as MODULE.bazel: the Bazel test gives that,
#        and the script finds the real directory behind the link of the runfiles, as check_members.sh does.
set -euo pipefail

root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}}"
limit="${2:-15}"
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

over=0
folders=0
while IFS= read -r line; do
  n=${line%% *}
  dir=${line#* }
  folders=$((folders + 1))
  if [ "$n" -gt "$limit" ]; then
    echo "WARN: $dir has $n files of code (more than $limit): split it into submodules"
    over=$((over + 1))
  fi
done < <(find . \( -name .git -o -name 'bazel-*' -o -name build -o -name target -o -name golden -o -name corpus -o -name node_modules \) -prune -o -type f \
           \( -name '*.c' -o -name '*.h' -o -name '*.cc' -o -name '*.cpp' -o -name '*.hpp' -o -name '*.rs' -o -name '*.sh' \) -print \
         | sed -e 's|^\./||' -e 's|/[^/]*$||' | sort | uniq -c | sed 's/^ *//')
echo "DONE: $folders folders with code, $over of them over $limit files (a warning, not a failure)"
exit 0
