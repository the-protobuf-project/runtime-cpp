#!/usr/bin/env bash
# Prints the labels of the vector tests, one per line: //tests/vec:vec_*. They are tagged manual, so
# //... skips them; CI names them with this query instead of editing tests/vec.
# Usage: tools/vec_targets.sh        Set BAZEL to use another launcher (default bazelisk).
set -euo pipefail

cd "${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
"${BAZEL:-bazelisk}" query --output=label 'filter("^//tests/vec:vec_", kind("cc_test", //tests/vec:all))' 2>/dev/null | sort
