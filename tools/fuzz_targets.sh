#!/usr/bin/env bash
# Prints the launcher labels of every fuzz test under //fuzz/..., one per line (NAME_run, made by
# rules_fuzzing). Prints nothing while the package does not exist, so CI jobs can skip cleanly.
# Usage: tools/fuzz_targets.sh       Set BAZEL to use another launcher (default bazelisk).
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root"
[ -d fuzz ] || exit 0
"${BAZEL:-bazelisk}" query --output=label 'kind("fuzzing_launcher", //fuzz/...)' 2>/dev/null | sort || true
