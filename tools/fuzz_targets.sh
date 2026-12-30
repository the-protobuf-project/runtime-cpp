#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Prints the launcher labels of every fuzz test of the members (NAME_run, made by rules_fuzzing), one per line after the name of the member: those
# of the given members, or of every member of tools/members.txt. Prints nothing for a member without fuzz tests, so CI
# jobs can skip cleanly.
# Usage: tools/fuzz_targets.sh [MEMBER...]       Set BAZEL to use another launcher (default bazelisk).
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root"
members=("$@")
if [ "$#" -eq 0 ]; then
  members=()
  while IFS= read -r m; do members+=("$m"); done < <(tools/members.sh)
fi
for m in "${members[@]}"; do
  [ -f "$m/MODULE.bazel" ] || continue
  # Each member is a Bazel workspace of its own: a line is the member, a space and the label in it (fuzz.yml runs the label in that folder).
  (cd "$m" && "${BAZEL:-bazelisk}" query --output=label 'kind("fuzzing_launcher", //...)' 2>/dev/null | sort | sed "s|^|$m |") || true
done
