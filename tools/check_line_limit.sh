#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when a hand-written source, Starlark, shell, workflow, Markdown or TypeScript file is longer
# than 200 lines. Data, LICENSE and lock files are not checked, nor copies: generated golden/ files
# and the diagram kit (docs/assets/kit/*.ts, copied from the kit of The Protobuf Project).
# The default scan is the whole repository: every member and tools.
# Usage: check_line_limit.sh [files...]   (default: every checked file in the repo)
set -euo pipefail

limit=200
root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"

if [ "$#" -gt 0 ]; then
  files=("$@")
else
  files=()
  while IFS= read -r f; do files+=("$f"); done < <(
    cd "$root" && find . \( -name .git -o -name 'bazel-*' -o -name build \) -prune -o -type f \( \
      -name '*.c' -o -name '*.h' -o -name '*.cc' -o -name '*.hpp' -o -name '*.cpp' -o \
      -name '*.bzl' -o -name '*.bazel' -o -name 'BUILD' -o -name '.bazelrc' -o \
      -name '*.sh' -o -name '*.yml' -o -name '*.yaml' -o -name 'CMakeLists.txt' -o -name '*.cmake' -o \
      -name '*.md' -o -name '*.ts' \
    \) -print | grep -vE '(^|/)golden/|^\./docs/assets/kit/[^/]*\.ts$' | sed 's|^\./||' | sort | sed "s|^|$root/|"
  )
fi

status=0
for f in "${files[@]}"; do
  n=$(wc -l < "$f")
  if [ "$n" -gt "$limit" ]; then
    echo "FAIL: $f has $n lines (limit $limit)"
    status=1
  fi
done
[ "$status" -eq 0 ] && echo "PASS: ${#files[@]} files within $limit lines"
exit "$status"
